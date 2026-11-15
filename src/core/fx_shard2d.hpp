#pragma once

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/multi_mesh.hpp>
#include <godot_cpp/classes/node.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/texture2d.hpp>
#include <godot_cpp/core/object.hpp>
#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rid.hpp>

#include <cstdint>

namespace BlastBullets2D {

// One effect shard (a trail layer's or a one-shot effect's frame): a
// RenderingServer canvas item drawing its MultiMesh with one baked texture,
// child of its owner's canvas item (a volley, or the factory's effects
// container), so it follows the owner's transform, visibility and modulate
// like the MultiMeshInstance2D child it replaces. Never a Node: no
// visibility_changed or tree signal (the move loop runs no user code when it
// shows or hides one), no script can free it, never saved. Owned by its bake
// (std::unique_ptr): destroying it frees the item.
class FXShard2D {
public:
	godot::RID item;
	godot::Ref<godot::MultiMesh> multimesh;
	godot::Ref<godot::Texture2D> texture;
	godot::Ref<godot::Material> material;
	godot::Color modulate = godot::Color(1, 1, 1, 1);
	int z_index = 0;
	bool z_as_relative = true;
	int visibility_layer = 1;
	int light_mask = 1;
	bool visible = false; // what the item was given (the server has no getter)
	uint64_t parent_id = 0; // the owner node: gone = the shard is lost

	FXShard2D() = default;
	FXShard2D(const FXShard2D &) = delete;
	FXShard2D &operator=(const FXShard2D &) = delete;
	~FXShard2D() {
		if (item.is_valid()) {
			godot::RenderingServer::get_singleton()->free_rid(item);
		}
	}

	// Creates the item under `parent` (a CanvasItem), hidden, drawing
	// `multimesh` with `texture`, with the given look.
	void create(godot::CanvasItem *parent) {
		godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
		item = rs->canvas_item_create();
		parent_id = (uint64_t)parent->get_instance_id();
		rs->canvas_item_set_parent(item, parent->get_canvas_item());
		rs->canvas_item_set_visible(item, false); // a new item starts visible
		visible = false;
		// The plugin runs its own physics interpolation (instance writes in
		// the interpolation pass): the node it replaces opted out too.
		rs->canvas_item_set_interpolated(item, false);
		rs->canvas_item_set_modulate(item, modulate);
		rs->canvas_item_set_z_index(item, z_index);
		rs->canvas_item_set_z_as_relative_to_parent(item, z_as_relative);
		rs->canvas_item_set_visibility_layer(item, (uint32_t)visibility_layer);
		rs->canvas_item_set_light_mask(item, light_mask);
		rs->canvas_item_set_material(item, material.is_valid() ? material->get_rid() : godot::RID());
		sync_texture_settings(parent);
		rs->canvas_item_add_multimesh(item, multimesh->get_rid(), texture.is_valid() ? texture->get_rid() : godot::RID());
	}

	// A child node set to "Parent Node" filter / repeat (the default) took
	// its parent's effective value; a canvas item falls back to the
	// project default instead, so the effective value is copied (again on
	// the owner's redraw: a script may change it).
	void sync_texture_settings(const godot::CanvasItem *parent) {
		if (!item.is_valid()) {
			return;
		}
		godot::CanvasItem::TextureFilter filter = godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE;
		godot::CanvasItem::TextureRepeat repeat = godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE;
		for (const godot::CanvasItem *c = parent; c != nullptr && (filter == godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE || repeat == godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE); c = godot::Object::cast_to<godot::CanvasItem>(c->get_parent())) {
			if (filter == godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE) {
				filter = c->get_texture_filter();
			}
			if (repeat == godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE) {
				repeat = c->get_texture_repeat();
			}
		}
		godot::RenderingServer *rs = godot::RenderingServer::get_singleton();
		rs->canvas_item_set_default_texture_filter(item, filter == godot::CanvasItem::TEXTURE_FILTER_PARENT_NODE ? godot::RenderingServer::CANVAS_ITEM_TEXTURE_FILTER_DEFAULT : (godot::RenderingServer::CanvasItemTextureFilter)filter);
		rs->canvas_item_set_default_texture_repeat(item, repeat == godot::CanvasItem::TEXTURE_REPEAT_PARENT_NODE ? godot::RenderingServer::CANVAS_ITEM_TEXTURE_REPEAT_DEFAULT : (godot::RenderingServer::CanvasItemTextureRepeat)repeat);
	}

	void set_visible(bool p_visible) {
		visible = p_visible;
		godot::RenderingServer::get_singleton()->canvas_item_set_visible(item, p_visible);
	}
	bool is_visible() const { return visible; }
	const godot::Ref<godot::MultiMesh> &get_multimesh() const { return multimesh; }

	// What it draws, for debug readouts (tests decode the buffer).
	godot::Dictionary describe() const {
		godot::Dictionary row;
		row["multimesh"] = multimesh;
		row["texture"] = texture;
		row["material"] = material;
		row["modulate"] = modulate;
		row["z_index"] = z_index;
		row["z_as_relative"] = z_as_relative;
		row["visibility_layer"] = visibility_layer;
		row["light_mask"] = light_mask;
		row["visible"] = visible;
		return row;
	}

	// The owner node is gone (a script freed the effects container): the
	// item has no canvas any more. Cold paths only (one ObjectDB lookup).
	bool lost() const {
		return parent_id == 0 || godot::ObjectDB::get_instance(godot::ObjectID(parent_id)) == nullptr;
	}
};

} // namespace BlastBullets2D
