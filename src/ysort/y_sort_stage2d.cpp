#include "ysort/y_sort_stage2d.hpp"
#include "core/upright_quad2d.hpp"

#include "core/transform_math2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace godot;

namespace BlastBullets2D {

namespace {

// Rows further out hold whatever is beyond them: nothing on a screen is.
constexpr int LAST_ROW = 1 << 16;
// Drawings a row or a look without bullets is kept hidden for: bullets come and
// go, animations come back to their frames.
constexpr int KEPT_IDLE = 60;

template <typename T>
RID rid_of(const Ref<T> &resource) {
	return resource.is_valid() ? resource->get_rid() : RID();
}

int format_of(const YSortLook2D &look) {
	return look.is_mesh ? 4 : (look.has_colors ? 1 : 0) + (look.has_custom_data ? 2 : 0);
}

// The place among everything at the same height. Godot counts the children of a
// node from 0 up: whatever the plugin draws comes after all of them, however
// late a node joined them, so a bullet is always over the feet it is at.
constexpr int KIND_BITS = 4;
constexpr int AGE_BITS = 13;
static_assert((int)YSortKind2D::COUNT <= 1 << KIND_BITS);
int draw_index(int z_in_row, YSortKind2D kind, int age) {
	constexpr int AFTER_EVERY_NODE = 1 << 24;
	const int z = std::clamp(z_in_row, -4096, 4095) + 4096;
	const int slot = kind == YSortKind2D::SHELL ? (int)YSortKind2D::TRAIL + 1 : (int)kind + (kind > YSortKind2D::TRAIL ? 1 : 0);
	return AFTER_EVERY_NODE + (((z << KIND_BITS) | slot) << AGE_BITS | (age & ((1 << AGE_BITS) - 1)));
}

} // namespace

void y_sort_hide_item2d(const CanvasItem *node, bool hidden) {
	RenderingServer::get_singleton()->canvas_item_set_visible(node->get_canvas_item(), !hidden && node->is_visible_in_tree());
}

YSortSeat2D::~YSortSeat2D() {
	if (stage != nullptr) {
		stage->seats[number] = stage->seats.back();
		stage->seats[number]->number = number;
		stage->seats.pop_back();
		stage = nullptr;
		free_items();
	}
}

void YSortSeat2D::free_items() {
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->free_rid(back);
	rs->free_rid(at_row);
	back = RID();
	at_row = RID();
	is_placed = false;
}

// A script gave the node another place, which says how it is drawn.
bool YSortSeat2D::stands_elsewhere() const {
	return !node->is_inside_tree() || node->is_set_as_top_level() || Object::cast_to<CanvasItem>(node->get_parent()) != nullptr;
}

void YSortSeat2D::leave() {
	if (stage == nullptr) {
		return;
	}
	stage->seats[number] = stage->seats.back();
	stage->seats[number]->number = number;
	stage->seats.pop_back();
	stage = nullptr;
	if (is_placed && node->is_inside_tree()) {
		const CanvasItem *parent = node->is_set_as_top_level() ? nullptr : Object::cast_to<CanvasItem>(node->get_parent());
		RenderingServer::get_singleton()->canvas_item_set_parent(node->get_canvas_item(), parent != nullptr ? parent->get_canvas_item() : node->get_canvas());
	}
	free_items();
}

bool YSortLook2D::operator==(const YSortLook2D &other) const {
	return is_mesh == other.is_mesh && kind == other.kind && z_in_row == other.z_in_row && texture == other.texture && mesh == other.mesh && material == other.material && alone == other.alone && has_colors == other.has_colors && has_custom_data == other.has_custom_data && z_index == other.z_index && z_as_relative == other.z_as_relative && light_mask == other.light_mask && visibility_layer == other.visibility_layer && settings == other.settings;
}

void YSortStage2D::clear() {
	while (!seats.empty()) {
		seats.back()->leave();
	}
	drop_groups();
}

void YSortStage2D::drop_groups() {
	for (const std::unique_ptr<Group> &group : groups) {
		for (std::unique_ptr<Row> &row : group->rows) {
			put_away(group->look, std::move(row));
		}
		farewells.push_back(std::move(group->look));
	}
	groups.clear();
}

void YSortStage2D::ask_for_a_frame() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (!bell.is_valid()) {
		bell = rs->canvas_item_create();
	}
	rs->canvas_item_set_visible(bell, false);
}

