#pragma once

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_float32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// One layer of a spawner's pattern preview (the dots with their track and
// rings, or the arrows): a RenderingServer canvas item that is a child of the
// generator's canvas item, never a Node. It draws in generator space (the
// generator's transform, visibility and z apply like they did to the old
// holder node), so a generator move costs nothing; the spin is the item's
// own transform (set_pose), so a spinning preview costs O(1) per frame and
// redraws only when the geometry changes. No tree signal, no user code, never
// saved, never found by get_node() or a marker scan. Owned by the spawner
// (SpawnerPreview2D): destroying it frees the item.
class PatternPreviewDraw2D {
public:
	enum LayerKind {
		LAYER_DOTS = 0,
		LAYER_ARROWS
	};

	LayerKind kind = LAYER_DOTS;

	// Snapshot data (generator-local). Assigned by rebuild_preview(),
	// consumed by redraw(). Plain values: the layer never reads the spawner.
	PackedVector2Array dots;
	Color dot_color = Color(1.0, 0.05, 0.05);
	float dot_radius = 4.0f;
	// Bullet-0 emphasis: drawn last, in its own color and bigger, so the
	// pattern start (anchor / reverse / loop seam) reads at a glance.
	bool show_first_marker = true;
	Color first_dot_color = Color(1.0, 0.85, 0.2);
	float first_dot_radius_scale = 1.6f;
	// Track underlay: the shape/loop/curve bullets ride on, drawn as
	// individual segments under the dots so sparse volleys still show the
	// whole track. Empty when the mode has no drawable track. Width <= 0
	// hides it.
	PackedVector2Array path_points;
	Color path_color = Color(0.3, 0.85, 1.0, 0.55);
	float path_width = 2.0f;
	bool path_closed = false;
	// Layer rings: one closed run per extra outline layer (LAYERS placement),
	// INF-separated like the track strips, pre-closed at build time. Drawn
	// in layer_path_color with path_width, never antialiased.
	PackedVector2Array layer_path_points;
	Color layer_path_color = Color(1.0, 1.0, 0.0, 0.55);
	PackedVector2Array arrow_tails;
	PackedVector2Array arrow_dirs;
	Color arrow_color = Color(1.0, 0.05, 0.05);
	float arrow_length = 16.0f;
	float arrow_width = 2.0f;
	float arrow_head_length = 8.0f;
	float arrow_head_width = 10.0f;
	// A laser's beam: a translucent band of the beam's width from the muzzle
	// (band_back behind each tail) over band_length. 0 = no band.
	float arrow_band_width = 0.0f;
	float arrow_band_back = 0.0f;
	float arrow_band_length = 0.0f;
	// Collision-ring overlay: per-dot outline circle approximating the
	// volley hitbox (bounding radius of the spawn data's shape). <= 0 hides.
	float ring_radius = 0.0f;
	Color ring_color = Color(1.0, 1.0, 1.0, 0.7f);
	float ring_width = 1.5f;

	// Instrumentation for tests/benchmarks: how many times redraw() ran.
	int debug_draw_count = 0;
	// The data changed since the last redraw (the spawner flushes once per
	// frame, like a node's queue_redraw).
	bool dirty = false;
	bool linear_colors = false; // of the MultiMeshes: the viewport has HDR 2D

	PatternPreviewDraw2D() = default;
	PatternPreviewDraw2D(const PatternPreviewDraw2D &) = delete;
	PatternPreviewDraw2D &operator=(const PatternPreviewDraw2D &) = delete;
	~PatternPreviewDraw2D();

	void set_dots_data(const PackedVector2Array &p_dots, const Color &p_color, float p_radius);
	void set_first_marker(bool p_show, const Color &p_color, float p_radius_scale);
	void set_path_data(const PackedVector2Array &p_points, const Color &p_color, float p_width, bool p_closed);
	void set_layer_path_data(const PackedVector2Array &p_points, const Color &p_color);
	void set_arrows_data(const PackedVector2Array &p_tails, const PackedVector2Array &p_dirs, const Color &p_color, float p_length, float p_width, float p_head_length, float p_head_width, float p_band_width = 0.0f, float p_band_back = 0.0f, float p_band_length = 0.0f);
	void set_rings_data(float p_radius, const Color &p_color, float p_width);

	// Creates the item under `parent` (the generator) the first time, or
	// moves it there when the generator changed (a retarget, or the old one
	// was freed). Draws after the parent's own children like the holder node
	// it replaces (the last child), and follows the parent's physics
	// interpolation like a child node would.
	void attach(const CanvasItem *parent);
	// The generator this layer draws under is gone (freed): the item has no
	// canvas any more. One ObjectDB lookup.
	bool lost() const;
	uint64_t get_parent_id() const { return parent_id; }

	// The spin (and muzzle offset), as the item's transform: no redraw.
	void set_pose(const Transform2D &p_pose);
	const Transform2D &get_pose() const { return pose; }
	void set_z(int p_z_index, bool p_z_as_relative);
	int get_z_index() const { return z_index; }
	bool is_z_relative() const { return z_as_relative; }

	// Clears the item and draws the snapshot (only from the spawner's
	// per-frame flush or a rebuild).
	void redraw();

	// What the item shows (tests: the preview has no node to inspect).
	Dictionary describe() const;

private:
	RID item;
	uint64_t parent_id = 0;
	Transform2D pose;
	int z_index = 0;
	bool z_as_relative = true;
	bool interpolated = false;

	// Batched glyphs (one multimesh per kind instead of N canvas commands).
	// Rebuilt in redraw() from the snapshot; unit meshes reused.
	Ref<MultiMesh> dots_multimesh;
	Ref<MultiMesh> rings_multimesh;
	Ref<MultiMesh> heads_multimesh;
	PackedFloat32Array glyph_buffer; // reused set_buffer scratch
	Ref<ArrayMesh> dot_mesh; // unit disc
	Ref<ArrayMesh> ring_mesh; // annulus at ring_mesh_radius/width
	real_t ring_mesh_radius = -1.0;
	real_t ring_mesh_width = -1.0;
	Ref<ArrayMesh> head_mesh; // arrow head, tip at +X
	real_t head_mesh_length = -1.0;
	real_t head_mesh_width = -1.0;
	// Reused draw scratch (no per-redraw allocations).
	PackedVector2Array draw_scratch;
	PackedVector2Array run_scratch;
};

} // namespace BlastBullets2D
