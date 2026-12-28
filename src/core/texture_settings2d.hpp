#pragma once

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/rendering_server.hpp>

namespace BlastBullets2D {

// How a node's own textures are read, "Parent Node" (the default) resolved as
// Godot resolves it for a child node. A canvas item of the plugin's own falls
// back to the project's default instead, so it is given these.
struct TextureSettings2D {
	godot::RenderingServer::CanvasItemTextureFilter filter = godot::RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT;
	godot::RenderingServer::CanvasItemTextureRepeat repeat = godot::RenderingServer::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT;

	bool operator==(const TextureSettings2D &other) const { return filter == other.filter && repeat == other.repeat; }

	static TextureSettings2D of(const godot::CanvasItem *node) {
		godot::CanvasItem::TextureFilter f = godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE;
		godot::CanvasItem::TextureRepeat r = godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE;
		for (const godot::CanvasItem *c = node; c != nullptr && (f == godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE || r == godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE); c = godot::Object::cast_to<godot::CanvasItem>(c->get_parent())) {
			if (f == godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE) {
				f = c->get_texture_filter();
			}
			if (r == godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE) {
				r = c->get_texture_repeat();
			}
		}
		TextureSettings2D out;
		if (f != godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE) {
			out.filter = (godot::RenderingServer::CanvasItemTextureFilter)f;
		}
		if (r != godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE) {
			out.repeat = (godot::RenderingServer::CanvasItemTextureRepeat)r;
		}
		return out;
	}

	void give_to(const godot::RID &item) const {
		godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
		rs->canvas_item_set_default_texture_filter(item, filter);
		rs->canvas_item_set_default_texture_repeat(item, repeat);
	}
};

} // namespace BlastBullets2D
