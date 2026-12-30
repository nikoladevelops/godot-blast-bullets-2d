extends Node
## Behavior snapshot for refactors (driven by tools/api_snapshot.py):
##   godot --headless --fixed-fps 60 --path test_project res://snapshot/api_snapshot.tscn \
##         -- --out=/abs/snapshot.json
## Dumps what the plugin does as short hashes, so a pure refactor can prove it
## changed NOTHING observable: the ClassDB surface of every plugin class, every
## static BulletPatterns2D helper over defaults + perturbed arguments, every
## spawner pattern source (transforms + preview) under every visible knob, setter
## outcomes for hostile values, and deterministic volley flight traces. Every
## entry also records the errors/warnings pushed while it ran (exact text).

const H := preload("res://tests/common/blast_test_helpers.gd")

const AMOUNTS := [-1, 0, 1, 2, 7, 24, 10001]
const TRACE_STEP := 1.0 / 60.0


## Records every error/warning text (no file/line: those move with refactors).
class Capture extends Logger:
	var mutex := Mutex.new()
	var lines := PackedStringArray()

	func _log_error(_function: String, _file: String, _line: int, code: String, rationale: String,
			_editor_notify: bool, error_type: int, _script_backtraces: Array[ScriptBacktrace]) -> void:
		mutex.lock()
		lines.append("%d:%s%s" % [error_type, code, ("|" + rationale) if rationale != "" else ""])
		mutex.unlock()

	func take() -> PackedStringArray:
		mutex.lock()
		var out := lines
		lines = PackedStringArray()
		mutex.unlock()
		return out


var cap := Capture.new()
var out := {}
## Errors of a double evaluation's first pass, re-queued for the next _rec.
var push_warning_text := PackedStringArray()
var markers: Array = [Transform2D.IDENTITY, Transform2D(0.4, Vector2(1.25, 0.8), 0.0, Vector2(30, -12))]


func _ready() -> void:
	Engine.physics_ticks_per_second = 60
	var out_path := ""
	var only := ""
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out_path = arg.substr(6)
		elif arg.begins_with("--only="):
			only = arg.substr(7)
	if out_path == "":
		push_error("api_snapshot: pass -- --out=/abs/path.json")
		get_tree().quit(2)
		return
	OS.add_logger(cap)
	var sections := {
		"surface": _snap_surface,
		"patterns": _snap_patterns,
		"generate": _snap_generate,
		"layouts": _snap_layouts,
		"spawner": _snap_spawner,
		"setters": _snap_setters,
		"traces": _snap_traces,
		"volley_api": _snap_volley_api,
		"sound": _snap_sound,
		"flock": _snap_flock,
		"split": _snap_split,
		"formation": _snap_formation,
		"zone": _snap_zone,
		"turret": _snap_turret,
		"look": _snap_look,
		"laser_look": _snap_laser_look,
		"weapons": _snap_weapons,
		"escort": _snap_escort,
		"y_sort": _snap_y_sort,
		"lasers": _snap_lasers,
		"combat": _snap_combat,
		"actors": _snap_actors,
		"bullet_status": _snap_traces,
	}
	for section_name in sections:
		if only != "" and not (section_name in only.split(",")):
			continue
		out[section_name] = {}
		cap.take()
		await sections[section_name].call(section_name)
	OS.remove_logger(cap)
	var f := FileAccess.open(out_path, FileAccess.WRITE)
	if f == null:
		push_error("api_snapshot: cannot write " + out_path)
		get_tree().quit(3)
		return
	f.store_string(JSON.stringify(out, " ", true))
	f.close()
	await get_tree().process_frame
	get_tree().quit(0)


# ---- recording ---------------------------------------------------------------

func _hash(v: Variant) -> String:
	var ctx := HashingContext.new()
	ctx.start(HashingContext.HASH_SHA256)
	ctx.update(var_to_bytes(v))
	return ctx.finish().hex_encode().substr(0, 16)


func _sample(v: Variant) -> String:
	var s := ""
	if v is Array or (typeof(v) >= TYPE_PACKED_BYTE_ARRAY and typeof(v) <= TYPE_PACKED_VECTOR4_ARRAY):
		var parts := PackedStringArray()
		for i in mini(v.size(), 2):
			parts.append(var_to_str(v[i]))
		s = "n=%d %s" % [v.size(), ", ".join(parts)]
	else:
		s = var_to_str(v)
	return s.substr(0, 200)


func _rec(section: String, key: String, value: Variant, errors: PackedStringArray = PackedStringArray()) -> void:
	var errs := errors.duplicate()
	errs.append_array(push_warning_text)
	push_warning_text = PackedStringArray()
	errs.append_array(cap.take())
	var k := key
	var dup := 2
	while out[section].has(k):
		k = "%s#%d" % [key, dup]
		dup += 1
	out[section][k] = {"h": _hash(value), "s": _sample(value), "e": Array(errs)}


# ---- 1. ClassDB surface ------------------------------------------------------

func _prop_info(p: Dictionary) -> String:
	return "%s:%s:%s:%s:%s:%s" % [p.get("name"), type_string(p.get("type", 0)), p.get("class_name", ""),
			p.get("hint", 0), p.get("hint_string", ""), p.get("usage", 0)]


## The class and its plugin ancestors (an abstract plugin base such as
## PatternSpawner2D): moving a member between them is not a surface change.
func _plugin_chain(cls: StringName) -> Array:
	var chain: Array = [cls]
	var parent := ClassDB.get_parent_class(cls)
	while parent != &"" and ClassDB.class_get_api_type(parent) == ClassDB.API_EXTENSION:
		chain.append(parent)
		parent = ClassDB.get_parent_class(parent)
	return chain


## Every class of the plugin but its load check: a new one joins by itself.
func _plugin_classes() -> Array[StringName]:
	var classes: Array[StringName] = []
	for cls in ClassDB.get_class_list():
		if ClassDB.class_get_api_type(cls) == ClassDB.API_EXTENSION and not String(cls).begins_with("PluginLoadCheck"):
			classes.append(cls)
	classes.sort()
	return classes


func _snap_surface(section: String) -> void:
	for cls in _plugin_classes():
		var chain := _plugin_chain(cls)
		var methods := {}
		for owner_cls in chain:
			for m in ClassDB.class_get_method_list(owner_cls, true):
				var args := PackedStringArray()
				for a in m.get("args", []):
					args.append(_prop_info(a))
				var defs := PackedStringArray()
				for d in m.get("default_args", []):
					defs.append("%s=%s" % [type_string(typeof(d)), var_to_str(d)])
				methods[m["name"]] = {"args": args, "defaults": defs, "flags": m.get("flags", 0),
						"return": _prop_info(m.get("return", {}))}
		var names := methods.keys()
		names.sort()
		for n in names:
			_rec(section, "%s.method.%s" % [cls, n], methods[n])
		# Sorted: the inspector order is locked by the group-order suites.
		var props := PackedStringArray()
		for owner_cls in chain:
			for p in ClassDB.class_get_property_list(owner_cls, true):
				if int(p.get("usage", 0)) & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY):
					continue
				props.append(_prop_info(p))
				var value: Variant = ClassDB.class_get_property_default_value(cls, p["name"])
				_rec(section, "%s.default.%s" % [cls, p["name"]], (value as Object).get_class() if value is Object else var_to_str(value))
		props.sort()
		_rec(section, "%s.properties" % cls, props)
		var sigs := PackedStringArray()
		for owner_cls in chain:
			for s in ClassDB.class_get_signal_list(owner_cls, true):
				var args := PackedStringArray()
				for a in s.get("args", []):
					args.append(_prop_info(a))
				sigs.append("%s(%s)" % [s["name"], ", ".join(args)])
		sigs.sort()
		_rec(section, "%s.signals" % cls, sigs)
		var consts := PackedStringArray()
		for owner_cls in chain:
			for c in ClassDB.class_get_integer_constant_list(owner_cls, true):
				consts.append("%s=%d enum=%s" % [c, ClassDB.class_get_integer_constant(owner_cls, c),
						ClassDB.class_get_integer_constant_enum(owner_cls, c, true)])
		consts.sort()
		_rec(section, "%s.constants" % cls, consts)
		_rec(section, "%s.parent" % cls, ClassDB.get_parent_class(chain[-1]))


# ---- 2. Static BulletPatterns2D helpers ---------------------------------------

func _ring_volley(n: int) -> Array:
	var arr: Array = []
	for i in n:
		var a := TAU * i / n
		arr.append(Transform2D(a, Vector2(cos(a), sin(a)) * 90.0))
	return arr


func _candidates(_cls: StringName, arg: Dictionary) -> Array:
	var t: int = arg.get("type", TYPE_NIL)
	var cn: String = arg.get("class_name", "")
	var n: String = arg.get("name", "")
	if t == TYPE_INT and cn.contains("."):
		var parts := cn.split(".")
		var vals := []
		for c in ClassDB.class_get_enum_constants(parts[0], parts[1], true):
			vals.append(ClassDB.class_get_integer_constant(parts[0], c))
		return vals
	match t:
		TYPE_INT:
			if n in ["transforms_amount", "amount", "count"]:
				return [7, 1, 24]
			return [1, 2, 3, 0, 5, -1]
		TYPE_FLOAT:
			return [37.5, 0.6, 2.5, 120.0, -15.0, 0.0]
		TYPE_BOOL:
			return [true, false]
		TYPE_VECTOR2:
			return [Vector2(120, 40), Vector2(0, 1), Vector2(-60, 25)]
		TYPE_TRANSFORM2D:
			return markers
		TYPE_PACKED_VECTOR2_ARRAY:
			return [PackedVector2Array([Vector2(0, 0), Vector2(100, 0), Vector2(100, 80), Vector2(30, 120)]),
					PackedVector2Array([Vector2(0, 0), Vector2(200, 10)])]
		TYPE_PACKED_FLOAT32_ARRAY:
			return [PackedFloat32Array([1.0, 1.4, 2.0]), PackedFloat32Array()]
		TYPE_PACKED_INT32_ARRAY:
			return [PackedInt32Array([1, 3]), PackedInt32Array()]
		TYPE_DICTIONARY:
			return [{}, {"radius": 90.0, "count": 9}]
		TYPE_ARRAY:
			return [_ring_volley(7), []]
	return [null]


## Evaluates `f` twice under the same global seed; a result that re-rolls
## (unseeded RNG path) is recorded by size only. The first pass's errors are
## queued for the next _rec.
func _stable(f: Callable) -> Variant:
	seed(12345)
	var a: Variant = f.call()
	push_warning_text.append_array(cap.take())
	seed(12345)
	var b: Variant = f.call()
	cap.take()
	if _hash(a) != _hash(b):
		return "nondet n=%d" % (a.size() if (a is Array or a is Dictionary) else -1)
	return a


## Calls a static method twice under the same global seed: equal results are
## hashed, differing ones (unseeded RNG paths) only record their size.
func _call_static_twice(cls: StringName, m: StringName, args: Array) -> Array:
	seed(12345)
	var a: Variant = ClassDB.class_call_static.callv([cls, m] + args)
	var errs := cap.take()
	seed(12345)
	var b: Variant = ClassDB.class_call_static.callv([cls, m] + args)
	cap.take()
	if _hash(a) != _hash(b):
		var n: int = a.size() if (a is Array or a is Dictionary) else -1
		return ["nondet n=%d" % n, errs]
	return [a, errs]


