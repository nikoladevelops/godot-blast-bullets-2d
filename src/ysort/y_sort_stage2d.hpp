#pragma once

#include "core/fx_shard2d.hpp"
#include "core/texture_settings2d.hpp"
#include "laser/laser_mesh2d.hpp"
#include "ysort/y_sort_cuts2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh.hpp>
#include <godot_cpp/classes/quad_mesh.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

namespace BlastBullets2D {

// What is drawn over what at one and the same height.
enum class YSortKind2D : int {
	BULLET,
	TRAIL,
	ATTACHMENT,
	LASER,
	LASER_GLOW,
	LASER_ARC,
	LASER_SPRITE, // five of them (LaserData2D::LOOK_SLOT_COUNT)
	EFFECT = LASER_SPRITE + 5,
	BURST,
	SHELL, // appended to keep debug row ids stable; painted immediately after TRAIL
	COUNT,
};

// Everything two bullets must have in common to be drawn by one call. Bullets
// of different volleys that do share their rows. It owns what it draws with:
// the volley may be gone before the next drawing. Letting go of one may run a
// script's farewell.
struct YSortLook2D {
	godot::Ref<godot::Mesh> mesh;
	godot::Ref<godot::Texture2D> texture;
	godot::Ref<godot::Material> material;
	TextureSettings2D settings;
	int z_index = 0;
	int light_mask = 1;
	uint32_t visibility_layer = 1;
	bool z_as_relative = true;
	bool has_colors = false;
	bool has_custom_data = false;
	bool is_mesh = false; // triangles (a laser), no MultiMesh
	YSortKind2D kind = YSortKind2D::BULLET;
	// Over (> 0) or under (< 0) the bullets of its own row. A z_index would take
	// it out of the order of the nodes around it.
	int z_in_row = 0;
	uint64_t alone = 0; // the volley's id when it has numbers of its own for the shader

	bool operator==(const YSortLook2D &other) const;
	// An effect's z_index is meant against its bullets (at `z`) while it is a
	// relative one, and against everything otherwise.
	void set_effect_z(int own, bool is_relative, int z, bool z_is_relative) {
		z_as_relative = is_relative && z_is_relative;
		z_index = is_relative ? z : own;
		z_in_row = is_relative ? own : 0;
	}
	int stride() const { return 8 + (has_colors ? 4 : 0) + (has_custom_data ? 4 : 0); }
};

// The bullets of one volley as its MultiMesh holds them, and what sets them
// apart from others of the same look: written into every bullet's own numbers,
// so a volley that fades or a node that moves needs no rows of its own.
struct YSortSource2D {
	const float *floats = nullptr; // every bullet of the volley
	const std::vector<int> *bullets = nullptr; // the ones that are shown
	int stride = 8;
	bool has_colors = false;
	godot::Transform2D to_root; // from the volley's space to the sorted node's
	godot::Color tint = godot::Color(1, 1, 1, 1);
	double offset = 0.0; // px farther down than it is drawn
	// Sorted by the bullets' places here instead of `floats` (a trail goes with
	// its bullet).
	const float *places = nullptr;
	int places_stride = 8;
	const float *offsets = nullptr; // one per bullet, on top of `offset`
	// The part of its last step a dressed bullet is drawn behind its place (the
	// shader takes it off; the step is in the two spare floats).
	double back = 0.0;
};

class YSortStage2D;

// Where a node of its own (a bullet's attachment) hangs while it is sorted: one
// canvas item at the height of its row, one below it that takes the way there
// back, so the node keeps the transform it has. A member of the node's class.
class YSortSeat2D {
public:
	explicit YSortSeat2D(godot::CanvasItem *p_node) :
			node(p_node) {}
	~YSortSeat2D();
	YSortSeat2D(const YSortSeat2D &) = delete;
	YSortSeat2D &operator=(const YSortSeat2D &) = delete;

	bool is_taken() const { return stage != nullptr; }
	// Godot hung the node below its own parent again (it came into a canvas).
	void lose() { is_placed = false; }
	// The node goes back to its own parent for good.
	void leave();
	double get_y() const { return y; }

private:
	friend class YSortStage2D;
	godot::CanvasItem *node;
	YSortStage2D *stage = nullptr;
	size_t number = 0; // among the stage's seats
	godot::RID at_row;
	godot::RID back;
	godot::Transform2D from_canvas;
	double y = 0.0;
	bool is_placed = false;
	bool stands_elsewhere() const;
	void free_items();
};

// A node's own canvas item hidden (with everything below it) without the node
// itself saying so. Godot shows it again whenever the node is shown, hidden or
// comes into the tree.
void y_sort_hide_item2d(const godot::CanvasItem *node, bool hidden);

// Bullets drawn among the children of a y-sorted node (BulletFactory2D's
// Y-Sorting): cut into rows by where they are on the y axis, one canvas item
// per row and look, which Godot sorts with the nodes around it. All plain
// RenderingServer calls: no node, no user code.
class YSortStage2D {
public:
	YSortStage2D() = default;
	~YSortStage2D();
	YSortStage2D(const YSortStage2D &) = delete;
	YSortStage2D &operator=(const YSortStage2D &) = delete;