YSortStage2D::~YSortStage2D() {
	clear();
	if (bell.is_valid()) {
		RenderingServer::get_singleton()->free_rid(bell);
	}
	for (std::vector<std::unique_ptr<Row>> &format : spare) {
		for (const std::unique_ptr<Row> &row : format) {
			free_row(*row);
		}
	}
}

void YSortStage2D::free_row(Row &row) {
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->free_rid(row.item);
	if (row.multimesh.is_valid()) {
		rs->free_rid(row.multimesh);
	}
}

void YSortStage2D::begin(const RID &root, const Transform2D &from_canvas, double step) {
	if (root_item != root || row_step != step) {
		// Another place in the tree, or rows of another height.
		drop_groups();
		for (YSortSeat2D *seat : seats) {
			seat->lose();
		}
	}
	root_item = root;
	canvas_to_root = from_canvas;
	row_step = step;
	stats = Stats();
	for (const std::unique_ptr<Group> &group : groups) {
		group->used = false;
		for (const std::unique_ptr<Row> &row : group->rows) {
			row->count = 0;
			row->mesh.clear();
		}
	}
}

int YSortStage2D::row_number(double steps) const {
	const double at = std::floor(steps);
	return at > -(double)LAST_ROW ? (at < (double)LAST_ROW ? (int)at : LAST_ROW) : -LAST_ROW;
}

// The lower edge: what stands on the very spot of a node is over it, whatever
// the height. Whole pixels: a project that snaps to them would shift the row.
double YSortStage2D::row_y(int number) const {
	return std::ceil(((double)number + 1.0) * row_step);
}

YSortStage2D::Group &YSortStage2D::group_for(const YSortLook2D &look, int &hint) {
	if (hint >= 0 && hint < (int)groups.size() && groups[(size_t)hint]->look == look) {
		return *groups[(size_t)hint];
	}
	for (size_t k = 0; k < groups.size(); ++k) {
		if (groups[k]->look == look) {
			hint = (int)k;
			return *groups[k];
		}
	}
	hint = (int)groups.size();
	groups.emplace_back(new Group());
	Group &group = *groups.back();
	group.look = look;
	// Shells use their stack order even when their material is rebuilt.
	if (look.kind == YSortKind2D::SHELL) {
		group.order = (int)look.alone;
	} else {
		group.order = looks_seen = (looks_seen + 1) & 0xFFFFFF;
	}
	return group;
}

Ref<Mesh> YSortStage2D::quad_of(const Vector2 &size) {
	for (Quad &quad : quads) {
		if (quad.size == size) {
			quad.idle = 0;
			return quad.mesh;
		}
	}
	Quad quad;
	quad.size = size;
	quad.mesh = make_upright_quad2d(size);
	quads.push_back(quad);
	return quad.mesh;
}

YSortLook2D YSortStage2D::look_of(const FXShard2D &shard, YSortKind2D kind, int z, bool z_is_relative, const TextureSettings2D &settings) {
	YSortLook2D look;
	look.kind = kind;
	look.mesh = quad_of(shard.quad_size);
	look.texture = shard.texture;
	look.material = shard.material;
	look.settings = settings;
	look.set_effect_z(shard.z_index, shard.z_as_relative, z, z_is_relative);
	look.light_mask = shard.light_mask;
	look.visibility_layer = (uint32_t)shard.visibility_layer;
	return look;
}