func _snap_static_method(section: String, cls: StringName, info: Dictionary) -> void:
	var method_name: StringName = info["name"]
	var args: Array = info.get("args", [])
	var defs: Array = info.get("default_args", [])
	var nreq := args.size() - defs.size()
	var base := []
	var amount_i := -1
	var marker_i := -1
	for i in args.size():
		base.append(_candidates(cls, args[i])[0] if i < nreq else defs[i - nreq])
		if args[i]["name"] in ["transforms_amount", "amount", "count"]:
			amount_i = i
		if args[i]["type"] == TYPE_TRANSFORM2D and marker_i < 0:
			marker_i = i
	# Defaults across amounts and markers.
	for amount in (AMOUNTS if amount_i >= 0 else [null]):
		for mi in (markers.size() if marker_i >= 0 else 1):
			var call_args := base.duplicate()
			if amount_i >= 0:
				call_args[amount_i] = amount
			if marker_i >= 0:
				call_args[marker_i] = markers[mi]
			var r := _call_static_twice(cls, method_name, call_args)
			_rec(section, "%s#base a=%s m=%d" % [method_name, amount, mi], r[0], r[1])
	# One argument at a time (amount 7, rotated/scaled marker).
	var mid := base.duplicate()
	if amount_i >= 0:
		mid[amount_i] = 7
	if marker_i >= 0:
		mid[marker_i] = markers[1]
	for i in args.size():
		if i == amount_i or i == marker_i:
			continue
		for c in _candidates(cls, args[i]).slice(0, 4):
			if typeof(c) == typeof(mid[i]) and c == mid[i]:
				continue
			var call_args := mid.duplicate()
			call_args[i] = c
			var r := _call_static_twice(cls, method_name, call_args)
			_rec(section, "%s#%s=%s" % [method_name, args[i]["name"], var_to_str(c).substr(0, 60)], r[0], r[1])
	# Seeded combinations.
	var rng := RandomNumberGenerator.new()
	rng.seed = hash(String(method_name))
	for k in 6:
		var call_args := mid.duplicate()
		for i in args.size():
			if i == amount_i or i == marker_i or rng.randf() > 0.4:
				continue
			var cands := _candidates(cls, args[i])
			call_args[i] = cands[rng.randi_range(0, cands.size() - 1)]
		var r := _call_static_twice(cls, method_name, call_args)
		_rec(section, "%s#combo%d" % [method_name, k], r[0], r[1])


func _snap_patterns(section: String) -> void:
	var methods := ClassDB.class_get_method_list(&"BulletPatterns2D", true)
	methods.sort_custom(func(a, b): return String(a["name"]) < String(b["name"]))
	for info in methods:
		# The limit accessors change process-wide state: probed by hand below.
		if String(info["name"]) in ["get_shapes", "generate", "set_max_bullets_per_pattern", "get_max_bullets_per_pattern"]:
			continue
		if (int(info.get("flags", 0)) & METHOD_FLAG_STATIC) == 0:
			continue
		_snap_static_method(section, &"BulletPatterns2D", info)
		await get_tree().process_frame
	_rec(section, "get_shapes", BulletPatterns2D.get_shapes())
	var limit_before := BulletPatterns2D.get_max_bullets_per_pattern()
	_rec(section, "max_bullets_per_pattern default", limit_before)
	BulletPatterns2D.set_max_bullets_per_pattern(0)
	_rec(section, "max_bullets_per_pattern reject", BulletPatterns2D.get_max_bullets_per_pattern(), cap.take())
	BulletPatterns2D.set_max_bullets_per_pattern(250000)
	_rec(section, "max_bullets_per_pattern raised", BulletPatterns2D.get_max_bullets_per_pattern(), cap.take())
	BulletPatterns2D.set_max_bullets_per_pattern(limit_before)


# ---- 3. BulletPatterns2D.generate --------------------------------------------

func _snap_generate(section: String) -> void:
	var probe := BulletSpawner2D.new()
	var plist := probe.get_property_list()
	for shape in BulletPatterns2D.get_shapes():
		var id: int = shape["id"]
		for amount in AMOUNTS:
			for mi in markers.size():
				var m: Transform2D = markers[mi]
				_rec(section, "%d#a=%d m=%d" % [id, amount, mi],
						_stable(func() -> Variant: return BulletPatterns2D.generate(id, amount, m, {})))
		# Every knob of the shape (and the shared outline knobs) by short name.
		var prefixes: Array = [String(shape["knob_prefix"])] if String(shape["knob_prefix"]) != "" else []
		if shape["outline"]:
			prefixes.append("helper_outline_")
		for p in plist:
			var pname: String = p["name"]
			var hit := ""
			for pre in prefixes:
				if pname.begins_with(pre):
					hit = pre
			if hit == "" or (int(p.get("usage", 0)) & PROPERTY_USAGE_STORAGE) == 0:
				continue
			for v in _knob_values(p, probe.get(pname)):
				var params := {pname.trim_prefix("helper_"): v}
				_rec(section, "%d#%s=%s" % [id, pname.trim_prefix("helper_"), var_to_str(v).substr(0, 60)],
						_stable(func() -> Variant: return BulletPatterns2D.generate(id, 7, markers[1], params)))
	probe.free()
	seed(12345)
	_rec(section, "bad_shape", BulletPatterns2D.generate(99, 7, markers[0], {}))
	_rec(section, "bad_key", BulletPatterns2D.generate(0, 7, markers[0], {"radiuss": 1.0}))


# ---- 3b. Outline layouts: seeded knob combinations per loop shape ------------

## Layers (multi-ring, both layouts, every fill/side, twist, reverse, offset,
## caps, custom scales) and Fill Inside combinations for every outline shape:
## the one-knob sweeps never combine them.
func _snap_layouts(section: String) -> void:
	for shape in BulletPatterns2D.get_shapes():
		if not shape["outline"]:
			continue
		var id: int = shape["id"]
		var rng := RandomNumberGenerator.new()
		rng.seed = 7919 + id
		for k in 48:
			var params := {
				"outline_placement": 1,
				"outline_layer_count": [2, 3, 5][rng.randi_range(0, 2)],
				"outline_layer_layout": rng.randi_range(0, 1),
				"outline_layer_fill": rng.randi_range(0, 3),
				"outline_layer_side": rng.randi_range(0, 2),
				"outline_layer_scale": [0.2, 0.35, 0.6][rng.randi_range(0, 2)],
				"outline_layer_scale_curve": rng.randi_range(0, 1),
				"outline_layer_twist": [0, 1, -3][rng.randi_range(0, 2)],
				"outline_layer_max_dots": [0, 0, 3][rng.randi_range(0, 2)],
				"outline_layer_start_offset": [0, 0, 1][rng.randi_range(0, 2)],
				"outline_reverse": rng.randi_range(0, 1) == 1,
				"outline_slot_offset": [0, 2, -5][rng.randi_range(0, 2)],
				"outline_facing": rng.randi_range(0, 2),
			}
			if k % 6 == 5:
				params["outline_layer_scales"] = PackedFloat32Array([1.0, 1.5, 2.2, 0.6])
			if shape["corners"]:
				params["outline_distribution"] = rng.randi_range(0, 1)
				params["outline_corner_mode"] = rng.randi_range(0, 1)
				params["outline_corner_priority"] = rng.randi_range(0, 2)
				params["outline_corner_facing"] = rng.randi_range(0, 2)
				params["outline_edge_margin"] = [0.0, 6.0][rng.randi_range(0, 1)]
			var amount: int = [7, 12, 24, 31][rng.randi_range(0, 3)]
			var m: Transform2D = markers[k % 2]
			_rec(section, "%d#layers%d" % [id, k],
					_stable(func() -> Variant: return BulletPatterns2D.generate(id, amount, m, params)))
		for k in 8:
			var params := {
				"outline_placement": 2,
				"outline_fill_spacing": [12.0, 24.0, 40.0][rng.randi_range(0, 2)],
				"outline_fill_stagger": rng.randi_range(0, 1) == 1,
				"outline_fill_margin": [0.0, 4.0][rng.randi_range(0, 1)],
				"outline_facing": rng.randi_range(0, 2),
			}
			var amount: int = [9, 20][k % 2]
			var m: Transform2D = markers[k % 2]
			_rec(section, "%d#fill%d" % [id, k],
					_stable(func() -> Variant: return BulletPatterns2D.generate(id, amount, m, params)))


# ---- 4. Spawner: every source x every visible knob ---------------------------

func _knob_values(p: Dictionary, current: Variant) -> Array:
	var t: int = p["type"]
	if int(p.get("hint", 0)) == PROPERTY_HINT_ENUM and t == TYPE_INT:
		var vals := []
		var idx := 0
		for part in String(p.get("hint_string", "")).split(","):
			var colon := part.rfind(":")
			vals.append(int(part.substr(colon + 1)) if colon >= 0 else idx)
			idx += 1
		return vals
	match t:
		TYPE_INT:
			return [current + 1, current + 3, 0]
		TYPE_FLOAT:
			return [current * 1.5 + 7.0, current * 0.5 - 3.0]
		TYPE_BOOL:
			return [not current]
		TYPE_VECTOR2:
			return [current * 1.3 + Vector2(5, -3), Vector2(0, 1)]
		TYPE_PACKED_INT32_ARRAY:
			return [PackedInt32Array([0, 2])]
		TYPE_PACKED_FLOAT32_ARRAY:
			return [PackedFloat32Array([1.0, 1.5])]
	return []


func _spawner_state_once(sp: BulletSpawner2D) -> Array:
	seed(12345)
	var shots: Variant = sp.collect_spawn_transforms()
	return [shots, sp.debug_get_preview_dot_points(), sp.debug_get_preview_track_points(),
			sp.debug_get_preview_track_closed(), sp.debug_get_layer_rings()]


## Spawn transforms + preview geometry; sources with unseeded randomness
## (scatter, seed-0 jitter) re-roll per call, so they record sizes only.
func _spawner_state(sp: BulletSpawner2D) -> Array:
	var a := _spawner_state_once(sp)
	var errs := cap.take()
	var b := _spawner_state_once(sp)
	cap.take()
	for e in errs:
		push_warning_text.append(e)
	if _hash(a) != _hash(b):
		return ["nondet", a[0].size(), a[1].size(), a[2].size(), a[3], a[4].size()]
	return a


func _make_snapshot_spawner() -> BulletSpawner2D:
	var holder := Node2D.new()
	holder.position = Vector2(400, 300)
	holder.rotation = 0.35
	add_child(holder)
	var target := Node2D.new()
	target.position = Vector2(700, 420)
	holder.add_child(target)
	var path := Path2D.new()
	path.curve = Curve2D.new()
	for pt in [Vector2(0, 0), Vector2(120, -40), Vector2(260, 30), Vector2(340, 160)]:
		path.curve.add_point(pt)
	path.position = Vector2(-80, 60)
	holder.add_child(path)
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.set_homing_enabled(false)
	sp.set_spawn_data(H.make_volley_data(4))
	sp.show_pattern_preview = true
	sp.show_preview_during_runtime = true
	sp.position = Vector2(25, -10)
	sp.rotation = 0.2
	for pos in [Vector2(40, 0), Vector2(-20, 35), Vector2(5, -60)]:
		var child := Node2D.new()
		child.position = pos
		sp.add_child(child)
	holder.add_child(sp)
	sp.helper_aimed_target = sp.get_path_to(target)
	sp.helper_path2d_path = sp.get_path_to(path)
	sp.helper_custom_transforms = [Transform2D(0.0, Vector2(10, 0)), Transform2D(1.0, Vector2(-30, 20)),
			Transform2D(2.5, Vector2(0, 45))]
	return sp


