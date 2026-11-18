#pragma once

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>

namespace BlastBullets2D {

// A drawing the plugin owns (previews, debug overlays) as a RenderingServer
// canvas item on its owner's canvas (canvas coordinates, like a top-level
// child), never a Node: no tree signal, no script free(), never saved, never
// found by get_node(). What a child would inherit (visibility, visibility
// layer, light mask) is copied from the owner on every sync: the server has
// no getters, so nothing is cached as "already set" (a new item starts
// VISIBLE; a cached flag that drifted once showed a hidden owner's drawing).
struct CanvasDrawItem2D {
	godot::RID item;
	bool shown = false; // what the last sync set
	int draws = 0; // repaints (tests: redraw only when the snapshot changed)
	int z_index = 0; // what the item was given (the server has no getter)
	bool z_as_relative = true;

	bool valid() const { return item.is_valid(); }

	// Creates the item on `owner`'s canvas (hidden) when it does not exist.
	void ensure(const godot::CanvasItem &owner) {
		if (item.is_valid()) {
			return;
		}
		godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
		item = rs->canvas_item_create();
		rs->canvas_item_set_parent(item, owner.get_canvas());
		rs->canvas_item_set_visible(item, false);
		rs->canvas_item_set_z_index(item, z_index);
		rs->canvas_item_set_z_as_relative_to_parent(item, z_as_relative);
		shown = false;
	}

	// Shows the item when `want` and the owner is visible in the tree.
	void sync(const godot::CanvasItem &owner, bool want) {
		if (!item.is_valid()) {
			return;
		}
		godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
		shown = want && owner.is_visible_in_tree();
		rs->canvas_item_set_visible(item, shown);
		rs->canvas_item_set_visibility_layer(item, owner.get_visibility_layer());
		rs->canvas_item_set_light_mask(item, owner.get_light_mask());
	}

	void hide() {
		if (item.is_valid()) {
			godot::RenderingServer::get_singleton()->canvas_item_set_visible(item, false);
		}
		shown = false;
	}

	void set_z(int p_z_index, bool p_z_as_relative) {
		z_index = p_z_index;
		z_as_relative = p_z_as_relative;
		if (item.is_valid()) {
			godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
			rs->canvas_item_set_z_index(item, z_index);
			rs->canvas_item_set_z_as_relative_to_parent(item, z_as_relative);
		}
	}

	// Clears the item for a repaint.
	void begin_draw() {
		godot::RenderingServer::get_singleton()->canvas_item_clear(item);
		++draws;
	}

	void free_item() {
		if (item.is_valid()) {
			godot::RenderingServer::get_singleton()->free_rid(item);
			item = godot::RID();
		}
		shown = false;
	}
};

// Exactly what CanvasItem::draw_rect(rect, color, filled, width) records
// (non-antialiased): a filled rect; an outline as a closed 5-point polyline,
// or a grown rect when the width reaches a side. A rect whose corners leave
// float32 (a finite position plus a finite size past FLT_MAX) draws nothing
// and returns false: non-finite points crash the editor's renderer.
inline bool canvas_draw_rect2d(const godot::RID &item, const godot::Rect2 &p_rect, const godot::Color &color, bool filled, real_t width) {
	godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
	const godot::Rect2 rect = p_rect.abs();
	if (!rect.position.is_finite() || !(rect.position + rect.size).is_finite() || !(rect.grow((real_t)0.5 * width).get_end()).is_finite()) {
		return false;
	}
	if (filled) {
		rs->canvas_item_add_rect(item, rect, color, false);
	} else if (width >= rect.size.width || width >= rect.size.height) {
		rs->canvas_item_add_rect(item, rect.grow((real_t)0.5 * width), color, false);
	} else {
		godot::PackedVector2Array points;
		points.resize(5);
		points.set(0, rect.position);
		points.set(1, rect.position + godot::Vector2(rect.size.x, 0));
		points.set(2, rect.position + rect.size);
		points.set(3, rect.position + godot::Vector2(0, rect.size.y));
		points.set(4, rect.position);
		rs->canvas_item_add_polyline(item, points, godot::PackedColorArray({ color }), width, false);
	}
	return true;
}

} // namespace BlastBullets2D
