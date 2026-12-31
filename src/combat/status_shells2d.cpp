#include "combat/status_shells2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "combat/status_paint2d.hpp"
#include "combat/volley_statuses2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace BlastBullets2D {

void BulletFactory2D::status_note_armed(int delta) {
	status_armed_volleys += delta;
	touch_y_sort();
	if (delta > 0 && status_armed_volleys == 1 && !status_shells && Engine::get_singleton()->get_singleton("DisplayServer")->call("get_name") != Variant("headless")) {
		status_shells = std::make_unique<StatusShells2D>();
		RenderingServer::get_singleton()->connect("frame_pre_draw", callable_mp_safe(this, &BulletFactory2D::draw_status_shells));
	}
}

void BulletFactory2D::collect_status_shells(StatusShells2D &out) {
	out.begin();
	if (status_armed_volleys > 0 && is_inside_tree()) {
		const double back = looks ? looks->get_back() : 0.0;
		for (const BulletVolley2D *v : living_volleys.in_order()) {
			if (v->statuses && v->is_active && v->is_visible_in_tree()) {
				out.collect(*v, back, is_y_sorting);
			}
		}
	}
}

// After interpolation, including frames with no tick. Even when processing
// stops, hiding or clearing a volley must remove its shells on this frame.
void BulletFactory2D::draw_status_shells() {
	if (status_armed_volleys == 0) {
		RenderingServer::get_singleton()->disconnect("frame_pre_draw", callable_mp_safe(this, &BulletFactory2D::draw_status_shells));
		status_shells.reset();
		return;
	}
	if (is_y_sorting) {
		return;
	}
	collect_status_shells(*status_shells);
	status_shells->draw(this);
}

Array BulletFactory2D::debug_get_status_shells() {
	StatusShells2D preview;
	collect_status_shells(preview);
	return preview.describe();
}

void StatusShells2D::begin() {
	ordered.clear();
	for (auto it = anchors.begin(); it != anchors.end();) {
		if (it->second.index < 0) {
			it = anchors.erase(it);
		} else {
			it->second.index = -1;
			++it;
		}
	}
	for (auto &pair : batches) {
		pair.second.instances.clear();
		pair.second.offsets.clear();
	}
}

void StatusShells2D::collect(const BulletVolley2D &v, double back, bool sorted) {
	if (v.batch_buffer.size() != (int64_t)v.amount_bullets * v.buffer_stride) {
		return;
	}
	const Transform2D world = v.get_global_transform();
	const int z = v.get_z_index();
	const bool relative = v.is_z_relative();
	const int layer = v.get_visibility_layer();
	const int light = v.get_light_mask();
	// Hang all batches on the last visible wearer in their visibility
	// layer. Trails are already children of the volley. A canvas root
	// with a large draw index would also cover later scene siblings.
	Anchor &anchor = anchors[layer];
	const int index = v.get_index();
	// Canvas culling suppresses the entire subtree of a transparent
	// modulate (status_alpha.gd: 0.006 hidden, 0.007 shown). self_modulate
	// affects only the volley. Sorted rows live under their own root.
	const float modulation = v.get_modulate().a;
	const float volley_alpha = modulation * v.get_self_modulate().a;
	if (index > anchor.index && (sorted || modulation >= 0.007f) && is_transform_invertible_safe2d(world)) {
		anchor = { index, v.get_canvas_item(), world.affine_inverse() };
	}
	const float *base = v.batch_buffer.ptr();
	const real_t rewind = v.worn ? (real_t)back : 0;
	const Vector2 unit = v.worn ? Vector2(1, 1) * (real_t)v.worn->look->get_coloring().size : v.texture_size;
	Batch *last = nullptr;
	const BulletStatus2D *previous = nullptr;
	for (const BulletStatusEntry2D &entry : v.statuses->entries) {
		if (entry.bullet < 0) {
			continue;
		}
		const float *p = base + (size_t)entry.bullet * v.buffer_stride;
		// In both plain and dressed buffers the optional color starts at 8.
		const float alpha = volley_alpha * (v.colors_enabled ? p[11] : 1.0f);
		const Vector2 where = world.xform(Vector2(p[3] - rewind * p[2], p[7] - rewind * p[6]));
		const real_t width = world.basis_xform(Vector2(p[0], p[4])).length() * unit.x;
		const real_t height = world.basis_xform(Vector2(p[1], p[5])).length() * unit.y;
		const double size = std::sqrt((double)width * height);
		int depth = 0;
		for (const ActiveStatus2D &one : entry.stack.all()) {
			const auto &s = one.status->read();
			const float spread = (float)(one.grown * s.surface_cover);
			const float side = (float)(size * s.bullet_shell_scale);
			if (!(side > 0 && std::isfinite(side) && spread > 0 && s.surface_strength > 0 && s.surface_color.a > 0) || s.surface == BulletStatus2D::SURFACE_NONE) {
				continue;
			}
			if (previous != one.status.ptr() || last->depth != depth) {
				previous = one.status.ptr();
				last = &batches[Key(depth, previous->shell_id(), previous->get_serial(), z, relative, layer, light)];
			}
			Batch &batch = *last;
			if (batch.instances.empty()) {
				batch.order = (int)ordered.size();
				ordered.push_back(&batch);
				batch.depth = depth;
				batch.id = previous->shell_id();
				batch.shard.z_index = z;
				batch.shard.z_as_relative = relative;
				batch.shard.visibility_layer = layer;
				batch.shard.light_mask = light;
			}
			++depth;
			if (sorted) {
				batch.offsets.push_back((float)v.y_sort_offset);
			}
			// Spare transform column, as in LookGhosts2D. Row transforms
			// carry this vector to the root and back along with the axes.
			// The clock rides there, too: Compatibility keeps custom data as
			// half floats, a picture older than a minute stood still.
			batch.instances.push_back({ side, 0, alpha, (float)where.x, 0, side, one.clock, (float)where.y, spread, 0, one.seed, side });
		}
	}
}