func _snap_spawner(section: String) -> void:
	var sp := _make_snapshot_spawner()
	await get_tree().process_frame
	await get_tree().process_frame
	cap.take()
	var sources: int = BulletPatterns2D.get_shapes().size()
	for src in sources:
		sp.pattern_source = src as PatternSpawner2D.PatternSource
		for amount in [1, 7, 24]:
			sp.helper_bullets_amount = amount
			_rec(section, "src%d#a=%d" % [src, amount], _spawner_state(sp))
		sp.helper_bullets_amount = 7
		for p in sp.get_property_list():
			var pname: String = p["name"]
			if (int(p.get("usage", 0)) & PROPERTY_USAGE_EDITOR) == 0:
				continue
			if not (pname.begins_with("helper_") or pname in ["pattern_scale", "transforms_scale",
					"spawn_position_offset", "spawn_position_offset_space"]):
				continue
			if pname == "helper_bullets_amount":
				continue
			var old: Variant = sp.get(pname)
			for v in _knob_values(p, old):
				sp.set(pname, v)
				_rec(section, "src%d#%s=%s" % [src, pname, var_to_str(v).substr(0, 60)],
						[sp.get(pname), _spawner_state(sp)])
				sp.set(pname, old)
				cap.take()
		await get_tree().process_frame
	# Presets on top of a fresh source each.
	var presets := ClassDB.class_get_enum_constants(&"BulletPatterns2D", &"PatternPreset", true)
	for c in presets:
		var id := ClassDB.class_get_integer_constant(&"BulletPatterns2D", c)
		if id < 0:
			continue
		sp.pattern_source = BulletSpawner2D.PATTERN_FROM_SELF
		sp.apply_pattern_preset(id)
		var knobs := {}
		for p in sp.get_property_list():
			if String(p["name"]).begins_with("helper_") or String(p["name"]).begins_with("spin_"):
				knobs[p["name"]] = sp.get(p["name"])
		_rec(section, "preset#%s" % c, [knobs, _spawner_state(sp)])
	sp.get_parent().queue_free()
	await get_tree().process_frame


# ---- 5. Setter outcomes -------------------------------------------------------

func _probes(t: int) -> Array:
	match t:
		TYPE_FLOAT:
			return [NAN, INF, -INF, -1.0, 0.0, 0.5, 3.0, 1e9]
		TYPE_INT:
			return [-1, 0, 1, 3, 999999]
		TYPE_BOOL:
			return [true, false]
		TYPE_VECTOR2:
			return [Vector2(NAN, 0), Vector2(INF, 1), Vector2(0, 0), Vector2(3, -4)]
	return []


func _probe_setters(section: String, label: String, obj: Object) -> void:
	for p in obj.get_property_list():
		var usage := int(p.get("usage", 0))
		if (usage & PROPERTY_USAGE_EDITOR) == 0 or (usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY)) != 0:
			continue
		var pname: String = p["name"]
		if pname in ["shooting_enabled", "process_mode", "visible", "physics_interpolation_mode", "weapon_preset"]: # (a weapon sets all the others)
			continue
		var old: Variant = obj.get(pname)
		for v in _probes(int(p["type"])):
			obj.set(pname, v)
			_rec(section, "%s.%s=%s" % [label, pname, var_to_str(v)], var_to_str(obj.get(pname)))
			obj.set(pname, old)
			cap.take()


func _snap_setters(section: String) -> void:
	for cls in [&"BulletVolleyData2D", &"BulletSpeedData2D", &"BulletRotationData2D", &"BulletCurvesData2D",
			&"BulletWobbleData2D", &"EffectLayerData2D", &"GrazeZone2D", &"BulletPickupData2D", &"BulletFlock2D", &"BulletSplitStage2D", &"BulletSplitData2D", &"BulletEmitterData2D", &"LaserData2D", &"BulletClash2D", &"BulletModifiers2D", &"LaserModifiers2D", &"LaserLightning2D",
			&"BulletLook2D", &"LookBody2D", &"LookTail2D", &"LookParticles2D", &"LookSatellites2D", &"LookBurst2D"]:
		_probe_setters(section, cls, ClassDB.instantiate(cls))
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	_probe_setters(section, "BulletSpawner2D", sp)
	sp.free()
	var formation := BulletFormation2D.new()
	_probe_setters(section, "BulletFormation2D", formation)
	formation.free()
	var zone := BulletZone2D.new()
	_probe_setters(section, "BulletZone2D", zone)
	zone.free()
	var turret := BulletTurret2D.new()
	_probe_setters(section, "BulletTurret2D", turret)
	turret.free()
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	cap.take()
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(4))
	_probe_setters(section, "BulletVolley2D", v)
	factory.reset()
	factory.queue_free()
	await get_tree().process_frame


# ---- 6. Deterministic volley flight traces -------------------------------------

func _volley_state(v: BulletVolley2D) -> Array:
	var rows := []
	for i in v.get_amount_bullets():
		rows.append([v.get_bullet_transform(i), v.get_bullet_velocity(i), v.get_bullet_direction(i),
				v.is_bullet_status_enabled(i)])
	return rows


