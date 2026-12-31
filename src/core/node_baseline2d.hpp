#pragma once

#include <vector>

#include "core/cached_string_names2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/class_db_singleton.hpp>
#include <godot_cpp/classes/node2d.hpp>

namespace BlastBullets2D {
using namespace godot;

// A pooled plugin node (a volley, a laser) is handed to the next owner as a
// neutral node: what a previous owner's script added to it must not leak.

// User groups (engine-internal groups start with '_') and metadata.
inline void strip_user_decorations2d(Node2D *node) {
	const TypedArray<StringName> groups = node->get_groups();
	for (int g = 0; g < groups.size(); ++g) {
		const StringName group = groups[g];
		if (!String(group).begins_with("_")) {
			node->remove_from_group(group);
		}
	}
	const TypedArray<StringName> meta_keys = node->get_meta_list();
	for (int m = 0; m < meta_keys.size(); ++m) {
		node->remove_meta(meta_keys[m]);
	}
}

// Signal listeners, on Godot's signals too (draw, visibility_changed,
// texture_changed, tree_exiting...): they belong to the life that connected
// them. Call it after free_user_children2d: Godot connects a child's viewport
// to its parent's child_order_changed and takes that back itself.
inline void drop_signal_listeners2d(Node2D *node, const StringName &class_name, std::vector<StringName> &names) {
	if (names.empty()) {
		const TypedArray<Dictionary> signals = ClassDBSingleton::get_singleton()->class_get_signal_list(class_name);
		names.reserve((size_t)signals.size());
		for (int64_t i = 0; i < signals.size(); ++i) {
			names.push_back(((Dictionary)signals[i])["name"]);
		}
	}
	for (const StringName &name : names) {
		if (!node->has_connections(name)) {
			continue; // the common release: no array built
		}
		const TypedArray<Dictionary> connections = node->get_signal_connection_list(name);
		for (int64_t i = 0; i < connections.size(); ++i) {
			const Callable callable = ((Dictionary)connections[i])["callable"];
			if (node->is_connected(name, callable)) { // a dropped Callable is user code: it may disconnect others
				node->disconnect(name, callable);
			}
		}
	}
}

// Child nodes: a volley or a laser owns none, so every child is a previous
// owner's (a light, a marker a script parented). They go with that life:
// removed now (the next owner never draws them) and freed at the frame's
// end. Removing runs tree signals: callers hold the user-code scope.
inline void free_user_children2d(Node2D *node) {
	if (node->get_child_count(true) == 0) {
		return; // the common release: no array built
	}
	// Ids first, each resolved through ObjectDB: removing a child runs its
	// tree handlers (user code) that may free a later one, and the Variant
	// of a freed node must never be read (godot-cpp's Object conversion
	// dereferences it).
	const int count = node->get_child_count(true);
	std::vector<uint64_t> ids;
	ids.reserve((size_t)count);
	for (int c = 0; c < count; ++c) {
		ids.push_back(node->get_child(c, true)->get_instance_id());
	}
	for (const uint64_t id : ids) {
		Node *child = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(id)));
		if (child == nullptr || child->get_parent() != node) {
			continue; // a tree handler of an earlier child moved or freed it
		}
		node->remove_child(child);
		child->queue_free();
	}
}

// Node/CanvasItem/Node2D settings the plugin never seeds: a previous owner's
// change (moved node, top_level, filtering, sorting, process mode...) must
// not leak into the next life. Each setter runs only when the value actually
// changed (the common pooled release costs reads).
inline void restore_node_baseline2d(Node2D *node) {
	if (node->get_modulate() != Color(1, 1, 1, 1)) {
		node->set_modulate(Color(1, 1, 1, 1));
	}
	if (node->get_self_modulate() != Color(1, 1, 1, 1)) {
		node->set_self_modulate(Color(1, 1, 1, 1));
	}
	if (node->get_light_mask() != 1) {
		node->set_light_mask(1);
	}
	if (node->get_visibility_layer() != 1) {
		node->set_visibility_layer(1);
	}
	if (node->get_process_mode() != Node::PROCESS_MODE_INHERIT) {
		node->set_process_mode(Node::PROCESS_MODE_INHERIT);
	}
	if (node->get_process_thread_group() != Node::PROCESS_THREAD_GROUP_INHERIT) {
		node->set_process_thread_messages(0);
		node->set_process_thread_group_order(0);
		node->set_process_thread_group(Node::PROCESS_THREAD_GROUP_INHERIT); // the factory's: the main thread
	}
	if (node->get_process_priority() != 0) {
		node->set_process_priority(0);
	}
	if (node->get_physics_process_priority() != 0) {
		node->set_physics_process_priority(0);
	}
	if (node->is_draw_behind_parent_enabled()) {
		node->set_draw_behind_parent(false);
	}
	if (node->is_set_as_top_level()) {
		node->set_as_top_level(false);
	}
	if (node->get_clip_children_mode() != CanvasItem::CLIP_CHILDREN_DISABLED) {
		node->set_clip_children_mode(CanvasItem::CLIP_CHILDREN_DISABLED);
	}
	if (!node->is_z_relative()) {
		node->set_z_as_relative(true);
	}
	if (node->is_y_sort_enabled()) {
		node->set_y_sort_enabled(false);
	}
	if (node->get_texture_filter() != CanvasItem::TEXTURE_FILTER_PARENT_NODE) {
		node->set_texture_filter(CanvasItem::TEXTURE_FILTER_PARENT_NODE);
	}
	if (node->get_texture_repeat() != CanvasItem::TEXTURE_REPEAT_PARENT_NODE) {
		node->set_texture_repeat(CanvasItem::TEXTURE_REPEAT_PARENT_NODE);
	}
	if (node->get_use_parent_material()) {
		node->set_use_parent_material(false);
	}
	if (node->get_transform() != Transform2D()) {
		node->set_transform(Transform2D());
	}
	// Newer engines add CanvasItem.oversampling_with_scale: restore it when
	// the running engine has it (absent properties read as nil).
	const StringName &oversampling_name = CachedStringNames2D::get().oversampling_with_scale;
	const Variant oversampling = node->get(oversampling_name);
	if (oversampling.get_type() == Variant::INT && (int64_t)oversampling != 0) {
		node->set(oversampling_name, 0);
	}
}

} // namespace BlastBullets2D
