#pragma once

#include "core/canvas_draw_item2d.hpp"
#include "core/color_math2d.hpp"
#include "core/property_table2d.hpp"

#include <godot_cpp/classes/engine.hpp>
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/color.hpp>

namespace BlastBullets2D {

// The Preview group of a node that draws what it stands for (formation slots,
// a zone's area): always in the editor, in the game with during_runtime. The
// node's refresh_preview() draws it between begin() and the next change.
struct NodePreview2D {
	bool enabled = true;
	bool during_runtime = false;
	godot::Color color;
	CanvasDrawItem2D item;
	bool made_it_listen = false;

	explicit NodePreview2D(const godot::Color &p_color) :
			color(p_color) { item.z_index = 4000; }

	bool wanted() const {
		return enabled && (godot::Engine::get_singleton()->is_editor_hint() || during_runtime);
	}

	// Ready for a repaint on `node`'s canvas; false (and hidden) while nothing
	// is to be drawn. The node hears its own moves only while it draws, unless
	// somebody else needs that (an Area2D moves its shapes by it, or a script).
	bool begin(godot::Node2D &node) {
		const bool want = wanted();
		if (want ? !node.is_transform_notification_enabled() : made_it_listen) {
			node.set_notify_transform(want);
			made_it_listen = want;
		}
		if (!want) {
			item.hide();
			return false;
		}
		item.ensure(node);
		item.sync(node, true);
		item.begin_draw();
		return true;
	}
};

} // namespace BlastBullets2D

// For a node with `NodePreview2D preview` and `void refresh_preview()`.
#define NODE_PREVIEW_DECLARATIONS2D()                                             \
	bool get_preview_enabled() const { return preview.enabled; }                  \
	void set_preview_enabled(bool value);                                         \
	bool get_preview_during_runtime() const { return preview.during_runtime; }    \
	void set_preview_during_runtime(bool value);                                  \
	Color get_preview_color() const { return preview.color; }                     \
	void set_preview_color(const Color &value);                                   \
	int get_preview_z_index() const { return preview.item.z_index; }              \
	void set_preview_z_index(int64_t value);                                      \
	bool get_preview_z_as_relative() const { return preview.item.z_as_relative; } \
	void set_preview_z_as_relative(bool value);

#define NODE_PREVIEW_ACCESSORS2D(Class)                                                                 \
	void Class::set_preview_enabled(bool value) {                                                       \
		if (assign_if_changed2d(preview.enabled, value)) {                                              \
			refresh_preview();                                                                          \
		}                                                                                               \
	}                                                                                                   \
	void Class::set_preview_during_runtime(bool value) {                                                \
		if (assign_if_changed2d(preview.during_runtime, value)) {                                       \
			refresh_preview();                                                                          \
		}                                                                                               \
	}                                                                                                   \
	void Class::set_preview_color(const Color &value) {                                                 \
		if (!color_is_finite2d(value)) {                                                                \
			reject_property2d<Class>("preview_color", "must be finite");                                \
		} else if (assign_if_changed2d(preview.color, value)) {                                         \
			refresh_preview();                                                                          \
		}                                                                                               \
	}                                                                                                   \
	void Class::set_preview_z_index(int64_t value) {                                                    \
		if (value < RenderingServer::CANVAS_ITEM_Z_MIN || value > RenderingServer::CANVAS_ITEM_Z_MAX) { \
			reject_property2d<Class>("preview_z_index", "must be between -4096 and 4096");              \
			return;                                                                                     \
		}                                                                                               \
		preview.item.set_z((int)value, preview.item.z_as_relative);                                     \
	}                                                                                                   \
	void Class::set_preview_z_as_relative(bool value) {                                                 \
		preview.item.set_z(preview.item.z_index, value);                                                \
	}

#define NODE_PREVIEW_BINDS2D(Class)                                                                                              \
	ADD_GROUP("Preview", "");                                                                                                    \
	BIND_PROPERTY2D(Class, preview_enabled, PropertyInfo(Variant::BOOL, "preview_enabled"));                                     \
	BIND_PROPERTY2D(Class, preview_during_runtime, PropertyInfo(Variant::BOOL, "preview_during_runtime"));                       \
	BIND_PROPERTY2D(Class, preview_color, PropertyInfo(Variant::COLOR, "preview_color"));                                        \
	BIND_PROPERTY2D(Class, preview_z_index, PropertyInfo(Variant::INT, "preview_z_index", PROPERTY_HINT_RANGE, "-4096,4096,1")); \
	BIND_PROPERTY2D(Class, preview_z_as_relative, PropertyInfo(Variant::BOOL, "preview_z_as_relative"))