func _snap_combat(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	var h := BulletHurtbox2D.new()
	h.position = Vector2(100, 0)
	h.collision_layer = 12
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	h.max_health = 30.0
	add_child(h)
	var events := []
	factory.area_entered.connect(func(_target, _v, i): events.append(["hit", i]))
	factory.explosion_hit.connect(func(_target, _e, at, damage): events.append(["blast", at, damage]))
	h.damaged.connect(func(amount, _source): events.append(["damage", amount]))
	h.died.connect(func(_source): events.append(["death"]))
	h.status_started.connect(func(s): events.append(["start", s.status_name]))
	h.status_ended.connect(func(s): events.append(["end", s.status_name]))
	var burn := BulletStatus2D.new()
	burn.status_name = &"burn"
	burn.duration_sec = 0.25
	var shot := H.make_volley_data(1, 600.0)
	shot.damage = 10.0
	shot.hit_statuses = [burn]
	var blast := BulletExplosion2D.new()
	blast.radius = 80.0
	blast.damage = 25.0
	blast.damage_falloff = 0.0
	await get_tree().physics_frame
	factory.spawn_volley(shot)
	for frame in 90:
		if frame == 60:
			factory.explode(blast, h.position)
		await get_tree().physics_frame
		_rec(section, "frame%d" % frame, [events, h.health, h.is_dead(), h.has_status(&"burn")])
		events.clear()
	h.free()
	factory.free()


# Reuse every steering fixture with two bullets at each pace. Capture
# the expiry tick and the flight after it, including ordered signals.
func _status_trace(section: String, factory: BulletFactory2D, label: String, v: BulletVolley2D) -> void:
	var events := []
	var started := func(_v, i, s): events.append(["start", i, s.status_name])
	var ended := func(_v, i, s): events.append(["end", i, s.status_name])
	factory.bullet_status_started.connect(started)
	factory.bullet_status_ended.connect(ended)
	for i in v.get_amount_bullets():
		var s := BulletStatus2D.new()
		s.status_name = [&"freeze", &"slow", &"haste"][i % 3]
		s.speed_scale = [0.0, 0.5, 2.0][i % 3]
		s.duration_sec = 1.0
		v.bullet_add_status(i, s)
	for frame in 90:
		factory.debug_advance_time(TRACE_STEP)
		var rows := []
		for i in v.get_amount_bullets():
			rows.append([v.bullet_get_status_speed_scale(i), v.get_bullet_transform(i).origin])
		_rec(section, "%s#%d" % [label, frame], [events, rows])
		events.clear()
	factory.bullet_status_started.disconnect(started)
	factory.bullet_status_ended.disconnect(ended)


func _trace(section: String, factory: BulletFactory2D, label: String, data: BulletVolleyData2D,
		setup: Callable = Callable(), steps: int = 90) -> void:
	seed(4242)
	var v: BulletVolley2D = factory.spawn_volley(data)
	if v == null:
		_rec(section, label + "#spawn", null)
		return
	if setup.is_valid():
		setup.call(v)
	if section == "bullet_status":
		_status_trace(section, factory, label, v)
		v.clear_all_bullets()
		cap.take()
		return
	_rec(section, label + "#t0", _volley_state(v))
	for step in steps:
		factory.debug_advance_time(TRACE_STEP)
		if step % 15 == 14:
			_rec(section, "%s#t%d" % [label, step + 1], _volley_state(v))
	v.clear_all_bullets()
	cap.take()


## A flight with graze zones armed: every graze event (kind, target name,
## bullet, zone index, ring) and each bullet's grazed rings per zone.
func _graze_trace(section: String, factory: BulletFactory2D, label: String, data: BulletVolleyData2D,
		zones: Array, group: StringName, setup: Callable = Callable(), steps: int = 120) -> void:
	seed(4242)
	var graze_log: Array = []
	var on_enter := func(t: Node2D, _v: BulletVolley2D, i: int, z: GrazeZone2D, r: int) -> void:
		graze_log.append(["enter", str(t.name), i, zones.find(z), r])
	var on_exit := func(t: Node2D, _v: BulletVolley2D, i: int, z: GrazeZone2D, r: int) -> void:
		graze_log.append(["exit", str(t.name), i, zones.find(z), r])
	factory.bullet_grazed.connect(on_enter)
	factory.bullet_graze_exited.connect(on_exit)
	var v: BulletVolley2D = factory.spawn_volley(data)
	if setup.is_valid():
		setup.call(v)
	v.graze_set_zones(zones, group)
	for step in steps:
		factory.debug_advance_time(TRACE_STEP)
	_rec(section, label + "#events", graze_log)
	var rings := []
	for i in v.get_amount_bullets():
		var row := []
		for z in zones.size():
			row.append(v.get_bullet_grazed_rings(i, z))
		rings.append(row)
	_rec(section, label + "#rings", rings)
	factory.bullet_grazed.disconnect(on_enter)
	factory.bullet_graze_exited.disconnect(on_exit)
	v.clear_all_bullets()
	cap.take()


func _graze_zone(radii: Array, regraze: int, bullet_size: bool) -> GrazeZone2D:
	var z := GrazeZone2D.new()
	z.ring_count = radii.size()
	for i in radii.size():
		z.set_ring_radius(i, radii[i])
	z.regraze = regraze as GrazeZone2D.Regraze
	z.count_bullet_size = bullet_size
	return z


func _curve(points: Array) -> Curve:
	var c := Curve.new()
	c.min_value = -2000.0
	c.max_value = 2000.0
	for pt in points:
		c.add_point(pt)
	return c


func _snap_traces(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	var target_a := Node2D.new()
	target_a.position = Vector2(400, 200)
	add_child(target_a)
	var target_b := Node2D.new()
	target_b.position = Vector2(-150, 260)
	add_child(target_b)
	var path := Path2D.new()
	path.curve = Curve2D.new()
	for pt in [Vector2(0, 0), Vector2(40, 30), Vector2(80, -30), Vector2(120, 0)]:
		path.curve.add_point(pt)
	add_child(path)
	await get_tree().process_frame
	await get_tree().process_frame
	cap.take()

	_trace(section, factory, "plain", H.make_volley_data(6, 220.0))
	var accel := H.make_volley_data(6, 50.0)
	var speeds: Array = []
	for i in 6:
		speeds.append(H.make_speed(50.0 + 10 * i, 300.0, 400.0))
	accel.all_bullet_speed_data = speeds
	_trace(section, factory, "accel", accel)
	var rot := H.make_volley_data(6, 150.0)
	rot.shared_bullet_rotation_data = H.make_rotation(3.0, 8.0, 2.0)
	_trace(section, factory, "rotation", rot)
	var adjust := H.make_volley_data(6, 150.0)
	adjust.shared_bullet_rotation_data = H.make_rotation(2.0, 8.0, 1.0)
	adjust.adjust_direction_based_on_rotation = true
	_trace(section, factory, "rotation_adjust", adjust)

	var curves := BulletCurvesData2D.new()
	curves.movement_speed_curve = _curve([Vector2(0, 100), Vector2(1, 400)])
	curves.rotation_speed_curve = _curve([Vector2(0, 0), Vector2(1, 5)])
	curves.x_direction_curve = _curve([Vector2(0, 0.0), Vector2(1, 1.0)])
	curves.y_direction_curve = _curve([Vector2(0, 0.5), Vector2(1, -0.5)])
	curves.rotate_towards_adjusted_direction = true
	curves.direction_curve_rotation_speed = 6.0
	var shared_curves := H.make_volley_data(6, 150.0)
	shared_curves.shared_bullet_curves_data = curves
	_trace(section, factory, "curves_shared", shared_curves)
	var per_curves := H.make_volley_data(6, 150.0)
	per_curves.all_bullet_curves_data = [curves, null, curves]
	_trace(section, factory, "curves_per_bullet", per_curves)

	for mode in [0, 1]:
		var wob := BulletWobbleData2D.new()
		wob.enabled = true
		wob.mode = mode
		wob.amplitude = 30.0
		wob.frequency_hz = 2.0
		wob.phase_step_per_bullet = 0.5
		wob.face_movement_direction = true
		wob.damping_per_sec = 0.3
		var wd := H.make_volley_data(6, 180.0)
		wd.shared_bullet_wobble_data = wob
		_trace(section, factory, "wobble_mode%d" % mode, wd)

	var grav := H.make_volley_data(6, 200.0)
	grav.gravity = Vector2(0, 300)
	_trace(section, factory, "gravity_shared", grav)
	var grav_per := H.make_volley_data(6, 200.0)
	grav_per.all_bullet_gravity = [Vector2(0, 400), Vector2(100, 0), Vector2(0, 0)]
	_trace(section, factory, "gravity_per_bullet", grav_per)
	var drag := H.make_volley_data(6, 300.0)
	drag.gravity = Vector2(0, 200)
	drag.linear_drag = 0.8
	_trace(section, factory, "gravity_drag", drag)

	var homing := H.make_volley_data(6, 180.0)
	homing.homing_smoothing = 4.0
	homing.homing_take_control_of_texture_rotation = true
	homing.bullet_homing_auto_pop_after_target_reached = true
	homing.shared_homing_deque_auto_pop_after_target_reached = true
	homing.homing_distance_before_reached = 30.0
	_trace(section, factory, "homing_per_bullet", homing.duplicate(), func(v: BulletVolley2D) -> void:
		v.all_bullets_push_back_homing_target(target_a)
		v.bullet_homing_push_back_global_position_target(0, Vector2(50, -200)))
	_trace(section, factory, "homing_shared", homing.duplicate(), func(v: BulletVolley2D) -> void:
		v.shared_homing_deque_push_back_homing_targets_array([target_b, Vector2(300, -100)]))
	_trace(section, factory, "homing_mixed", homing.duplicate(), func(v: BulletVolley2D) -> void:
		v.shared_homing_deque_push_back_homing_targets_array([target_b])
		v.bullet_homing_push_back_node2d_target(0, target_a)
		v.bullet_homing_push_back_global_position_target(1, Vector2(20, 40)), 150)

	var orbit := H.make_volley_data(6, 160.0)
	orbit.homing_smoothing = 6.0
	orbit.homing_take_control_of_texture_rotation = true
	for dir in [0, 1, 2]:
		_trace(section, factory, "orbit_dir%d" % dir, orbit.duplicate(), func(v: BulletVolley2D) -> void:
			v.all_bullets_push_back_homing_target(target_a)
			for i in v.get_amount_bullets():
				v.bullet_enable_orbiting(i, 60.0 + 5 * i, dir, i % 4, i % 3, 10.0, i % 3, i % 2 == 0), 150)

	var pattern := H.make_volley_data(6, 150.0)
	_trace(section, factory, "pattern_curve", pattern, func(v: BulletVolley2D) -> void:
		v.all_bullets_set_movement_pattern_from_curve(path.curve, true, true))
	_trace(section, factory, "inherited", H.make_volley_data(6, 150.0), func(v: BulletVolley2D) -> void:
		v.set_inherited_velocity_offset(Vector2(60, -20)))
	if section == "bullet_status":
		_trace(section, factory, "flock", H.make_volley_data(6, 180.0), func(v: BulletVolley2D) -> void:
			v.flock_join(BulletFlock2D.new()))
		target_a.free()
		target_b.free()
		path.free()
		factory.free()
		return
	# Pool reuse: a fully featured life, expired, then a plain respawn.
	_trace(section, factory, "reuse_life1", homing.duplicate(), func(v: BulletVolley2D) -> void:
		v.all_bullets_push_back_homing_target(target_a), 30)
	_trace(section, factory, "reuse_life2", H.make_volley_data(6, 220.0))

	# Graze: a homing volley weaving through the rings of both targets: a
	# tight Once zone and a wide After Exit zone over the same targets, and
	# a fast line.
	target_a.name = "SnapGrazeA"
	target_b.name = "SnapGrazeB"
	target_a.add_to_group(&"snap_graze")
	target_b.add_to_group(&"snap_graze")
	_graze_trace(section, factory, "graze_homing", homing.duplicate(),
			[_graze_zone([80.0, 30.0, 10.0], GrazeZone2D.REGRAZE_ONCE, true),
			_graze_zone([420.0], GrazeZone2D.REGRAZE_AFTER_EXIT, false)], &"snap_graze",
			func(v: BulletVolley2D) -> void: v.all_bullets_push_back_homing_target(target_a))
	_graze_trace(section, factory, "graze_line", H.make_volley_data(6, 2400.0),
			[_graze_zone([205.0, 201.0], GrazeZone2D.REGRAZE_ONCE, false)], &"snap_graze")
	# Many targets (the slab path past 8): a fast line through a field of 20.
	var field: Array = []
	for i in 20:
		var t := Node2D.new()
		t.name = "SnapField%d" % i
		t.position = Vector2(60 * i - 600, 10 * ((i * 7) % 5) - 20)
		t.add_to_group(&"snap_graze_field")
		add_child(t)
		field.append(t)
	_graze_trace(section, factory, "graze_field", H.make_volley_data(6, 2400.0),
			[_graze_zone([24.0, 12.0], GrazeZone2D.REGRAZE_AFTER_EXIT, true)], &"snap_graze_field")
	for t in field:
		(t as Node).free()
	factory.reset()
	factory.queue_free()
	await get_tree().process_frame


# ---- 7. Every bound volley method x three argument sets ---------------------

## Everything a volley exposes per bullet (no instance ids: those vary).
func _volley_full_state(v: BulletVolley2D) -> Array:
	var rows := []
	for i in v.get_amount_bullets():
		rows.append([v.get_bullet_transform(i), v.debug_get_bullet_info(i), v.debug_get_orbiting_info(i),
				v.debug_get_bounce_info(i), v.debug_get_wobble_info(i), v.debug_get_curves_info(i)])
	rows.append(v.debug_get_clocks())
	return rows


## Objects become their class name (instance ids differ per run).
func _plain(x: Variant) -> Variant:
	if x is Object:
		return (x as Object).get_class() if is_instance_valid(x) else "<freed>"
	if x is Array:
		var a := []
		for e in x:
			a.append(_plain(e))
		return a
	if x is Dictionary:
		var d := {}
		for k in x:
			d[k] = _plain(x[k])
		return d
	return x


var _api_calls: Array = []
var _api_target: Node2D
var _api_path: Path2D
var _api_scene: PackedScene


func _api_object(cls: String, variant: int) -> Variant:
	if variant == 2:
		return null
	match cls:
		"BulletSpeedData2D":
			return H.make_speed(250.0 if variant == 0 else 40.0, 900.0, 50.0)
		"BulletRotationData2D":
			return H.make_rotation(2.0 if variant == 0 else -1.0, 8.0, 1.0)
		"BulletCurvesData2D":
			var c := BulletCurvesData2D.new()
			c.movement_speed_curve = _curve([Vector2(0, 100), Vector2(1, 300)])
			if variant == 0:
				c.x_direction_curve = _curve([Vector2(0, 0.0), Vector2(1, 1.0)])
			return c
		"BulletWobbleData2D":
			var w := BulletWobbleData2D.new()
			w.enabled = true
			w.mode = variant as BulletWobbleData2D.WobbleMode
			w.amplitude = 25.0
			w.frequency_hz = 2.0
			return w
		"Curve2D":
			return _api_path.curve
		"PackedScene":
			return _api_scene
		"Shape2D", "CircleShape2D":
			return H.make_circle_shape(5.0 + variant)
		"SpriteFrames":
			return H.make_sprite_frames()
		"Node2D", "Node", "Object", "CanvasItem":
			return _api_target
		"Resource":
			return H.make_speed(1.0, 2.0, 3.0)
	return null


func _api_arg(a: Dictionary, variant: int) -> Variant:
	var t := int(a.get("type", TYPE_NIL))
	var cn := String(a.get("class_name", ""))
	var n := String(a.get("name", ""))
	match t:
		TYPE_INT:
			if n == "bullet_index":
				return [1, 3, 99][variant]
			if n.ends_with("_start") or n == "start_index":
				return [0, 1, 3][variant]
			if n.ends_with("_end_inclusive") or n == "end_index_inclusive":
				return [-1, 2, 1][variant]
			if cn.contains("."):
				var parts := cn.split(".")
				var vals := []
				for c in ClassDB.class_get_enum_constants(parts[0], parts[1], true):
					vals.append(ClassDB.class_get_integer_constant(parts[0], c))
				return [vals[mini(1, vals.size() - 1)], vals[0], 99][variant]
			return [1, 3, -5][variant]
		TYPE_FLOAT:
			return [37.5, 0.25, NAN][variant]
		TYPE_BOOL:
			return [true, false, true][variant]
		TYPE_VECTOR2:
			return [Vector2(120, -40), Vector2(0, 1), Vector2(NAN, 0)][variant]
		TYPE_TRANSFORM2D:
			return [Transform2D(0.3, Vector2(50, 20)), Transform2D(), Transform2D(0.0, Vector2(INF, 0))][variant]
		TYPE_COLOR:
			return [Color(0.5, 0.2, 0.9), Color(1, 1, 1, 0.5), Color(NAN, 0, 0)][variant]
		TYPE_STRING, TYPE_STRING_NAME:
			return ["default", "", "missing"][variant]
		TYPE_NODE_PATH:
			return [get_path_to(_api_path), NodePath(), NodePath("nope")][variant]
		TYPE_DICTIONARY:
			return [{}, {"k": 1}, {}][variant]
		TYPE_CALLABLE:
			return [func(...args) -> void: _api_calls.append(["cb", args.size()]), Callable(), Callable()][variant]
		TYPE_PACKED_INT32_ARRAY:
			return [PackedInt32Array([0, 2]), PackedInt32Array(), PackedInt32Array([99, -1])][variant]
		TYPE_PACKED_FLOAT32_ARRAY:
			return [PackedFloat32Array([1.0, 1.5]), PackedFloat32Array(), PackedFloat32Array([NAN])][variant]
		TYPE_PACKED_VECTOR2_ARRAY:
			return [PackedVector2Array([Vector2(0, 0), Vector2(50, 10)]), PackedVector2Array(), PackedVector2Array([Vector2(NAN, 0)])][variant]
		TYPE_OBJECT:
			return _api_object(cn, variant)
		TYPE_NIL: # Variant arguments (node2d_or_global_position, custom data...)
			if n.contains("position") or n.contains("node2d") or n.contains("target"):
				return [_api_target, Vector2(200, 100), "bad"][variant]
			return [H.make_speed(1.0, 2.0, 3.0), 1.5, null][variant]
		TYPE_ARRAY:
			var hs := String(a.get("hint_string", ""))
			if hs != "" and ClassDB.class_exists(hs):
				return [[_api_object(hs, 0), _api_object(hs, 1)], [], [null]][variant]
			if n.contains("homing") or n.contains("node2d"):
				return [[_api_target, Vector2(200, 100)], [], [null, 5]][variant]
			if hs == "Transform2D" or n.contains("transform"):
				return [[Transform2D(0.0, Vector2(10, 0))], [], [null]][variant]
			if hs == "Vector2":
				return [[Vector2(0, 300), Vector2(40, 0)], [], [Vector2(NAN, 0)]][variant]
			return [[1.0, true], [], [null]][variant]
	return null


func _api_rich(v: BulletVolley2D) -> void:
	v.all_bullets_set_gravity(Vector2(0, 120))
	v.bullet_homing_push_back_node2d_target(0, _api_target)
	v.shared_homing_deque_push_back_global_position_target(Vector2(-200, 50))
	v.bullet_enable_orbiting(1, 40.0, BulletVolley2D.OrbitRight, BulletVolley2D.FaceTarget)
	v.all_bullets_set_wobble_data(_api_object("BulletWobbleData2D", 0))


func _snap_volley_api(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	_api_target = Node2D.new()
	_api_target.position = Vector2(300, 140)
	add_child(_api_target)
	_api_path = Path2D.new()
	_api_path.curve = Curve2D.new()
	for pt in [Vector2(0, 0), Vector2(40, 30), Vector2(80, -30), Vector2(120, 0)]:
		_api_path.curve.add_point(pt)
	add_child(_api_path)
	var probe: Node = load("res://tests/scenes/attachment_probe.gd").new()
	_api_scene = PackedScene.new()
	_api_scene.pack(probe)
	probe.free()
	await get_tree().process_frame
	await get_tree().process_frame
	cap.take()
	var methods := ClassDB.class_get_method_list(&"BulletVolley2D", true)
	methods.sort_custom(func(a, b): return String(a["name"]) < String(b["name"]))
	for m in methods:
		var method_name := String(m["name"])
		if method_name.begins_with("_"):
			continue
		for base in ["plain", "rich"]:
			for variant in 3:
				seed(4242)
				_api_calls.clear()
				var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(4, 150.0, 30.0))
				if base == "rich":
					_api_rich(v)
				factory.debug_advance_time(TRACE_STEP)
				cap.take()
				var args := []
				for a in m.get("args", []):
					args.append(_api_arg(a, variant))
				var ret: Variant = v.callv(method_name, args)
				var errs := cap.take()
				var after := []
				if is_instance_valid(v):
					after.append(_volley_full_state(v))
					factory.debug_advance_time(TRACE_STEP)
					if is_instance_valid(v):
						after.append(_volley_full_state(v))
				_rec(section, "%s#%s%d" % [method_name, base, variant], [_plain(ret), after, _api_calls.duplicate()], errs)
				if is_instance_valid(v) and not v.is_queued_for_deletion():
					v.clear_all_bullets()
				cap.take()
		await get_tree().process_frame
	factory.reset()
	factory.queue_free()
	await get_tree().process_frame


# ---- sound -------------------------------------------------------------------

## Deterministic sound flights: the plugin's cosmetic RNG is seeded, time is
## advanced by hand, and every play is recorded (entry index, position) with
## the busy voices' mix (volume, pitch, bus, fade, duck). Entries and streams
## are named by their index so instance ids never leak into the snapshot.
func _sound_state(factory: BulletFactory2D, sounds: Array) -> Array:
	var ids := {}
	for i in sounds.size():
		ids[(sounds[i] as Object).get_instance_id()] = i
	var plays := []
	for e in factory.debug_get_sound_log():
		plays.append([ids.get(int(e["sound"]), -1), e["position"]])
	var voices := []
	for v in factory.debug_get_sound_voices():
		if not v.get("busy", false):
			continue
		voices.append([ids.get(int(v["sound"]), -1), v["fading"], v["priority"], v["position"],
			snappedf(v["volume_db"], 0.0001), snappedf(v["pitch_scale"], 0.0001), v["bus"]])
	var stats: Dictionary = factory.debug_get_sound_stats()
	return [plays, voices, [stats["voices_total"], stats["voices_busy"], stats["channels"],
		stats["pending"], stats["plays_total"], stats["dropped_total"]]]


func _sound_entry(trigger: int, setup: Callable = Callable()) -> BulletSoundData2D:
	var s := H.make_sound(trigger)
	s.min_interval_sec = 0.0
	if setup.is_valid():
		setup.call(s)
	return s


func _sound_run(section: String, label: String, sounds: Array, steps: int, arm: Callable,
		manual: Array = []) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	factory.debug_seed_cosmetic_rng(1234)
	factory.debug_set_sound_log_enabled(true)
	seed(77)
	var v: BulletVolley2D = null
	if arm.is_valid():
		v = factory.spawn_volley(H.make_volley_data(5, 120.0))
		arm.call(v)
	for m in manual:
		_rec(section, label + "#play", factory.play_sound(m[0], m[1]))
	for step in steps:
		factory.debug_advance_time(TRACE_STEP)
		if step % 10 == 9 or step == steps - 1:
			_rec(section, "%s#t%d" % [label, step + 1], _sound_state(factory, sounds))
	if v != null and is_instance_valid(v):
		v.clear_all_bullets()
	factory.debug_advance_time(TRACE_STEP)
	_rec(section, label + "#drained", _sound_state(factory, sounds))
	factory.debug_stop_sound_voices()
	factory.free()
	await get_tree().process_frame
	cap.take()


func _snap_sound(section: String) -> void:
	# Random mix rolls: volume, pitch, pan and stream picks all draw from the
	# cosmetic RNG, so a seeded run is a fixed sequence.
	var mix := _sound_entry(BulletSoundData2D.SOUND_ON_SHOT, func(s):
		s.random_pitch = 1.5
		s.random_volume_offset_db = 4.0
		s.random_pan = 0.3
		s.streams = [H.make_sound_stream(0.2, false), H.make_sound_stream(0.3, false)])
	await _sound_run(section, "mix_rolls", [mix], 12, Callable(),
		[[mix, Vector2(10, 0)], [mix, Vector2(-40, 25)], [mix, Vector2(200, 90)]])

	# A followed hum on a flying volley (one voice per bullet).
	var hum := _sound_entry(BulletSoundData2D.SOUND_ON_FLIGHT, func(s):
		s.follow_bullet = true
		s.max_voices = 8)
	await _sound_run(section, "flight_hum", [hum], 40, func(v): v.sound_set_effects([hum]))

	# Flight bounded by max_voices and a per-entry interval.
	var capped := _sound_entry(BulletSoundData2D.SOUND_ON_FLIGHT, func(s):
		s.max_voices = 2
		s.min_interval_sec = 0.1)
	await _sound_run(section, "flight_capped", [capped], 40, func(v): v.sound_set_effects([capped]))

	# Ducking across three priority levels (the dip applies one sweep later).
	var low := _sound_entry(BulletSoundData2D.SOUND_ON_SHOT, func(s):
		s.priority = 0)
	var mid := _sound_entry(BulletSoundData2D.SOUND_ON_SHOT, func(s):
		s.priority = 1
		s.duck_amount_db = 6.0)
	var high := _sound_entry(BulletSoundData2D.SOUND_ON_SHOT, func(s):
		s.priority = 2
		s.duck_amount_db = 12.0)
	await _sound_run(section, "ducking", [low, mid, high], 20, Callable(),
		[[low, Vector2(0, 0)], [mid, Vector2(5, 0)], [high, Vector2(10, 0)]])

	# Hit and clear triggers on the same volley.
	var on_clear := _sound_entry(BulletSoundData2D.SOUND_ON_CLEAR)
	var on_expire := _sound_entry(BulletSoundData2D.SOUND_ON_LIFETIME_OVER)
	await _sound_run(section, "clear_expire", [on_clear, on_expire], 6, func(v):
		v.sound_set_effects([on_clear, on_expire])
		v.clear_bullet(1)
		v.clear_bullet(3))


	# A two-beam laser: a followed On Active hum per beam (tip and muzzle) and
	# its On Charge / On Fire / On Finish events.
	var laser_hum := _laser_sound_entry(LaserSoundData2D.LASER_SOUND_ON_ACTIVE, func(s):
		s.follow_beam = true
		s.max_voices = 8)
	var laser_muzzle := _laser_sound_entry(LaserSoundData2D.LASER_SOUND_ON_ACTIVE, func(s):
		s.follow_beam = true
		s.follow_point = LaserSoundData2D.FOLLOW_MUZZLE)
	var laser_events: Array = []
	for trigger in [LaserSoundData2D.LASER_SOUND_ON_CHARGE, LaserSoundData2D.LASER_SOUND_ON_FIRE, LaserSoundData2D.LASER_SOUND_ON_FINISH]:
		laser_events.append(_laser_sound_entry(trigger))
	await _laser_sound_run(section, "laser_hum", [laser_hum, laser_muzzle] + laser_events, 30)


func _laser_sound_entry(trigger: int, setup: Callable = Callable()) -> LaserSoundData2D:
	var s := H.make_laser_sound(trigger)
	if setup.is_valid():
		setup.call(s)
	return s


func _laser_sound_run(section: String, label: String, sounds: Array, steps: int) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	factory.debug_seed_cosmetic_rng(1234)
	factory.debug_set_sound_log_enabled(true)
	var d := H.make_laser(0.1, 0.05, 0.2, 0.1, 150.0)
	d.sweep_speed_degrees = 90.0
	var poses: Array[Transform2D] = [Transform2D(0.0, Vector2(20, 0)), Transform2D(PI, Vector2(-20, 0))]
	var l := factory.spawn_laser(d, poses)
	_rec(section, label + "#armed", l.sound_set_effects(sounds))
	for step in steps:
		factory.debug_advance_time(TRACE_STEP)
		if step % 10 == 9 or step == steps - 1:
			_rec(section, "%s#t%d" % [label, step + 1], _sound_state(factory, sounds))
	factory.debug_stop_sound_voices()
	factory.free()
	await get_tree().process_frame
	cap.take()


# ---- 10. Flocking ---------------------------------------------------------------

## Per bullet: pose, heading, the last pass's steering vector and neighbor count.
func _flock_state(v: BulletVolley2D) -> Array:
	var rows := []
	for i in v.get_amount_bullets():
		rows.append([v.get_bullet_transform(i), v.get_bullet_direction(i),
				v.debug_get_bullet_flock_steering(i), v.debug_get_bullet_flock_neighbors(i)])
	return rows


## A seeded cloud: count bullets within `spread` px, random headings.
func _flock_cloud(count: int, seed_value: int, spread: float = 80.0, at: Vector2 = Vector2.ZERO) -> Array:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var transforms := []
	for k in count:
		transforms.append(Transform2D(rng.randf_range(-PI, PI), at + Vector2(rng.randf_range(0, spread), rng.randf_range(0, spread))))
	return transforms


## Flies `volleys` (already joined) for `steps` ticks, recording every 15.
func _flock_run(section: String, factory: BulletFactory2D, label: String, volleys: Array, steps: int = 90) -> void:
	for step in steps:
		factory.debug_advance_time(TRACE_STEP)
		if step % 15 == 14:
			var rows := []
			for v in volleys:
				rows.append(_flock_state(v))
			_rec(section, "%s#t%d" % [label, step + 1], rows)
	_rec(section, label + "#stats", factory.debug_get_flock_stats().keys())
	factory.free_active_bullets()
	cap.take()


## Formations: every layout, facing and launch aim over a deterministic life
## (join, orbit, launch two, come back), poses, slots and phases per bullet.
func _snap_formation(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	var cases := {}
	for layout in 6:
		cases["layout_%d" % layout] = {"layout": layout, "custom_slots": PackedVector2Array([Vector2(10, 0), Vector2(-20, 8), Vector2(0, 40)])}
	for facing in 5:
		cases["facing_%d" % facing] = {"facing": facing}
	for aim in 5:
		cases["aim_%d" % aim] = {"launch_aim": aim, "launch_target_group": &"snap_formation"}
	cases["rings"] = {"ring_count": 2, "alternate_rings": true, "pulse_amount": 0.4}
	cases["ranks"] = {"close_ranks": true, "slot_choice": 1}
	var target := Node2D.new()
	target.position = Vector2(400, 90)
	target.add_to_group(&"snap_formation")
	add_child(target)
	for label: String in cases:
		var f := BulletFormation2D.new()
		f.slot_count = 6
		f.return_after_distance = 60.0
		f.orbit_speed_degrees = 90.0
		for knob: String in cases[label]:
			f.set(knob, cases[label][knob])
		add_child(f)
		var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data(_flock_cloud(6, 7), 120.0, 60.0))
		f.join(v)
		for step in 90:
			f.position.x += 1.0
			factory.debug_advance_time(TRACE_STEP)
			if step == 40:
				f.launch(2)
			if step == 60:
				v.clear_bullet(3)
			if step % 15 == 14:
				_rec(section, "%s#t%d" % [label, step + 1], [_volley_state(v),
						range(6).map(func(i: int) -> Array: return [v.bullet_get_formation_slot(i), v.bullet_get_formation_phase(i)]), Array(f.get_slot_positions())])
		v.clear_all_bullets()
		f.free()
	target.free()
	factory.reset()
	factory.queue_free()
	await get_tree().process_frame


func _snap_flock(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	var capped := BulletFlock2D.new()
	capped.max_neighbors = 4
	var turn_cap := BulletFlock2D.new()
	turn_cap.max_turn_rate_degrees = 90.0
	var face_off := BulletFlock2D.new()
	face_off.face_heading = false
	var cases := {
		"separation": H.make_flock(2.0, 0.0, 0.0),
		"alignment": H.make_flock(0.0, 2.0, 0.0),
		"cohesion": H.make_flock(0.0, 0.0, 2.0),
		"defaults": BulletFlock2D.new(),
		"capped": capped,
		"turn_cap": turn_cap,
		"face_off": face_off,
		"wide_separation": H.make_flock(1.5, 1.0, 1.0, 40.0, 90.0),
	}
	for label in cases:
		var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data(_flock_cloud(16, 7), 120.0, 60.0))
		v.flock_join(cases[label])
		_rec(section, label + "#t0", _flock_state(v))
		_flock_run(section, factory, label, [v])
	# A stack parting, deterministically.
	var stack := []
	for k in 12:
		stack.append(Transform2D(0.0, Vector2(30, 30)))
	var stacked: BulletVolley2D = factory.spawn_volley(H.make_flight_data(stack, 80.0, 60.0))
	stacked.flock_join(H.make_flock(2.0, 0.0, 0.0))
	_flock_run(section, factory, "stacked", [stacked])
	# Scopes: one resource, Shared vs Per Volley vs separate resources.
	for scope in [BulletFlock2D.SCOPE_SHARED, BulletFlock2D.SCOPE_PER_VOLLEY]:
		var f := BulletFlock2D.new()
		var a: BulletVolley2D = factory.spawn_volley(H.make_flight_data(_flock_cloud(8, 11), 120.0, 60.0))
		var b: BulletVolley2D = factory.spawn_volley(H.make_flight_data(_flock_cloud(8, 12), 120.0, 60.0))
		a.flock_join(f, scope)
		b.flock_join(f, scope)
		_flock_run(section, factory, "scope_%d" % scope, [a, b])
	# A homing swarm (homing turns first, the flock bends it).
	var d := H.make_flight_data(_flock_cloud(16, 21, 40.0), 200.0, 60.0)
	d.homing_smoothing = 3.0
	d.homing_take_control_of_texture_rotation = true
	var swarm: BulletVolley2D = factory.spawn_volley(d)
	swarm.shared_homing_deque_push_back_global_position_target(Vector2(500, 200))
	swarm.flock_join(BulletFlock2D.new())
	_flock_run(section, factory, "homing_swarm", [swarm], 120)
	factory.queue_free()
	await get_tree().process_frame


## Splitting: seeded split flights through debug_advance_time. Every
## bullet_split payload (position, cause, depth) and each children volley's
## poses, headings and speeds right after the spawn and a few ticks later.
func _split_state(v: BulletVolley2D) -> Array:
	var rows: Array = []
	for i in v.get_amount_bullets():
		rows.append([v.get_bullet_transform(i), v.get_bullet_direction(i), v.get_bullet_speed_data(i).speed, v.is_bullet_status_enabled(i)])
	return rows


func _snap_split(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	var split_log: Array = []
	factory.bullet_split.connect(func(pos, cause, children, depth): split_log.append([pos, cause, depth, children]))
	var cases := {}
	var fan := BulletSplitStage2D.new()
	fan.count = 5
	fan.spread_degrees = 70.0
	fan.speed_multiplier_min = 0.5
	fan.speed_multiplier_max = 1.5
	cases["fan_ramp"] = [fan]
	var ring := BulletSplitStage2D.new()
	ring.count = 6
	ring.direction_mode = BulletSplitStage2D.DIRECTION_RING
	ring.relative_to_parent_heading = false
	ring.angle_offset_degrees = 15.0
	ring.spawn_offset_px = 6.0
	ring.scale_multiplier = 0.75
	cases["ring_world_offset_scale"] = [ring]
	var random := BulletSplitStage2D.new()
	random.count = 7
	random.direction_mode = BulletSplitStage2D.DIRECTION_RANDOM_IN_SPREAD
	random.angle_jitter_degrees = 4.0
	random.speed_distribution = BulletSplitStage2D.SPEED_RANDOM
	random.speed_multiplier_max = 2.0
	random.seed = 1234
	cases["random_seeded"] = [random]
	var fixed := BulletSplitStage2D.new()
	fixed.speed_mode = BulletSplitStage2D.SPEED_FIXED
	fixed.fixed_speed = 75.0
	var second := BulletSplitStage2D.new()
	second.count = 2
	second.speed_mode = BulletSplitStage2D.SPEED_FROM_SPAWN_DATA
	cases["two_stage_fixed_then_data"] = [fixed, second]
	var timer := BulletSplitStage2D.new()
	timer.split_on_lifetime_over = false
	timer.split_after_sec = 0.05
	timer.count = 2
	cases["timer"] = [timer]
	var survivor := BulletSplitStage2D.new()
	survivor.split_on_lifetime_over = false
	survivor.split_after_sec = 0.03
	survivor.parent_survives = true
	survivor.count = 3
	survivor.direction_mode = BulletSplitStage2D.DIRECTION_RING
	cases["timer_parent_survives"] = [survivor]
	for label in cases:
		split_log.clear()
		var data := H.make_volley_data(3, 120.0, 0.1)
		data.transforms = [Transform2D(0.3, Vector2(0, 0)), Transform2D(-0.6, Vector2(40, 10)), Transform2D(1.2, Vector2(80, -20))]
		data.all_bullet_rotation_data = [H.make_rotation(1.0, 5.0), H.make_rotation(2.0, 5.0), H.make_rotation(3.0, 5.0)]
		var chain := BulletSplitData2D.new()
		chain.stages = cases[label]
		var v: BulletVolley2D = factory.spawn_volley(data)
		v.split_set_data(chain, data)
		var seen := 0
		for t in 30:
			factory.debug_advance_time(TRACE_STEP)
			while seen < split_log.size():
				var e: Array = split_log[seen]
				_rec(section, "%s#split%d" % [label, seen], [e[0], e[1], e[2], _split_state(e[3])])
				seen += 1
		var last: Array = []
		for e in split_log:
			last.append(_split_state(e[3]))
		_rec(section, label + "#end", last)
		factory.free_active_bullets()
		await get_tree().process_frame
	factory.queue_free()
	await get_tree().process_frame


# ---- 12. Lasers --------------------------------------------------------------

const LASER_STEP := 1.0 / 16.0 # exact binary ticks: phases and intervals land on their ticks


func _laser_state(l: LaserVolley2D) -> Array:
	var rows: Array = [l.get_phase(), snappedf(l.get_current_width(), 0.0001)]
	for i in l.get_beam_count():
		var names: Array = []
		for t in l.get_pierced_targets(i):
			names.append(str(t.name))
		rows.append([l.get_beam_points(i), l.get_beam_length(i), l.get_beam_angle(i), l.is_beam_blocked(i), names])
	return rows


func _snap_laser(kind: int, length: float, setup: Callable = Callable()) -> LaserData2D:
	var d := H.make_laser(0.0, 0.0, 1.5, 0.125, length)
	d.type = kind as LaserData2D.LaserType
	d.speed = 480.0 # 30 px per tick
	if setup.is_valid():
		setup.call(d)
	return d


func _snap_lasers(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	var world := Node2D.new()
	add_child(world)
	# Walls (layer 16): right at x = 410 (face), top and bottom at y = -250 / 250.
	for spec in [[Vector2(420, 0), Vector2(20, 600)], [Vector2(0, -260), Vector2(1200, 20)], [Vector2(0, 260), Vector2(1200, 20)]]:
		var wall := StaticBody2D.new()
		wall.collision_layer = 16
		wall.collision_mask = 0
		var cs := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = spec[1]
		cs.shape = box
		wall.add_child(cs)
		wall.position = spec[0]
		world.add_child(wall)
	# Targets (layer 4) on the x axis, a graze target above it.
	for k in 4:
		var a := Area2D.new()
		a.name = "T%d" % k
		a.collision_layer = 4
		a.monitorable = true
		var cs := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = Vector2(20, 60)
		cs.shape = box
		a.add_child(cs)
		a.position = Vector2(90 + 80 * k, 0)
		world.add_child(a)
	var grazer := Node2D.new()
	grazer.name = "G"
	grazer.position = Vector2(200, 45)
	world.add_child(grazer)
	grazer.add_to_group(&"snap_laser_graze")
	for i in 3:
		await get_tree().physics_frame
	var laser_log: Array = []
	var tick := [0]
	factory.laser_phase_changed.connect(func(_l, p: int) -> void: laser_log.append([tick[0], "phase", p]))
	factory.laser_pierce_started.connect(func(t: Object, _l, i: int, p: Vector2) -> void: laser_log.append([tick[0], "start", str(t.name), i, p]))
	factory.laser_hit.connect(func(t: Object, _l, i: int, p: Vector2) -> void: laser_log.append([tick[0], "hit", str(t.name), i, p]))
	factory.laser_pierce_ended.connect(func(t: Object, _l, i: int) -> void: laser_log.append([tick[0], "end", str(t.name), i]))
	factory.laser_wall_hit.connect(func(_l, i: int, p: Vector2, n: Vector2) -> void: laser_log.append([tick[0], "wall", i, p, n]))
	factory.laser_finished.connect(func(_l) -> void: laser_log.append([tick[0], "finished"]))
	factory.laser_grazed.connect(func(t: Object, _l, i: int, _z, r: int) -> void: laser_log.append([tick[0], "graze", str(t.name) if t != null else "", i, r]))
	factory.laser_graze_exited.connect(func(t: Object, _l, i: int, _z, r: int) -> void: laser_log.append([tick[0], "graze_exit", str(t.name) if t != null else "", i, r]))
	var beam := LaserData2D.LASER_BEAM
	var bolt := LaserData2D.LASER_BOLT
	var curvy := LaserData2D.LASER_CURVY
	var origin := [Transform2D(0.0, Vector2.ZERO)]
	var fan := [Transform2D(-0.3, Vector2.ZERO), Transform2D(0.0, Vector2.ZERO), Transform2D(0.4, Vector2(0, 20))]
	var cases := {
		"beam_pierce_all": [_snap_laser(beam, 300.0), origin, Callable()],
		"beam_phases": [_snap_laser(beam, 300.0, func(d: LaserData2D) -> void:
			d.charge_sec = 0.25
			d.grow_sec = 0.125
			d.hit_while_growing = false), origin, Callable()],
		"beam_hit_interval": [_snap_laser(beam, 300.0, func(d: LaserData2D) -> void: d.hit_interval_sec = 0.1875), origin, Callable()],
		"beam_pierce_limit_cut": [_snap_laser(beam, 300.0, func(d: LaserData2D) -> void: d.pierce_limit = 2), origin, Callable()],
		"beam_wall_stop": [_snap_laser(beam, 900.0, func(d: LaserData2D) -> void: d.wall_mask = 16), fan, Callable()],
		"beam_reflections": [_snap_laser(beam, 1400.0, func(d: LaserData2D) -> void:
			d.wall_mask = 16
			d.reflections = 3), [Transform2D(0.5, Vector2.ZERO)], Callable()],
		"beam_extend": [_snap_laser(beam, 600.0, func(d: LaserData2D) -> void:
			d.extend_speed = 640.0
			d.wall_mask = 16), origin, Callable()],
		"beam_sweep_arc": [_snap_laser(beam, 300.0, func(d: LaserData2D) -> void:
			d.sweep_speed_degrees = 120.0
			d.sweep_arc_degrees = 60.0), fan, Callable()],
		"beam_sweep_free": [_snap_laser(beam, 300.0, func(d: LaserData2D) -> void: d.sweep_speed_degrees = -200.0), origin, Callable()],
		"beam_track": [_snap_laser(beam, 300.0, func(d: LaserData2D) -> void:
			d.aim = LaserData2D.LASER_AIM_TRACK
			d.turn_rate_degrees = 90.0), origin, func(l: LaserVolley2D) -> void: l.set_targets([Vector2(0, 300)])],
		"beam_lock_on": [_snap_laser(beam, 500.0, func(d: LaserData2D) -> void: d.aim = LaserData2D.LASER_AIM_LOCK_ON), fan, func(l: LaserVolley2D) -> void: l.set_targets([grazer])],
		"beam_graze": [_snap_laser(beam, 300.0), origin, func(l: LaserVolley2D) -> void: l.graze_set_zones([_graze_zone([30.0, 60.0], GrazeZone2D.REGRAZE_ONCE, true)], &"snap_laser_graze")],
		"bolt_pierce": [_snap_laser(bolt, 60.0), origin, Callable()],
		"bolt_pierce_limit": [_snap_laser(bolt, 60.0, func(d: LaserData2D) -> void: d.pierce_limit = 2), origin, Callable()],
		"bolt_reflect": [_snap_laser(bolt, 60.0, func(d: LaserData2D) -> void:
			d.wall_mask = 16
			d.reflections = 2), [Transform2D(0.7, Vector2.ZERO)], Callable()],
		"bolt_track": [_snap_laser(bolt, 60.0, func(d: LaserData2D) -> void:
			d.aim = LaserData2D.LASER_AIM_TRACK
			d.turn_rate_degrees = 180.0), fan, func(l: LaserVolley2D) -> void: l.set_targets([Vector2(-200, 200)])],
		"curvy_wave": [_snap_laser(curvy, 200.0, func(d: LaserData2D) -> void:
			d.wave_amplitude = 30.0
			d.wave_frequency = 1.5), fan, Callable()],
		"curvy_track_wall": [_snap_laser(curvy, 200.0, func(d: LaserData2D) -> void:
			d.aim = LaserData2D.LASER_AIM_TRACK
			d.turn_rate_degrees = 120.0
			d.wall_mask = 16), origin, func(l: LaserVolley2D) -> void: l.set_targets([Vector2(400, -240)])],
	}
	for label in cases:
		var c: Array = cases[label]
		laser_log.clear()
		tick[0] = 0
		var poses: Array[Transform2D] = []
		for p in c[1]:
			poses.append(p)
		var l: LaserVolley2D = factory.spawn_laser(c[0], poses)
		if (c[2] as Callable).is_valid():
			(c[2] as Callable).call(l)
		for t in 40:
			tick[0] += 1
			factory.debug_advance_time(LASER_STEP)
			_rec(section, "%s#%02d" % [label, t], _laser_state(l))
			if l.is_pooled():
				break
		_rec(section, label + "#signals", laser_log.duplicate(true))
		factory.clear_active_lasers(false)
		factory.debug_advance_time(LASER_STEP)
	# LaserSpawner2D: one shot per pattern source, a beam per slot.
	var data := _snap_laser(beam, 120.0)
	for c in ClassDB.class_get_integer_constant_list("LaserSpawner2D"):
		if not String(c).begins_with("PATTERN_FROM_"):
			continue
		var sp := LaserSpawner2D.new()
		sp.set_shooting_enabled(false)
		sp.laser_data = data
		sp.pattern_source = ClassDB.class_get_integer_constant("LaserSpawner2D", c) as PatternSpawner2D.PatternSource
		sp.helper_bullets_amount = 5
		for p in sp.get_property_list():
			if String(p["name"]).ends_with("_seed") and int(p["type"]) == TYPE_INT:
				sp.set(p["name"], 77) # seed 0 randomizes from the clock
		sp.position = Vector2(-100, 30)
		world.add_child(sp)
		sp.set_bullet_factory(factory)
		var fired: Array = []
		sp.laser_fired.connect(func(l: LaserVolley2D, _n: int) -> void: fired.append(l))
		sp.shoot_once()
		var row: Array = [fired.size()]
		if not fired.is_empty():
			var l: LaserVolley2D = fired[0]
			factory.debug_advance_time(LASER_STEP)
			for i in l.get_beam_count():
				row.append([l.get_beam_start(i), l.get_beam_angle(i), l.get_beam_end(i)])
		_rec(section, "spawner_" + String(c), row)
		sp.free()
		factory.clear_active_lasers(false)
		factory.debug_advance_time(LASER_STEP)
	world.queue_free()
	factory.queue_free()
	await get_tree().process_frame


## Turrets: every pick, with and without lead, an arc and a turn speed, against
## three nodes that move on: where it points, at whom, and what its gun fired.
func _snap_turret(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	var cases := {"keep": {"keep_target": true}, "no_lead": {"lead_target": false}, "slow": {"turn_speed_degrees": 90.0, "rotation": 2.5}, "arc": {"arc_degrees": 60.0, "rotation": 1.0}, "rest": {"max_range": 160.0, "turn_speed_degrees": 60.0, "return_to_rest": true, "rotation": -1.0},
			"near_and_far": {"min_range": 120.0, "max_range": 260.0}, "free_guns": {"guns_need_target": false, "max_range": 1.0}}
	for pick in 5: # all but Random
		cases["pick_%d" % pick] = {"pick": pick, "pick_property": "z_index"}
	for label: String in cases:
		var foes: Array[Node2D] = []
		for i in 3:
			var foe := Node2D.new()
			foe.position = Vector2(150.0 + 60.0 * i, 0.0).rotated(2.0 * i)
			foe.z_index = [2, 7, 4][i]
			foe.add_to_group(&"snapshot_foes")
			add_child(foe)
			foes.append(foe)
		var turret := BulletTurret2D.new()
		turret.target_group = &"snapshot_foes"
		for knob: String in cases[label]:
			turret.set(knob, cases[label][knob])
		var gun := BulletSpawner2D.new()
		gun.spawn_data = H.make_volley_data(1, 300.0, 2.0)
		gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FAN
		gun.helper_bullets_amount = 1
		gun.shoot_interval_sec = 0.2
		turret.add_child(gun)
		add_child(turret)
		for frame in 60:
			await get_tree().physics_frame
			for i in 3:
				foes[i].position += Vector2(2.0 - i, 1.5).rotated(i)
			if frame % 12 == 11:
				_rec(section, "%s#t%d" % [label, frame + 1], [turret.rotation, foes.find(turret.get_target()), turret.is_on_target(), turret.get_aim_position(), gun.get_volleys_fired()])
		turret.free()
		for foe in foes:
			foe.free()
		factory.clear_active_bullets()
	factory.reset()
	factory.queue_free()
	await get_tree().process_frame


## Zones: every response, reflect mode and shape and the field over a cloud of
## bullets crossing a zone that moves and turns; poses, velocities and signals.
## What the graphics card is given for a look: the numbers of its layers, its
## pictures and its shader code.
func _look_paint(v: BulletVolley2D) -> Array:
	var paint := v.material as ShaderMaterial
	var given: Array = [paint.shader.code.sha256_text()]
	for uniform: Dictionary in paint.shader.get_shader_uniform_list():
		var value: Variant = paint.get_shader_parameter(uniform.name)
		given.append([uniform.name, (value as Texture2D).get_image().get_data() if value is Texture2D else null if value is Object else value])
	return given


## debug_get_look_stats with what is drawn in place of the objects (their ids
## differ between builds).
func _look_stats(factory: BulletFactory2D) -> Dictionary:
	var stats := factory.debug_get_look_stats()
	stats.erase("shaders") # kept from one look to the next, however many came before
	for row: Dictionary in stats.get("drawn", []):
		row["multimesh"] = (row["multimesh"] as MultiMesh).buffer.slice(0, 16 * int(row["count"]))
		row.erase("material")
	return stats


## Every preset (and the ways to color one) fired, flown, bounced and ended.
func _snap_look(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	var cases := {}
	for id in range(1, BulletLook2D.get_preset_names().size()):
		cases["preset_%d" % id] = {"preset": id}
	var ramp := Gradient.new()
	ramp.colors = PackedColorArray([Color.CYAN, Color.MAGENTA])
	for mode in 4:
		cases["gradient_%d" % mode] = {"preset": 1, "gradient": ramp, "gradient_mode": mode}
	cases["dyed"] = {"preset": 1, "recolor": true, "color": Color.GREEN, "saturation": 0.6, "hue_shift_degrees": 40.0}
	cases["hues"] = {"preset": 5, "hue_random_degrees": 90.0, "hue_cycle_degrees": 45.0, "size": 1.5, "brightness": 2.0, "afterglow": false}
	for label: String in cases:
		factory.debug_seed_cosmetic_rng(7)
		var look := BulletLook2D.new()
		for knob: String in cases[label]:
			look.set(knob, cases[label][knob])
		var data := H.make_volley_data(4, 240.0, 0.5)
		data.look = look
		data.texture_size = Vector2(32, 24)
		if label == "hues":
			data.bullet_colors = PackedColorArray([Color.RED, Color.BLUE])
		var v: BulletVolley2D = factory.spawn_volley(data)
		_rec(section, "%s.paint" % label, _look_paint(v))
		for step in 40:
			factory.debug_advance_time(TRACE_STEP)
			if step == 10:
				v.all_bullets_turn(0.8)
			if step in [0, 12, 39]:
				_rec(section, "%s#t%d" % [label, step + 1], [v.multimesh.buffer, _look_stats(factory)])
		factory.reset()
	factory.queue_free()
	await get_tree().process_frame


## Every look of a laser's body: shader, colors, uniforms, the mesh of a beam, a
## bolt and a snake in flight.
func _snap_laser_look(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	for id in range(1, LaserBodyLook2D.get_preset_names().size()):
		for kind in 3:
			factory.debug_seed_cosmetic_rng(7)
			var data := _snap_laser(kind, 200.0)
			data.body_look = LaserBodyLook2D.create_preset(id as LaserBodyLook2D.Preset, Color.TRANSPARENT if id % 2 else Color.ORANGE)
			var laser: LaserVolley2D = factory.spawn_laser(data, [Transform2D(0.4, Vector2(30, -20))] as Array[Transform2D])
			for step in 12:
				factory.debug_advance_time(TRACE_STEP)
			var drawn := laser.debug_get_body_look(1.0)
			var paint: ShaderMaterial = drawn.material
			drawn.erase("material")
			var given: Array = [paint.shader.code.sha256_text()]
			for uniform: Dictionary in paint.shader.get_shader_uniform_list():
				var value: Variant = paint.get_shader_parameter(uniform.name)
				given.append([uniform.name, (value as Texture2D).get_image().get_data() if value is Texture2D else null if value is Object else value])
			_rec(section, "preset_%d.kind_%d" % [id, kind], [given, drawn])
			factory.reset()
	factory.queue_free()
	await get_tree().process_frame


## A value with every resource in it spelled out: its class and stored properties.
func _spelled(value: Variant) -> Variant:
	if value is Resource:
		var stored := {"class": (value as Resource).get_class()}
		for p in (value as Resource).get_property_list():
			if p.usage & PROPERTY_USAGE_STORAGE and not String(p.name).begins_with("resource_") and p.name != "script":
				stored[p.name] = _spelled((value as Resource).get(p.name))
		return stored
	if value is Array:
		return (value as Array).map(_spelled)
	return value


## What every ready-made weapon sets, and its first shots.
func _snap_weapons(section: String) -> void:
	for lasers: bool in [false, true]:
		var names := LaserSpawner2D.get_weapon_preset_names() if lasers else BulletSpawner2D.get_weapon_preset_names()
		_rec(section, "names.%s" % lasers, names)
		for weapon in range(1, names.size()):
			var settings: Dictionary = LaserSpawner2D.get_weapon_preset_settings(weapon, Color.ORANGE if weapon % 2 else Color.TRANSPARENT) if lasers else BulletSpawner2D.get_weapon_preset_settings(weapon, Color.ORANGE if weapon % 2 else Color.TRANSPARENT)
			var plain := {}
			for key: String in settings:
				plain[key] = _spelled(settings[key])
			_rec(section, "%s.settings" % names[weapon], plain)


## Escorts around two bullets that turn, hunting two runners, until one leader
## ends: every setting of BulletEscort2D away from its default once.
func _snap_escort(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	var hunt := {"hunt_group": &"escort_prey", "hunt_range": 160.0, "hunt_search_sec": 0.05}
	var cases := {"defaults": {}, "slow_turn": {"turn_speed_degrees": 45.0}, "upright": {"turn_with_leader": false, "spin_speed_degrees": -300.0},
			"flat": {"flatness": 0.8, "tilt_degrees": 30.0, "tilt_step_degrees": 60.0}, "pulse": {"pulse_amount": 0.4, "pulse_sec": 0.5, "pulse_spread": 0.3},
			"slow_way": {"travel_speed": 90.0, "smooth_sec": 0.0}, "launch": {"launch_after_sec": 0.3, "launch_step_sec": 0.05}, "life": {"hold_life_time": false},
			"circle": hunt, "dive": hunt.merged({"hunt_style": 1}), "short": hunt.merged({"hunt_for_sec": 0.2, "max_hunts": 2, "hunt_radius": 20.0}),
			"leash": hunt.merged({"leash_range": 60.0}), "no_way_back": hunt.merged({"comes_back": false, "hunt_for_sec": 0.3}), "launch_at": hunt.merged({"hunt_range": 40.0, "launch_after_sec": 0.2})}
	for facing in range(1, 5):
		cases["facing_%d" % facing] = {"facing": facing}
	for rule in range(1, 4):
		cases["end_%d" % rule] = {"when_leader_ends": rule}
	for label: String in cases:
		var prey: Array[Node2D] = []
		for k in 2:
			var node := Node2D.new()
			node.add_to_group(&"escort_prey")
			add_child(node)
			prey.append(node)
		var events: Array = []
		factory.escort_broke_away.connect(func(_v: BulletVolley2D, i: int, target: Node2D) -> void: events.append(["away", i, prey.find(target)]))
		factory.escort_returned.connect(func(_v: BulletVolley2D, i: int) -> void: events.append(["back", i]))
		factory.escort_leader_lost.connect(func(_v: BulletVolley2D, i: int) -> void: events.append(["lost", i]))
		var lead_data := H.make_volley_data(2, 180.0, 60.0)
		lead_data.transforms = [Transform2D(0.0, Vector2.ZERO), Transform2D(0.9, Vector2(0, 60))]
		var lead: BulletVolley2D = factory.spawn_volley(lead_data)
		var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(6, 220.0, 0.6))
		var settings := BulletEscort2D.new()
		for knob: String in cases[label]:
			settings.set(knob, cases[label][knob])
		v.escort_bullets(lead, settings, PackedInt32Array(), PackedVector2Array([Vector2(40, 0), Vector2(-20, 30), Vector2(-20, -30)]))
		var flight: Array = []
		for step in 60:
			prey[0].position = Vector2(120 + step * 2, 40)
			prey[1].position = Vector2(60, 150 - step)
			lead.bullet_turn(0, 0.03)
			if step == 40:
				lead.disable_bullet(1)
			factory.debug_advance_time(TRACE_STEP)
			if step % 6 == 0:
				for i in 6:
					flight.append([v.get_bullet_transform(i), v.get_bullet_velocity(i), v.bullet_get_escort_phase(i), v.bullet_get_leader(i)])
		_rec(section, "%s.flight" % label, flight)
		_rec(section, "%s.events" % label, events)
		for line: Dictionary in factory.escort_broke_away.get_connections() + factory.escort_returned.get_connections() + factory.escort_leader_lost.get_connections():
			(line.signal as Signal).disconnect(line.callable)
		factory.reset()
		for node in prey:
			node.free()
	factory.queue_free()
	await get_tree().process_frame


## Every way bullets, effects and lasers are drawn, y-sorted: the rows of a flight.
func _snap_y_sort(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	var world := Node2D.new()
	world.y_sort_enabled = true
	add_child(world)
	await get_tree().process_frame
	await get_tree().process_frame
	factory.debug_seed_cosmetic_rng(5)
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_bullets = true
	var shot := func(change: Callable) -> void:
		var d := H.make_volley_data(6, 90.0, 60.0)
		d.transforms = range(6).map(func(i: int) -> Transform2D: return Transform2D(i * 1.1, Vector2(i * 30, 200 + i * 17)))
		change.call(d)
		factory.spawn_volley(d)
	var beam := func(change: Callable) -> void:
		var d := LaserData2D.new()
		d.charge_sec = 0.2
		d.active_sec = 60.0
		d.length = 220.0
		change.call(d)
		factory.spawn_laser(d, [Transform2D(0.7, Vector2(40, 180))])
	var cases := {
		"plain": func() -> void: shot.call(func(_d: BulletVolleyData2D) -> void: pass),
		"offset": func() -> void: shot.call(func(d: BulletVolleyData2D) -> void: d.y_sort_offset = 33.0),
		"colors": func() -> void: shot.call(func(d: BulletVolleyData2D) -> void:
			d.use_bullet_colors = true
			d.bullet_colors = PackedColorArray([Color.RED, Color.CYAN])
			d.tile_bullet_colors = true),
		"trail": func() -> void: shot.call(func(d: BulletVolleyData2D) -> void: d.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 3)]),
		"look": func() -> void: shot.call(func(d: BulletVolleyData2D) -> void: d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)),
		"beam": func() -> void: beam.call(func(_d: LaserData2D) -> void: pass),
		"lightning": func() -> void: beam.call(func(d: LaserData2D) -> void: d.lightning = LaserLightning2D.new()),
		"effect": func() -> void: factory.spawn_layer_effect(H.make_effect_layer(EffectLayerData2D.EFFECT_ON_HIT, 3), Transform2D(0.3, Vector2(50, 210))),
	}
	for step: float in [8.0, 1.0, 40.0]:
		factory.y_sort_step = step
		for label: String in cases:
			world.transform = Transform2D(0.2, Vector2(7, -11)) if label == "offset" else Transform2D.IDENTITY
			cases[label].call()
			var flight: Array = []
			for tick in 24:
				factory.debug_advance_time(TRACE_STEP)
				if tick % 4 == 0:
					flight.append(Array(factory.debug_get_y_sort_rows()).map(func(row: Dictionary) -> Dictionary:
						var plain := {}
						for key: String in row:
							if not row[key] is Object and typeof(row[key]) != TYPE_RID:
								plain[key] = row[key]
						return plain))
			_rec(section, "%s.%d" % [label, int(step)], flight)
			factory.reset()
			await get_tree().process_frame
	factory.queue_free()
	world.queue_free()
	await get_tree().process_frame


func _snap_zone(section: String) -> void:
	var factory := BulletFactory2D.new()
	add_child(factory)
	await get_tree().process_frame
	await get_tree().process_frame
	var cases := {"clear": {"response": 0}, "capacity": {"response": 0, "capacity": 5}, "through": {"response": 3}, "ring": {"response": 1, "inner_radius": 30.0},
			"field": {"response": 3, "speed_scale": 0.4, "pull": 300.0, "swirl": -200.0, "wind": Vector2(0, 90)}, "replaced": {"response": 1, "reflected_data": H.make_volley_data(1, 260.0, 5.0)}}
	for mode in 4:
		for shape in 2:
			cases["reflect_%d_%d" % [mode, shape]] = {"response": 1, "reflect_mode": mode, "shape": shape, "size": Vector2(90, 24), "reflect_speed_scale": 1.2}
	cases["arc"] = {"response": 1, "inner_radius": 30.0, "arc_degrees": 130.0}
	cases["cone"] = {"response": 3, "arc_degrees": 70.0, "speed_scale": 0.3}
	for label: String in cases:
		var zone := BulletZone2D.new()
		zone.radius = 48.0
		for knob: String in cases[label]:
			zone.set(knob, cases[label][knob])
		var events: Array = []
		zone.bullets_entered.connect(func(_v: BulletVolley2D, bullets: PackedInt32Array, at: PackedVector2Array) -> void: events.append(["in", bullets, at]))
		zone.bullets_exited.connect(func(_v: BulletVolley2D, bullets: PackedInt32Array) -> void: events.append(["out", bullets]))
		zone.bullets_reflected.connect(func(_v: BulletVolley2D, bullets: PackedInt32Array) -> void: events.append(["back", bullets]))
		zone.used_up.connect(func() -> void: events.append(["used up"]))
		add_child(zone)
		var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data(_flock_cloud(16, 11), 240.0, 60.0))
		for step in 60:
			zone.position += Vector2(1.5, -0.5)
			zone.rotation += 0.04
			factory.debug_advance_time(TRACE_STEP)
			if step % 12 == 11:
				_rec(section, "%s#t%d" % [label, step + 1], [factory.get_active_volleys().map(func(x: BulletVolley2D) -> Variant: return _volley_state(x)), events.duplicate(), zone.get_taken_count(), zone.count_bullets()])
		zone.free()
		if is_instance_valid(v):
			factory.clear_active_bullets()
	factory.reset()
	factory.queue_free()
	await get_tree().process_frame


func _snap_actors(section: String) -> void:
	var foe := Node2D.new()
	foe.add_to_group(&"actors_prey")
	foe.position = Vector2(90, 30)
	add_child(foe)
	var actor := BulletActor2D.new()
	actor.target_group = &"actors_prey"
	actor.seed = 567
	for move in [4, 6, 7, 3, 8]:
		var state := ActorState2D.new()
		state.name = "Mode%d" % move
		state.move = move
		state.duration_sec = 0.2
		state.distance = 12
		state.radius = 90
		actor.add_child(state)
	add_child(actor)
	for frame in 60:
		await get_tree().physics_frame
		_rec(section, str(frame), [actor.position, actor.rotation, actor.get_state(), actor.get_state_time(), actor.get_target() == foe])
	actor.free()
	foe.free()
	var player := BulletPlayer2D.new()
	player.stays_on_screen = false
	player.use_default_keys = false
	player.aim = BulletPlayer2D.AIM_MOVEMENT
	player.respawn_sec = 0.05
	add_child(player)
	Input.action_press(player.action_right, 0.5)
	for frame in 12:
		await get_tree().physics_frame
		if frame == 5:
			player.kill()
		_rec(section, "player/%d" % frame, [player.position, player.health, player.is_invulnerable(), player.is_dead(), player.guns_hit_layers])
	Input.action_release(player.action_right)
	player.free()
	var wave := BulletWave2D.new()
	var wave_events: Array = []
	wave.seed = 91
	wave.spawn_place = BulletWave2D.PLACE_RANDOM_IN_RECT
	wave.repeat = 2
	wave.repeat_delay_sec = 0.05
	wave.stagger_sec = 0.05
	wave.spawn_warning_sec = 0.03
	wave.health_scale_per_repeat = 1.5
	wave.wave_started.connect(func(n: int) -> void: wave_events.append(["started", n]))
	wave.about_to_spawn.connect(func(at: Vector2) -> void: wave_events.append(["about", at]))
	wave.enemy_spawned.connect(func(node: Node) -> void: wave_events.append(["spawned", str(node.name), node.position, node.max_health]))
	wave.wave_cleared.connect(func(n: int) -> void: wave_events.append(["cleared", n]))
	wave.finished.connect(func() -> void: wave_events.append(["finished"]))
	for i in 3:
		var crate := BulletHurtbox2D.new()
		crate.name = "Crate%d" % i
		wave.add_child(crate)
	add_child(wave)
	for frame in 40:
		await get_tree().physics_frame
		if frame % 16 == 15:
			for node in wave.get_children():
				node.free()
		_rec(section, "wave/%d" % frame, [wave.get_alive_count(), wave_events.duplicate()])
	wave.free()
