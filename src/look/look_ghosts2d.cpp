#include "look/look_ghosts2d.hpp"

#include "core/transform_math2d.hpp"
#include "ysort/y_sort_stage2d.hpp"

#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

namespace {
constexpr int STRIDE = 16; // transform, color, custom
constexpr int SMALLEST_BLOCK = 32;
constexpr int LARGEST_BLOCK = 1024;
} // namespace

LookGhosts2D::Block *LookGhosts2D::block_for(CanvasItem *parent, const LookGhost2D &ghost) {
	Block *idle = nullptr;
	int total = 0;
	for (size_t i = 0; i < blocks.size();) {
		Block &block = *blocks[i];
		if (block.item.lost()) { // a script freed the effects container
			used_blocks -= block.used > 0 ? 1 : 0;
			let_go_of_paths(block);
			blocks.erase(blocks.begin() + (ptrdiff_t)i);
			continue;
		}
		++i;
		total += block.size;
		if (block.used == 0) {
			idle = &block;
		} else if (block.used < block.size && block.item.z_index == ghost.z_index && block.item.z_as_relative == ghost.z_as_relative && block.item.visibility_layer == ghost.visibility_layer && block.item.light_mask == ghost.light_mask) {
			return &block;
		}
	}
	if (idle == nullptr) {
		std::unique_ptr<Block> made(new Block());
		made->size = Math::clamp(total, SMALLEST_BLOCK, LARGEST_BLOCK);
		made->floats.resize((int64_t)made->size * STRIDE);
		made->floats.fill(0.0f);
		made->offsets.resize((size_t)made->size);
		made->over.resize((size_t)made->size);
		Ref<MultiMesh> instances;
		instances.instantiate();
		instances->set_transform_format(MultiMesh::TRANSFORM_2D);
		instances->set_use_colors(true);
		instances->set_use_custom_data(true);
		instances->set_mesh(paint.mesh);
		instances->set_custom_aabb(never_culled_aabb2d());
		instances->set_instance_count(made->size);
		made->item.multimesh = instances;
		made->item.material = paint.material;
		made->item.create(parent);
		idle = made.get();
		blocks.push_back(std::move(made));
	}
	FXShard2D &item = idle->item;
	RenderingServer *rs = RenderingServer::get_singleton();
	item.z_index = ghost.z_index;
	item.z_as_relative = ghost.z_as_relative;
	item.visibility_layer = ghost.visibility_layer;
	item.light_mask = ghost.light_mask;
	rs->canvas_item_set_z_index(item.item, item.z_index);
	rs->canvas_item_set_z_as_relative_to_parent(item.item, item.z_as_relative);
	rs->canvas_item_set_visibility_layer(item.item, (uint32_t)item.visibility_layer);
	rs->canvas_item_set_light_mask(item.item, item.light_mask);
	++used_blocks;
	return idle;
}

bool LookGhosts2D::add(CanvasItem *parent, const LookGhost2D &ghost, double now_sec) {
	if (paint.quads == 0) {
		return false;
	}
	Block *block = block_for(parent, ghost);
	float *out = block->floats.ptrw() + (int64_t)block->used * STRIDE;
	write_look_pose2d(out, ghost.axis_x, ghost.axis_y, ghost.origin, Vector2((real_t)(now_sec + ghost.delay_sec), (real_t)ghost.number));
	out[8] = ghost.color.r;
	out[9] = ghost.color.g;
	out[10] = ghost.color.b;
	out[11] = ghost.color.a;
	write_look_custom2d(out + 12, ghost.wake, ghost.clock_sec, ghost.is_old, ghost.seed);
	if (ghost.path != 0) {
		LookPaths2D::write_code(out + 12, ghost.path);
		block->path_codes.push_back(ghost.path);
		block->path_epoch = paths->get_epoch();
	}
	const double over_at = now_sec + ghost.delay_sec + paint.lasts_sec;
	block->over_at = block->used == 0 ? over_at : std::max(block->over_at, over_at);
	block->offsets[(size_t)block->used] = ghost.y_sort_offset;
	block->over[(size_t)block->used] = over_at;
	++block->used;
	block->is_new = true;
	return true;
}