	// One drawing: begin, everything there is, show. `from_canvas`: from the
	// world into the sorted node.
	void begin(const godot::RID &root, const godot::Transform2D &from_canvas, double step);
	// Looks nobody draws any more, for the factory to let go of where a script
	// may run.
	std::vector<YSortLook2D> take_farewells() { return std::move(farewells); }
	// In low processor mode Godot draws only after a change it knows of.
	void ask_for_a_frame();
	// Away with every row; what they drew with goes to the farewells.
	void clear();
	const godot::Transform2D &from_canvas() const { return canvas_to_root; }
	// `hint`: the caller's note of where this look was found the last time.
	void add(YSortLook2D &look, const YSortSource2D &source, int &hint);
	// Triangles, each in the row its ground is in (LaserMesh2D::grounds).
	// `offset`: px farther down.
	void add_mesh(YSortLook2D &look, const LaserMesh2D &mesh, const godot::Transform2D &to_root, const godot::Color &tint, double offset);
	// Where the mesh above has to be cut so that no triangle reaches from one
	// row into another.
	YSortCuts2D cuts(const godot::Transform2D &to_root, double offset) const { return YSortCuts2D(to_root, offset, row_step); }
	// Hangs a node of its own into the row of `place`.
	void seat(YSortSeat2D &seat, const godot::Vector2 &place, const godot::Transform2D &to_root, double offset);
	// An effect's frame, for bullets (or an effects container) at `z`.
	YSortLook2D look_of(const FXShard2D &shard, YSortKind2D kind, int z, bool z_is_relative, const TextureSettings2D &settings);
	// The quad volleys of this size share (each has one of its own otherwise).
	godot::Ref<godot::Mesh> quad_of(const godot::Vector2 &size);
	void show();
	// The canvas items of the volley that has a look of its own (`alone`).
	template <typename F>
	void each_item_of(uint64_t alone, F &&fn) const {
		for (const std::unique_ptr<Group> &group : groups) {
			if (group->look.alone == alone) {
				for (const std::unique_ptr<Row> &row : group->rows) {
					fn(row->item);
				}
			}
		}
	}

	struct Stats {
		int looks = 0;
		int rows = 0;
		int bullets = 0; // and everything else drawn like them
		int triangles = 0;
		uint64_t usec = 0;
	};
	const Stats &get_stats() const { return stats; }
	void set_usec(uint64_t usec) { stats.usec = usec; }
	// Every row shown, top to bottom.
	godot::TypedArray<godot::Dictionary> describe() const;

private:
	struct Row {
		godot::RID item;
		godot::RID multimesh;
		LaserMesh2D mesh; // instead, for triangles
		godot::PackedFloat32Array floats;
		float *write = nullptr; // floats, for the drawing being made
		int capacity = 0; // bullets it has room for
		int given = 0; // bullets Godot's MultiMesh has room for
		int count = 0; // bullets, or corners of triangles
		int number = 0; // y in steps
		int idle = 0; // drawings since it was last used
		bool shown = false;
	};
	struct Group {
		YSortLook2D look;
		std::vector<std::unique_ptr<Row>> rows;
		// Row number -> index in rows + 1 (0 = none), from `first` on.
		std::vector<int> index;
		int first = 0;
		int order = 0; // among looks at the same height: the older one below
		int idle = 0; // drawings since a bullet looked like this
		bool used = false;
	};

	struct Quad {
		godot::Vector2 size;
		godot::Ref<godot::QuadMesh> mesh;
		int idle = 0; // drawings since a volley asked for it
	};

	Group &group_for(const YSortLook2D &look, int &hint);
	Row *row_for(Group &group, int number);
	int row_number(double steps) const;
	double row_y(int number) const;
	std::unique_ptr<Row> take_row(const Group &group, int number);
	void put_away(const YSortLook2D &look, std::unique_ptr<Row> row);
	void drop_idle_rows(Group &group);
	void drop_groups();
	static void make_room(Row &row, int stride);
	static void free_row(Row &row);
	static void draw_mesh(Row &row, const YSortLook2D &look, double y);
	friend class YSortSeat2D;

	std::vector<std::unique_ptr<Group>> groups;
	std::vector<std::unique_ptr<Row>> spare[5]; // by format
	std::vector<Quad> quads;
	std::vector<YSortLook2D> farewells;
	std::vector<YSortSeat2D *> seats;
	// Scratch of add_mesh, per point: the last row it went to and its place there.
	struct Copied {
		int row;
		int32_t at;
	};
	std::vector<Copied> copied;
	godot::RID root_item;
	godot::RID bell; // draws nothing
	godot::Transform2D canvas_to_root;
	double row_step = 8.0;
	int looks_seen = 0;
	Stats stats;
};

} // namespace BlastBullets2D