void StatusShells2D::Batch::pack() {
	float *dst = upload.ptrw();
	for (const auto &instance : instances) {
		std::copy(instance.begin(), instance.end(), dst);
		dst += 12;
	}
}

void StatusShells2D::draw(CanvasItem *parent, YSortStage2D *rows) {
	// Within each depth, first appearance in living-volley and stack
	// traversal wins the lower place, independent of ObjectID and allocation.
	std::sort(ordered.begin(), ordered.end(), [](const Batch *a, const Batch *b) {
		return std::tie(a->depth, a->order) < std::tie(b->depth, b->order);
	});
	for (size_t i = 0; i < ordered.size(); ++i) {
		ordered[i]->order = (int)i;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	for (auto it = batches.begin(); it != batches.end();) {
		Batch &batch = it->second;
		const Anchor &anchor = anchors.at(batch.shard.visibility_layer);
		if (batch.instances.empty() || anchor.index < 0) {
			it = batches.erase(it);
			continue;
		}
		++it;
		FXShard2D &shard = batch.shard;
		auto *status = Object::cast_to<BulletStatus2D>(ObjectDB::get_instance(ObjectID(batch.id)));
		if (!status) {
			continue;
		}
		const auto &code = status->read().surface_shader;
		const uint32_t hash = code.is_valid() ? code->get_code().hash() : 0;
		if (shard.material.is_null() || batch.code_hash != hash) {
			shard.material = StatusPaint2D::shell_material(Ref<BulletStatus2D>(status));
			batch.code_hash = hash;
			if (shard.item.is_valid()) {
				rs->canvas_item_set_material(shard.item, shard.material->get_rid());
			}
		}
		const int count = (int)batch.instances.size();
		if (rows != nullptr) {
			if (shard.visible) {
				shard.set_visible(false);
			}
			while ((int)indices.size() < count) {
				indices.push_back((int)indices.size());
			}
			indices.resize((size_t)count);
			YSortLook2D look;
			look.mesh = rows->quad_of(Vector2(1, 1));
			look.material = shard.material;
			look.kind = YSortKind2D::SHELL;
			look.alone = (uint64_t)batch.order;
			look.z_index = shard.z_index;
			look.z_as_relative = shard.z_as_relative;
			look.light_mask = shard.light_mask;
			look.visibility_layer = shard.visibility_layer;
			look.has_custom_data = true;
			YSortSource2D source;
			source.bullets = &indices;
			source.stride = 12;
			source.to_root = rows->from_canvas();
			source.offsets = batch.offsets.data();
			if (batch.upload.size() < (int64_t)count * 12) {
				batch.upload.resize((int64_t)count * 12);
			}
			batch.pack();
			source.floats = batch.upload.ptr();
			rows->add(look, source, batch.hint);
			continue;
		}
		Ref<MultiMesh> &multi = shard.multimesh;
		if (multi.is_null()) {
			Ref<QuadMesh> quad;
			quad.instantiate();
			quad->set_size(Vector2(1, 1));
			multi.instantiate();
			multi->set_transform_format(MultiMesh::TRANSFORM_2D);
			multi->set_use_custom_data(true);
			multi->set_mesh(quad);
			multi->set_custom_aabb(never_culled_aabb2d());
			shard.create(parent);
			rs->canvas_item_set_z_as_relative_to_parent(shard.item, false);
		}
		if (!shard.visible) {
			shard.set_visible(true);
		}
		if (multi->get_instance_count() < count) {
			const int capacity = std::max(count, multi->get_instance_count() * 2);
			multi->set_instance_count(capacity);
		}
		if (batch.upload.size() != (int64_t)multi->get_instance_count() * 12) {
			batch.upload.resize((int64_t)multi->get_instance_count() * 12);
		}
		batch.pack();
		if (batch.parent_item != anchor.item) {
			batch.parent_item = anchor.item;
			rs->canvas_item_set_parent(shard.item, anchor.item);
		}
		rs->canvas_item_set_transform(shard.item, anchor.inverse);
		rs->canvas_item_set_draw_index(shard.item, 1 + batch.order);
		multi->set_buffer(batch.upload);
		multi->set_visible_instance_count(count);
	}
}

Array StatusShells2D::describe() const {
	Array rows;
	auto order = ordered;
	std::stable_sort(order.begin(), order.end(), [](const Batch *a, const Batch *b) { return a->depth < b->depth; });
	for (const Batch *batch : order) {
		Dictionary row;
		row["status_id"] = batch->id;
		row["z_index"] = batch->shard.z_index;
		row["light_mask"] = batch->shard.light_mask;
		row["visibility_layer"] = batch->shard.visibility_layer;
		row["count"] = (int64_t)batch->instances.size();
		PackedVector2Array places;
		PackedFloat32Array sizes, spread, clocks, alpha;
		for (const auto &p : batch->instances) {
			places.push_back(Vector2(p[3], p[7]));
			sizes.push_back(p[11]);
			alpha.push_back(p[2]);
			spread.push_back(p[8]);
			clocks.push_back(p[6]);
		}
		row["places"] = places;
		row["sizes"] = sizes;
		row["alpha"] = alpha;
		row["spread"] = spread;
		row["clocks"] = clocks;
		rows.push_back(row);
	}
	return rows;
}
} // namespace BlastBullets2D
