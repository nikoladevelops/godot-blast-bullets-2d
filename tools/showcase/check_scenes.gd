extends "../tool_tree.gd"
## Every `key = value` of every [sub_resource] and [node] block of a scene
## must name a real property (a typo in a hand-written .tscn is silent).
##   godot --headless --path test_project --script ../tools/showcase/check_scenes.gd -- res://a.tscn ...

func _initialize() -> void:
	var bad := 0
	for path in OS.get_cmdline_user_args():
		bad += _check(path)
	print("checked %d scene(s): %d problem(s)" % [OS.get_cmdline_user_args().size(), bad])
	quit(1 if bad > 0 else 0)


func _props_of(cls: String) -> Dictionary:
	var out := {}
	for p in ClassDB.class_get_property_list(cls):
		out[p.name] = true
	return out


func _check(path: String) -> int:
	var bad := 0
	var packed := load(path) as PackedScene
	if packed == null:
		print("%s: does not load" % path)
		return 1
	var root := packed.instantiate()
	var text := FileAccess.get_file_as_string(path)
	var known := {}
	var node: Node = null
	var where := ""
	var skip := true
	for line in text.split("\n"):
		if line.begins_with("[sub_resource"):
			var cls := line.get_slice('type="', 1).get_slice('"', 0)
			known = _props_of(cls)
			# Theme items and shader uniforms belong to this particular
			# resource. Match the entire path, including the item name.
			if cls in ["Theme", "ShaderMaterial"]:
				var id := line.get_slice('id="', 1).get_slice('"', 0)
				var resource := ResourceLoader.get_cached_ref(path + "::" + id)
				if resource != null:
					for prop in resource.get_property_list():
						known[prop.name] = true
			node = null
			skip = cls == "Resource" # scripted: its vars are not in ClassDB
			where = line
		elif line.begins_with("[node"):
			var n := line.get_slice('name="', 1).get_slice('"', 0)
			var parent := line.get_slice('parent="', 1).get_slice('"', 0) if line.contains('parent="') else ""
			node = root if parent == "" else root.get_node_or_null(n if parent == "." else parent + "/" + n)
			skip = false
			where = line
			if node == null:
				print("%s: node not found for %s" % [path, line])
				bad += 1
				skip = true
		elif line.begins_with("["):
			skip = true
		elif not skip and line.contains(" = ") and not line.begins_with(" ") and not line.begins_with("\t") and not line.begins_with('"') and not line.begins_with("}"):
			var full := line.get_slice(" = ", 0)
			var key := full.get_slice("/", 0)
			var ok: bool = (full in node or key in node) if node != null else (known.has(full) or known.has(key))
			if not ok:
				print("%s: unknown property '%s' in %s" % [path, key, where])
				bad += 1
	root.free()
	return bad