void LookGhosts2D::draw_y_sorted(YSortStage2D &stage, const TextureSettings2D &settings, double now_sec) const {
	if (used_blocks == 0 || paint.quads == 0) {
		return;
	}
	std::vector<int> seen;
	for (const std::unique_ptr<Block> &block : blocks) {
		seen.clear();
		for (int i = 0; i < block->used; ++i) {
			if (block->over[(size_t)i] > now_sec) {
				seen.push_back(i);
			}
		}
		if (seen.empty()) {
			continue;
		}
		YSortLook2D look;
		look.kind = YSortKind2D::BURST;
		look.mesh = paint.mesh;
		look.material = paint.material;
		look.settings = settings;
		look.z_index = block->item.z_index;
		look.z_as_relative = block->item.z_as_relative;
		look.light_mask = block->item.light_mask;
		look.visibility_layer = (uint32_t)block->item.visibility_layer;
		look.has_custom_data = true;
		YSortSource2D source;
		source.floats = block->floats.ptr();
		source.bullets = &seen;
		source.stride = STRIDE;
		source.has_colors = true;
		source.to_root = stage.from_canvas();
		source.offsets = block->offsets.data();
		int hint = -1;
		stage.add(look, source, hint);
	}
}

void LookGhosts2D::update(const Transform2D &world, double now_sec) {
	if (used_blocks == 0) {
		return;
	}
	for (const std::unique_ptr<Block> &held : blocks) {
		Block &block = *held;
		if (block.used == 0) {
			continue;
		}
		if (now_sec >= block.over_at) {
			block.used = 0;
			let_go_of_paths(block);
			block.is_new = false;
			--used_blocks;
			block.item.set_visible(false);
			continue;
		}
		if (block.world != world) {
			block.world = world;
			RenderingServer::get_singleton()->canvas_item_set_transform(block.item.item, is_transform_invertible_safe2d(world) ? world.affine_inverse() : Transform2D());
		}
		if (block.is_new) {
			block.is_new = false;
			block.item.multimesh->set_buffer(block.floats);
			block.item.multimesh->set_visible_instance_count(block.used);
			if (!block.item.is_visible()) {
				block.item.set_visible(true);
			}
		}
	}
	set_now(now_sec);
}

void LookGhosts2D::set_now(double now_sec) {
	if (used_blocks > 0) {
		RenderingServer::get_singleton()->material_set_param(paint.material->get_rid(), "bb_now_sec", now_sec);
	}
}

void LookGhosts2D::follow_color_space(bool linear) {
	for (const std::unique_ptr<Block> &block : blocks) {
		if (block->used == 0) {
			continue;
		}
		float *out = block->floats.ptrw();
		for (int i = 0; i < block->used; ++i, out += STRIDE) {
			const Color was(out[8], out[9], out[10], out[11]);
			const Color now = linear ? was.srgb_to_linear() : was.linear_to_srgb();
			out[8] = now.r;
			out[9] = now.g;
			out[10] = now.b;
		}
		block->item.multimesh->set_buffer(block->floats);
	}
}

int LookGhosts2D::count() const {
	int total = 0;
	for (const std::unique_ptr<Block> &block : blocks) {
		total += block->used;
	}
	return total;
}

Array LookGhosts2D::describe() const {
	Array rows;
	for (const std::unique_ptr<Block> &block : blocks) {
		if (block->used > 0) {
			Dictionary row = block->item.describe();
			row["count"] = block->used;
			rows.push_back(row);
		}
	}
	return rows;
}

void LookGhosts2D::let_go_of_paths(Block &block) {
	for (const uint32_t code : block.path_codes) {
		paths->end(code, block.path_epoch);
	}
	block.path_codes.clear();
}

int LookGhosts2D::count_paths() const {
	int held = 0;
	for (const std::unique_ptr<Block> &block : blocks) {
		if (paths != nullptr && block->path_epoch == paths->get_epoch()) {
			held += (int)std::count_if(block->path_codes.begin(), block->path_codes.end(), [](uint32_t code) { return code != 0; });
		}
	}
	return held;
}

void LookGhosts2D::clear() {
	for (const std::unique_ptr<Block> &block : blocks) {
		let_go_of_paths(*block);
	}
	blocks.clear();
	used_blocks = 0;
}

// A birth is a float32: the clock starts over before they get coarse.
void LookGhosts2D::turn_clock_back(double by_sec) {
	for (const std::unique_ptr<Block> &block : blocks) {
		float *w = block->floats.ptrw();
		for (int i = 0; i < block->used; ++i) {
			w[(int64_t)i * STRIDE + 2] -= (float)by_sec;
		}
		block->over_at -= by_sec;
		for (double &over : block->over) {
			over -= by_sec;
		}
		block->is_new = block->used > 0;
	}
}

} // namespace BlastBullets2D