void YSortStage2D::add(YSortLook2D &look, const YSortSource2D &source, int &hint) {
	const std::vector<int> &bullets = *source.bullets;
	if (bullets.empty() || look.mesh.is_null()) {
		return;
	}
	const bool is_tinted = source.tint != Color(1, 1, 1, 1);
	look.has_colors = source.has_colors || is_tinted;
	Group &group = group_for(look, hint);
	group.used = true;
	const int stride = look.stride();
	const size_t bytes = (size_t)stride * sizeof(float);
	const Transform2D &t = source.to_root;
	const bool moves = t != Transform2D();
	const bool is_plain = !is_tinted && !moves; // the same numbers, whole
	const float *places = source.places != nullptr ? source.places : source.floats;
	const int places_stride = source.places != nullptr ? source.places_stride : source.stride;
	const double per_step = 1.0 / row_step;
	const YSortCuts2D rows(t, source.offset, row_step);
	const double back_x = rows.of_x * source.back;
	const double back_y = rows.of_y * source.back;
	Row *row = nullptr;
	for (const int i : bullets) {
		const float *place = places + (size_t)i * (size_t)places_stride;
		const double own = source.offsets != nullptr ? source.offsets[i] * per_step : 0.0;
		const int number = row_number(rows.of_x * place[3] + rows.of_y * place[7] + rows.start + own - back_x * place[2] - back_y * place[6]);
		if (row == nullptr || row->number != number) {
			row = row_for(group, number);
		}
		if (row->count == row->capacity) {
			make_room(*row, stride);
		}
		const float *from = source.floats + (size_t)i * (size_t)source.stride;
		float *to = row->write + (size_t)row->count * (size_t)stride;
		++row->count;
		if (is_plain) {
			std::memcpy(to, from, bytes);
			continue;
		}
		if (moves) {
			for (int k = 0; k < 4; ++k) {
				to[k] = t.columns[0].x * from[k] + t.columns[1].x * from[k + 4];
				to[k + 4] = t.columns[0].y * from[k] + t.columns[1].y * from[k + 4];
			}
			to[3] += t.columns[2].x;
			to[7] += t.columns[2].y;
			if (!Math::is_finite(to[0] + to[1] + to[3] + to[4] + to[5] + to[7])) {
				std::fill(to, to + 8, 0.0f); // too far for the renderer: nothing is seen of it
			}
		} else {
			std::memcpy(to, from, 8 * sizeof(float));
		}
		from += 8;
		to += 8;
		if (look.has_colors) {
			const Color &c = source.tint;
			to[0] = c.r * (source.has_colors ? from[0] : 1.0f);
			to[1] = c.g * (source.has_colors ? from[1] : 1.0f);
			to[2] = c.b * (source.has_colors ? from[2] : 1.0f);
			to[3] = c.a * (source.has_colors ? from[3] : 1.0f);
			from += source.has_colors ? 4 : 0;
			to += 4;
		}
		if (look.has_custom_data) {
			std::memcpy(to, from, 4 * sizeof(float));
		}
	}
	stats.bullets += (int)bullets.size();
}

void YSortStage2D::add_mesh(YSortLook2D &look, const LaserMesh2D &mesh, const Transform2D &to_root, const Color &tint, double offset) {
	if (mesh.indices.empty() || mesh.grounds.size() != mesh.points.size()) {
		return;
	}
	look.is_mesh = true;
	int hint = -1;
	Group &group = group_for(look, hint);
	group.used = true;
	copied.assign(mesh.points.size(), { LAST_ROW + 1, 0 });
	const YSortCuts2D rows(to_root, offset, row_step);
	const double y_of_x = rows.of_x / 3.0;
	const double y_of_y = rows.of_y / 3.0;
	const bool has_uvs = mesh.uvs.size() == mesh.points.size();
	const bool is_tinted = tint != Color(1, 1, 1, 1);
	Row *row = nullptr;
	for (size_t k = 0; k + 2 < mesh.indices.size(); k += 3) {
		const int32_t *corners = &mesh.indices[k];
		const Vector2 &a = mesh.grounds[(size_t)corners[0]];
		const Vector2 &b = mesh.grounds[(size_t)corners[1]];
		const Vector2 &c = mesh.grounds[(size_t)corners[2]];
		const int number = row_number(y_of_x * ((double)a.x + b.x + c.x) + y_of_y * ((double)a.y + b.y + c.y) + rows.start);
		if (row == nullptr || row->number != number) {
			row = row_for(group, number);
		}
		LaserMesh2D &out = row->mesh;
		int32_t placed[3];
		for (int i = 0; i < 3; ++i) {
			const size_t corner = (size_t)corners[i];
			Copied &here = copied[corner];
			if (here.row != number) {
				here = { number, (int32_t)out.points.size() };
				const Vector2 point = to_root.xform(mesh.points[corner]);
				if (!point.is_finite()) {
					here.at = -1; // the renderer must never get it
					placed[i] = -1;
					continue;
				}
				out.points.push_back(point);
				out.uvs.push_back(has_uvs ? mesh.uvs[corner] : Vector2());
				out.colors.push_back(is_tinted ? mesh.colors[corner] * tint : mesh.colors[corner]);
			}
			placed[i] = here.at;
		}
		if (placed[0] >= 0 && placed[1] >= 0 && placed[2] >= 0) {
			out.indices.add_all({ placed[0], placed[1], placed[2] });
			row->count += 3;
		}
	}
	stats.triangles += (int)(mesh.indices.size() / 3);
}

