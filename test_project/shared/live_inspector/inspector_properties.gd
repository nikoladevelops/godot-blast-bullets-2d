class_name InspectorProperties
## What the live inspector lists for an object, read from Godot itself: the properties
## (get_property_list(), with the group each one belongs to) and the methods that need no argument.

## Base classes whose properties stay hidden (Node, CanvasItem, ... are not the plugin's API).
const ENGINE_CATEGORIES: Array[String] = ["Node", "CanvasItem", "Node2D", "Resource", "RefCounted", "Object", "CanvasLayer", "Area2D", "CollisionObject2D"]
const HIDDEN: Array[String] = ["script", "resource_local_to_scene", "resource_name", "resource_path"]
const ACTION_SKIP: Array[String] = ["free", "queue_free", "notify_property_list_changed", "emit_changed", "get_rid",
	"duplicate", "reset_state", "setup_local_to_scene", "get_setup_warnings"]


## Godot's property dictionaries plus "group", "subgroup" and "prefix" (what the shown name leaves out).
static func editable(obj: Object) -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	var category := ""
	var group := ""
	var subgroup := ""
	var group_prefix := ""
	var subgroup_prefix := ""
	for p in obj.get_property_list():
		var usage: int = p.usage
		if usage & PROPERTY_USAGE_CATEGORY:
			category = p.name
			group = ""
			subgroup = ""
			group_prefix = ""
			subgroup_prefix = ""
			continue
		if usage & PROPERTY_USAGE_GROUP:
			group = p.name
			group_prefix = p.hint_string
			subgroup = ""
			subgroup_prefix = ""
			continue
		if usage & PROPERTY_USAGE_SUBGROUP:
			subgroup = p.name
			subgroup_prefix = p.hint_string
			continue
		if not (usage & PROPERTY_USAGE_EDITOR) or category in ENGINE_CATEGORIES or p.name in HIDDEN:
			continue
		var d: Dictionary = p.duplicate()
		d["group"] = group if group != "" else category
		d["subgroup"] = subgroup if subgroup_prefix == "" or (p.name as String).begins_with(subgroup_prefix) else ""
		d["prefix"] = subgroup_prefix if d.subgroup != "" else group_prefix
		out.append(d)
	return out


## Changes when an edit makes the object show other properties.
static func signature(obj: Object) -> String:
	var names := PackedStringArray()
	for p in editable(obj):
		names.append(p.name)
	return ",".join(names)


## The plugin's methods without a required argument, getters and setters of properties left out.
static func actions(obj: Object) -> PackedStringArray:
	var names := PackedStringArray()
	var cls := obj.get_class()
	while cls != "" and not cls in ENGINE_CATEGORIES:
		for m in ClassDB.class_get_method_list(cls, true):
			var n: String = m.name
			if n.begins_with("_") or n in ACTION_SKIP or n in names:
				continue
			if (m.args as Array).size() - (m.default_args as Array).size() > 0:
				continue
			if n.begins_with("set_") or _is_property_getter(obj, n):
				continue
			names.append(n)
		cls = ClassDB.get_parent_class(cls)
	names.sort()
	return names


static func _is_property_getter(obj: Object, method: String) -> bool:
	if not (method.begins_with("get_") or method.begins_with("is_") or method.begins_with("has_")):
		return false
	var prop := method.trim_prefix("get_").trim_prefix("is_").trim_prefix("has_")
	return prop in obj or method.trim_prefix("get_") in obj
