#pragma once

#include "combat/status_paint2d.hpp"
#include "core/texture_settings2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// The nodes that show statuses and hit flashes, whoever paints them. Several
// painters may share one: the last to come is seen. A picture without a
// material wears the painter's. One with a shader of its own that calls
// bb_status() gets the numbers per canvas item (its material may be shared).
// Any other sprite gets a second picture on top, which shows only the paint.
class PaintedPictures2D {
public:
	// Shows what `painter` holds now on `picture`. False: nothing can be painted
	// on this one (forgotten again). User code: last, nothing of ours is touched
	// after it.
	static bool show(CanvasItem &picture, StatusPaint2D &painter);
	// `painter` is done with it: the one before it is seen again, or nobody.
	static void leave(uint64_t picture_id, StatusPaint2D &painter);
	// The same without user code, for a destructor.
	static void forget(uint64_t picture_id, StatusPaint2D &painter);
	// Shaders may have been edited: looks at them again.
	static void look_again();
	// {picture, way, ...} of each that `painter` is seen on.
	static Array describe(const StatusPaint2D &painter);

	// A character mirrors its own draw commands, including both frames of a blend.
	static bool owns_overlay(uint64_t id, const RID &overlay);
	static RID begin_character_draw(uint64_t id, bool visible);

private:
	enum Way {
		WAY_NONE,
		WAY_MATERIAL, // it wears the painter's material
		WAY_SHADER, // its own shader paints
		WAY_OVERLAY, // a second picture on top
	};
	enum Kind {
		KIND_PLAIN, // no material, or one of ours
		KIND_CALLS, // its shader calls bb_status()
		KIND_OTHER,
	};
	// What the second picture draws.
	struct Drawn {
		uint64_t texture_id = 0;
		uint64_t mesh_id = 0;
		Rect2 to;
		Rect2 from;
		Rect2 atlas;
		bool clip = false;
		bool operator==(const Drawn &o) const { return texture_id == o.texture_id && mesh_id == o.mesh_id && to == o.to && from == o.from && atlas == o.atlas && clip == o.clip; }
	};
	struct Picture {
		uint64_t id = 0;
		std::vector<StatusPaint2D *> painters; // never empty
		Way way = WAY_NONE;
		std::array<Vector4, STATUS_INSTANCE_VECTORS2D> written{}; // WAY_SHADER
		RID overlay; // WAY_OVERLAY
		RID overlay_material;
		bool character_drawn = false;
		Drawn drawn;
		Color tint;
		int64_t light_mask = -1;
		TextureSettings2D settings;
	};

	static std::unordered_map<uint64_t, Picture> &all();
	static Picture *find(uint64_t id);
	static Kind kind_of(const Ref<Material> &material);
	static bool read(CanvasItem &picture, Drawn &r_drawn);
	static bool draw_over(uint64_t id, const RID &material);
	static void take_away(Picture &entry); // overlay and numbers, not the material
	static void follow(); // before every frame, while there is an overlay
	static void count_overlays(int delta);
	static int overlays;
};

} // namespace BlastBullets2D