void YSortStage2D::seat(YSortSeat2D &seat, const Vector2 &place, const Transform2D &to_root, double offset) {
	const double y = row_y(row_number(YSortCuts2D(to_root, offset, row_step).height(place)));
	if (seat.stage == this && seat.is_placed && seat.y == y && seat.from_canvas == canvas_to_root) {
		return;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	if (seat.stage != this) {
		seat.leave(); // another factory's
		if (seat.stands_elsewhere()) {
			return;
		}
		seat.stage = this;
		seat.number = seats.size();
		seats.push_back(&seat);
		seat.at_row = rs->canvas_item_create();
		seat.back = rs->canvas_item_create();
		for (const RID &item : { seat.at_row, seat.back }) {
			rs->canvas_item_set_interpolated(item, false);
			rs->canvas_item_set_visibility_layer(item, 0xFFFFFFFFu); // the node's own says who sees it
		}
		rs->canvas_item_set_parent(seat.back, seat.at_row);
		rs->canvas_item_set_draw_index(seat.at_row, draw_index(0, YSortKind2D::ATTACHMENT, 0));
	}
	if (!seat.is_placed) {
		if (seat.stands_elsewhere()) {
			seat.leave();
			return;
		}
		seat.is_placed = true;
		rs->canvas_item_set_parent(seat.at_row, root_item);
		rs->canvas_item_set_parent(seat.node->get_canvas_item(), seat.back);
	}
	seat.y = y;
	seat.from_canvas = canvas_to_root;
	rs->canvas_item_set_transform(seat.at_row, Transform2D(0.0, Vector2(0, (real_t)y)));
	rs->canvas_item_set_transform(seat.back, Transform2D(0.0, Vector2(0, -(real_t)y)) * canvas_to_root);
}

YSortStage2D::Row *YSortStage2D::row_for(Group &group, int number) {
	if (group.index.empty()) {
		group.first = number;
		group.index.push_back(0);
	} else if (number < group.first) {
		// Some spare, or bullets that fly up would move it every tick.
		const int more = std::min(group.first - number + 32, group.first + LAST_ROW);
		group.index.insert(group.index.begin(), (size_t)more, 0);
		group.first -= more;
	} else if (number >= group.first + (int)group.index.size()) {
		group.index.resize((size_t)(number - group.first) + 32, 0);
	}
	int &at = group.index[(size_t)(number - group.first)];
	if (at == 0) {
		group.rows.push_back(take_row(group, number));
		at = (int)group.rows.size();
	}
	Row *row = group.rows[(size_t)at - 1].get();
	if (row->count == 0) {
		row->write = row->floats.ptrw(); // Godot may still hold the last drawing
	}
	return row;
}

std::unique_ptr<YSortStage2D::Row> YSortStage2D::take_row(const Group &group, int number) {
	const YSortLook2D &look = group.look;
	RenderingServer *rs = RenderingServer::get_singleton();
	std::unique_ptr<Row> row;
	std::vector<std::unique_ptr<Row>> &left = spare[format_of(look)];
	if (!left.empty()) {
		row = std::move(left.back());
		left.pop_back();
	} else {
		row.reset(new Row());
		row->item = rs->canvas_item_create();
		if (!look.is_mesh) {
			row->multimesh = rs->multimesh_create();
			rs->multimesh_set_custom_aabb(row->multimesh, never_culled_aabb2d());
		}
		rs->canvas_item_set_visible(row->item, false); // a new item starts visible
		rs->canvas_item_set_interpolated(row->item, false); // the plugin does its own
	}
	row->number = number;
	const real_t y = (real_t)row_y(number);
	rs->canvas_item_set_parent(row->item, root_item);
	rs->canvas_item_set_transform(row->item, Transform2D(0.0, Vector2(0, y))); // what Godot sorts by
	rs->canvas_item_set_material(row->item, rid_of(look.material));
	rs->canvas_item_set_draw_index(row->item, draw_index(look.z_in_row, look.kind, group.order));
	rs->canvas_item_set_z_index(row->item, look.z_index);
	rs->canvas_item_set_z_as_relative_to_parent(row->item, look.z_as_relative);
	rs->canvas_item_set_light_mask(row->item, look.light_mask);
	rs->canvas_item_set_visibility_layer(row->item, look.visibility_layer);
	look.settings.give_to(row->item);
	if (look.is_mesh) {
		return row; // drawn anew every time
	}
	rs->multimesh_set_mesh(row->multimesh, rid_of(look.mesh));
	rs->canvas_item_clear(row->item);
	rs->canvas_item_add_set_transform(row->item, Transform2D(0.0, Vector2(0, -y)));
	rs->canvas_item_add_multimesh(row->item, row->multimesh, rid_of(look.texture));
	return row;
}

void YSortStage2D::put_away(const YSortLook2D &look, std::unique_ptr<Row> row) {
	if (row->shown) {
		RenderingServer::get_singleton()->canvas_item_set_visible(row->item, false);
		row->shown = false;
	}
	if (look.alone != 0) {
		free_row(*row); // it was given numbers for the shader that others must not see
		return;
	}
	row->count = 0;
	row->idle = 0;
	// What it drew may be gone by the time it is used again. (The multimesh keeps
	// the id of its mesh: Godot reports one without.)
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_clear(row->item);
	rs->canvas_item_set_material(row->item, RID());
	spare[format_of(look)].push_back(std::move(row));
}

void YSortStage2D::draw_mesh(Row &row, const YSortLook2D &look, double y) {
	RenderingServer *rs = RenderingServer::get_singleton();
	rs->canvas_item_clear(row.item);
	rs->canvas_item_add_set_transform(row.item, Transform2D(0.0, Vector2(0, -(real_t)y)));
	row.mesh.draw_on(row.item, rid_of(look.texture));
}

void YSortStage2D::make_room(Row &row, int stride) {
	row.capacity = std::max(8, row.capacity * 2);
	row.floats.resize((int64_t)row.capacity * stride);
	row.write = row.floats.ptrw();
}

void YSortStage2D::drop_idle_rows(Group &group) {
	bool any = false;
	for (std::unique_ptr<Row> &row : group.rows) {
		if (row->idle > KEPT_IDLE) {
			put_away(group.look, std::move(row));
			any = true;
		}
	}
	if (!any) {
		return;
	}
	group.rows.erase(std::remove(group.rows.begin(), group.rows.end(), nullptr), group.rows.end());
	group.index.clear(); // and only as long as what is left needs
	if (group.rows.empty()) {
		return;
	}
	const auto [lowest, highest] = std::minmax_element(group.rows.begin(), group.rows.end(), [](const std::unique_ptr<Row> &a, const std::unique_ptr<Row> &b) { return a->number < b->number; });
	group.first = (*lowest)->number;
	group.index.resize((size_t)((*highest)->number - group.first) + 1, 0);
	for (size_t k = 0; k < group.rows.size(); ++k) {
		group.index[(size_t)(group.rows[k]->number - group.first)] = (int)k + 1;
	}
}

void YSortStage2D::show() {
	RenderingServer *rs = RenderingServer::get_singleton();
	for (std::unique_ptr<Group> &group : groups) {
		group->idle = group->used ? 0 : group->idle + 1;
		if (group->idle > KEPT_IDLE) {
			for (std::unique_ptr<Row> &row : group->rows) {
				put_away(group->look, std::move(row));
			}
			farewells.push_back(std::move(group->look));
			group.reset();
			continue;
		}
		stats.looks += group->used ? 1 : 0;
		bool idles = false;
		for (const std::unique_ptr<Row> &row : group->rows) {
			const bool shown = row->count > 0;
			if (shown && group->look.is_mesh) {
				draw_mesh(*row, group->look, row_y(row->number));
				row->idle = 0;
				++stats.rows;
			} else if (shown) {
				if (row->given != row->capacity) {
					row->given = row->capacity;
					rs->multimesh_allocate_data(row->multimesh, row->capacity, RenderingServer::MULTIMESH_TRANSFORM_2D, group->look.has_colors, group->look.has_custom_data);
				}
				rs->multimesh_set_buffer(row->multimesh, row->floats);
				rs->multimesh_set_visible_instances(row->multimesh, row->count);
				row->idle = 0;
				++stats.rows;
			} else {
				idles = ++row->idle > KEPT_IDLE || idles;
			}
			if (row->shown != shown) {
				row->shown = shown;
				rs->canvas_item_set_visible(row->item, shown);
			}
		}
		if (idles) {
			drop_idle_rows(*group);
		}
	}
	groups.erase(std::remove(groups.begin(), groups.end(), nullptr), groups.end());
	// Later than the rows that draw with them.
	quads.erase(std::remove_if(quads.begin(), quads.end(), [](Quad &quad) { return ++quad.idle > KEPT_IDLE * 2; }), quads.end());
}

TypedArray<Dictionary> YSortStage2D::describe() const {
	std::vector<std::pair<const Group *, const Row *>> shown;
	for (const std::unique_ptr<Group> &group : groups) {
		for (const std::unique_ptr<Row> &row : group->rows) {
			if (row->shown) {
				shown.emplace_back(group.get(), row.get());
			}
		}
	}
	std::stable_sort(shown.begin(), shown.end(), [](const auto &a, const auto &b) { return a.second->number < b.second->number; });
	TypedArray<Dictionary> out;
	for (const auto &[group, row] : shown) {
		Dictionary d;
		const bool is_mesh = group->look.is_mesh;
		d["y"] = row_y(row->number);
		d["kind"] = (int)group->look.kind;
		d["index"] = draw_index(group->look.z_in_row, group->look.kind, group->order);
		d["bullets"] = is_mesh ? 0 : row->count;
		d["buffer"] = is_mesh ? PackedFloat32Array() : row->floats.slice(0, (int64_t)row->count * group->look.stride());
		d["triangles"] = is_mesh ? row->mesh.describe() : Dictionary();
		d["stride"] = group->look.stride();
		d["has_colors"] = group->look.has_colors;
		d["texture"] = rid_of(group->look.texture);
		d["material"] = rid_of(group->look.material);
		d["mesh"] = rid_of(group->look.mesh);
		d["z_index"] = group->look.z_index;
		d["item"] = row->item;
		out.push_back(d);
	}
	for (const YSortSeat2D *seat : seats) {
		if (!seat->is_placed) {
			continue;
		}
		Dictionary d;
		d["y"] = seat->y;
		d["kind"] = (int)YSortKind2D::ATTACHMENT;
		d["index"] = draw_index(0, YSortKind2D::ATTACHMENT, 0);
		d["node"] = seat->node;
		d["z_index"] = seat->node->get_z_index();
		out.push_back(d);
	}
	return out;
}

} // namespace BlastBullets2D
