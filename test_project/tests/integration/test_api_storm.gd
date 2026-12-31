extends BlastTest
## The API storm: a small battle (two gun spawners, a laser spawner, a turret,
## a formation, zones, targets, walls) runs through real physics while random
## properties of random plugin objects are set to random values and random
## methods are called with random arguments: every bound property and method of
## every plugin class (read from ClassDB, so new API joins by itself), on
## nodes, resources in use, volleys and lasers in flight and stale handles.
## Values go from ordinary to hostile (NaN, INF, 1e30, -1, null, a freed node).
## Whatever a script does, the plugin
##   - never crashes and never lets an engine error out (it checks first and
##     reports in its own words: "<Class>.<method>: ..."),
##   - keeps its books balanced and every bullet at a finite place,
##   - never hangs (a step stays inside a generous time budget),
##   - and is as good as new after a reset: a plain volley fired by a spawner
##     with default settings flies exactly like in a fresh factory.
## A failure names its seed and the last calls. STORM_SEEDS=<n> runs n seeds
## from STORM_FROM (default 1), STORM_ONLY=<a,b> those, STORM_STEPS=<n> makes
## each longer, STORM_LOG=<file>
## writes every call before it is made (to find a crash or a hang).

const DEFAULT_SEEDS := 4
const STEPS := 150
const GROUP := &"storm_targets"
const LIMIT := 200 # bullets per pattern: keeps absurd amounts quick
const STEP_BUDGET_MS := 3000.0
## Amounts of work the developer asks for by name, uncapped on purpose: the
## storm asks for sane ones.
const WORK_KNOBS := {
	"max_shots_per_frame": 16, "count": 24, "max_split_children": 200, "split_max_children_per_sweep": 500,
	"emitter_max_shots_per_sweep": 100, "max_hits_per_beam": 64, "chain_jumps": 12, "reflections": 12,
	"volley_count": 6, "amount": 60, "max_instances": 64, "amount_volleys": 6, "burst_count": 12, "max_depth": 4,
}
## Never called: they change what the test itself measures or stands on.
const SKIP := ["debug_free_like_release", "set_max_bullets_per_pattern", "debug_set_pattern_cache_verify",
	"debug_set_collision_culling_verify", "debug_seed_cosmetic_rng", "debug_advance_time",
	"reload_jitter_sec", "set_reload_jitter_sec"] # the last ones roll from the clock: a seed must replay

var rng := RandomNumberGenerator.new()
var hostility := 0.2
var world: Node2D
var nodes: Array = [] # plugin nodes (recreated when a call freed them)
var fired: Array = [] # volleys and lasers ever seen (stale handles included)
var resources := {} # class -> Array of instances
var targets: Array = []
var recent: Array[String] = []
var log_file: FileAccess
var calls := 0
var signals_left := -1 # calls the handlers may still make in this step
var _apis := {} # class -> {properties, methods}


func _seeds() -> Array:
	var only := OS.get_environment("STORM_ONLY")
	if only != "":
		return Array(only.split(",", false)).map(func(s: String) -> int: return int(s))
	var from := maxi(int(OS.get_environment("STORM_FROM")), 1)
	return range(from, from + (int(OS.get_environment("STORM_SEEDS")) if OS.get_environment("STORM_SEEDS") != "" else DEFAULT_SEEDS))


func before_each() -> void:
	await super()
	BulletPatterns2D.set_max_bullets_per_pattern(LIMIT)
	nodes = []
	fired = []
	resources = {}
	targets = []
	recent = []
	calls = 0
	signals_left = -1


# ---- What the API is ---------------------------------------------------------

func _is_plugin_class(cls: String) -> bool:
	return ClassDB.class_exists(cls) and ClassDB.class_get_api_type(cls) == ClassDB.API_EXTENSION


func _api(cls: String) -> Dictionary:
	if not _apis.has(cls):
		var api := {"properties": [], "methods": []}
		var at := cls
		while _is_plugin_class(at):
			for p: Dictionary in ClassDB.class_get_property_list(at, true):
				if p.usage & (PROPERTY_USAGE_GROUP | PROPERTY_USAGE_SUBGROUP | PROPERTY_USAGE_CATEGORY) == 0 and not p.name in SKIP:
					api.properties.append(p)
			for m: Dictionary in ClassDB.class_get_method_list(at, true):
				if not String(m.name).begins_with("_") and not m.name in SKIP and m.flags & METHOD_FLAG_VIRTUAL == 0:
					api.methods.append(m)
			at = ClassDB.get_parent_class(at)
		_apis[cls] = api
	return _apis[cls]


# ---- Random values -----------------------------------------------------------

func _pick(from: Array) -> Variant:
	return from[rng.randi() % from.size()] if not from.is_empty() else null


func _real() -> float:
	if rng.randf() < hostility:
		return _pick([-1.0, NAN, INF, -INF, 1.0e6, 1.0e9, 1.0e30, -1.0e30, 1.0e300, 1.0e-30, -0.0, 1.0e19])
	return _pick([0.0, 0.0, 0.05, 0.1, 0.25, 0.5, 1.0, 1.0, 2.0, 5.0, 10.0, 45.0, 60.0, 120.0, 360.0, 800.0, -0.5, -30.0]) * _pick([1.0, 1.0, rng.randf()])


func _integer(name: String) -> int:
	for knob: String in WORK_KNOBS:
		if name == knob or name.ends_with("_" + knob):
			return rng.randi_range(-1, WORK_KNOBS[knob])
	if rng.randf() < hostility:
		return _pick([-1, -5, 999, 1 << 20, (1 << 31) - 1, 1 << 31, (1 << 32) + 1, -(1 << 31)])
	return _pick([0, 0, 1, 1, 2, 3, 4, 5, 6, 7, 8, 12, 24])


func _point() -> Vector2:
	if rng.randf() < hostility:
		return Vector2(_real(), _real())
	return Vector2(rng.randf_range(-300, 900), rng.randf_range(-300, 700))


func _pose() -> Transform2D:
	if rng.randf() < hostility:
		return Transform2D(Vector2(_real(), _real()), Vector2(_real(), _real()), _point())
	return Transform2D(rng.randf() * TAU, _point())


func _object(classes: String) -> Object:
	if rng.randf() < 0.12:
		return null
	var cls: String = _pick(Array(classes.split(","))) if classes != "" else "" # "CanvasItemMaterial,ShaderMaterial"
	if cls == "" or cls == "Object" or cls == "Node" or cls == "Node2D":
		return _pick(targets.filter(is_instance_valid) + nodes.filter(is_instance_valid) + [world])
	if ClassDB.is_parent_class(cls, "Node"):
		return _pick((nodes + fired + targets).filter(func(o: Variant) -> bool: return is_instance_valid(o) and o.is_class(cls)))
	if cls == "Resource":
		return _pick(_pick(resources.values()))
	if not resources.has(cls):
		resources[cls] = _engine_resources(cls)
	return _pick(resources[cls])


## Engine resources by class, ordinary ones and an odd one each.
func _engine_resources(cls: String) -> Array:
	match cls:
		"Shape2D":
			var circle := CircleShape2D.new()
			circle.radius = 6.0
			return [circle, RectangleShape2D.new(), CapsuleShape2D.new(), SegmentShape2D.new()]
		"Curve":
			return [H.make_flat_curve(1.0), Curve.new()]
		"Curve2D":
			var path := Curve2D.new()
			path.add_point(Vector2.ZERO)
			path.add_point(Vector2(200, 60))
			path.add_point(Vector2(0, 160))
			return [path, Curve2D.new()]
		"Gradient":
			return [Gradient.new()]
		"Texture2D":
			return [PlaceholderTexture2D.new(), ImageTexture.create_from_image(Image.create_empty(8, 8, false, Image.FORMAT_RGBA8)), AtlasTexture.new()]
		"SpriteFrames":
			return [H.make_volley_data(1, 1.0).sprite_frames, SpriteFrames.new()]
		"Material", "ShaderMaterial", "CanvasItemMaterial":
			return [CanvasItemMaterial.new(), ShaderMaterial.new()]
		"PackedScene":
			return [make_probe_scene(), PackedScene.new()]
		"AudioStream":
			return [AudioStreamWAV.new()]
		"Mesh":
			return [QuadMesh.new()]
	return [ClassDB.instantiate(cls)] if ClassDB.can_instantiate(cls) and ClassDB.is_parent_class(cls, "Resource") else []


func _value(info: Dictionary) -> Variant:
	var name := String(info.name)
	match int(info.type):
		TYPE_BOOL:
			return rng.randf() < 0.5
		TYPE_INT:
			return _integer(name)
		TYPE_FLOAT:
			return _real()
		TYPE_STRING, TYPE_STRING_NAME:
			return _pick(["", "", String(GROUP), "nobody", "default", "Target0", "StormSpawner"])
		TYPE_NODE_PATH:
			return NodePath(_pick(["", "", "..", ".", "../Target0", "../Factory", "nowhere", "../StormZone"]))
		TYPE_VECTOR2:
			return Vector2(_real(), _real()) if name.contains("size") or name.contains("scale") else _point()
		TYPE_TRANSFORM2D:
			return _pose()
		TYPE_RECT2:
			return Rect2(_point(), Vector2(_real(), _real()))
		TYPE_COLOR:
			return Color(_real(), rng.randf(), rng.randf(), 1.0) if rng.randf() < hostility else Color(rng.randf(), rng.randf(), rng.randf())
		TYPE_OBJECT:
			return _object(String(info.hint_string if String(info.hint_string) != "" and info.hint == PROPERTY_HINT_RESOURCE_TYPE else info.class_name))
		TYPE_RID: # never a freed object: Godot itself crashes on it (PhysicsServer2D too)
			return _pick([RID(), world.get_world_2d().space])
		TYPE_CALLABLE:
			return _pick([Callable(), _callback, func(_a: Variant = null, _b: Variant = null, _c: Variant = null) -> void: pass])
		TYPE_ARRAY:
			return _array(info)
		TYPE_DICTIONARY:
			return _settings()
		TYPE_PACKED_INT32_ARRAY:
			return PackedInt32Array(range(rng.randi() % 5).map(func(_i: int) -> int: return _integer(name)))
		TYPE_PACKED_FLOAT32_ARRAY:
			return PackedFloat32Array(range(rng.randi() % 5).map(func(_i: int) -> float: return _real()))
		TYPE_PACKED_FLOAT64_ARRAY:
			return PackedFloat64Array(range(rng.randi() % 5).map(func(_i: int) -> float: return _real()))
		TYPE_PACKED_VECTOR2_ARRAY:
			return PackedVector2Array(range(rng.randi() % 6).map(func(_i: int) -> Vector2: return _point()))
		TYPE_PACKED_COLOR_ARRAY:
			return PackedColorArray([Color.RED, Color.BLUE])
		TYPE_PACKED_STRING_ARRAY:
			return PackedStringArray(["default"])
	# A Variant: a node, a point, a freed node, anything.
	return _pick([null, _point(), _object("Node2D"), _freed(), _integer(name), "text", _pose()])


func _freed() -> Variant:
	var node := Node2D.new()
	node.free()
	return node


func _array(info: Dictionary) -> Variant:
	var hint := String(info.get("hint_string", ""))
	var element := hint.get_slice(":", hint.get_slice_count(":") - 1)
	var n := rng.randi() % 5
	if hint.begins_with("%d/" % TYPE_NODE_PATH): # with the node types it may point at
		element = "NodePath"
	if element != "" and (ClassDB.class_exists(element)):
		var typed := Array([], TYPE_OBJECT, element, null)
		for i in n:
			typed.append(_object(element))
		return typed
	match element:
		"Vector2":
			return Array(range(n).map(func(_i: int) -> Vector2: return _point()), TYPE_VECTOR2, "", null)
		"Transform2D":
			return Array(range(n).map(func(_i: int) -> Transform2D: return _pose()), TYPE_TRANSFORM2D, "", null)
		"float":
			return Array(range(n).map(func(_i: int) -> float: return _real()), TYPE_FLOAT, "", null)
		"NodePath":
			return Array(range(n).map(func(_i: int) -> NodePath: return NodePath(_pick(["", "../Target0", "nowhere", ".."]))), TYPE_NODE_PATH, "", null)
		"bool":
			return Array(range(n).map(func(_i: int) -> bool: return rng.randf() < 0.5), TYPE_BOOL, "", null)
		"int":
			return Array(range(n).map(func(_i: int) -> int: return _integer("")), TYPE_INT, "", null)
	return range(n).map(func(_i: int) -> Variant: return _pick([_pose(), _point(), _integer(""), null, _freed(), _object("Resource"), _object("Node2D")]))


## A dictionary of settings for apply_settings, spawn_pattern_list and friends.
func _settings() -> Dictionary:
	var out := {}
	var properties: Array = _api("BulletSpawner2D").properties
	for i in rng.randi() % 4:
		var p: Dictionary = _pick(properties)
		out[_pick([p.name, StringName(p.name), "no_such_knob"])] = _value(p) if rng.randf() < 0.9 else _pick([_point(), _freed(), null])
	return out


## User code handed to timers and collect hooks: acts inside the sweep.
func _callback(_a: Variant = null, _b: Variant = null, _c: Variant = null, _d: Variant = null) -> void:
	var it: Variant = _pick(nodes + fired)
	if is_instance_valid(it) and it != factory and rng.randf() < 0.15:
		it.queue_free()


# ---- The battle ----------------------------------------------------------------

func _build() -> void:
	world = add(Node2D.new())
	factory.name = "Factory"
	for i in 3:
		var target := make_graze_target(Vector2(150 + 150 * i, 250), GROUP)
		target.get_parent().remove_child(target)
		target.name = "Target%d" % i
		world.add_child(target)
		targets.append(target)
	targets.append(make_wall(Vector2(600, 200)))
	targets.append(make_area(Vector2(-200, 200)))
	for cls in ClassDB.get_class_list():
		if _is_plugin_class(cls) and ClassDB.is_parent_class(cls, "Resource") and ClassDB.can_instantiate(cls):
			resources[cls] = [ClassDB.instantiate(cls), ClassDB.instantiate(cls)]
	for n in 2:
		var d := H.make_volley_data(6, 220.0, 3.0)
		d.collision_mask = 5
		resources["BulletVolleyData2D"].append(d)
		resources["BulletVolleyData2D"].append(d) # the usable ones twice
	_restock()


## The nodes of the battle: whatever is gone comes back.
func _restock() -> void:
	if signals_left < 0:
		_listen(factory)
	signals_left = 4
	nodes = nodes.filter(func(n: Variant) -> bool: return is_instance_valid(n) and not n.is_queued_for_deletion())
	var have := nodes.map(func(n: Node) -> String: return n.get_class())
	if not factory in nodes:
		nodes.append(factory)
	for cls: String in ["BulletSpawner2D", "BulletSpawner2D", "LaserSpawner2D", "BulletFormation2D", "BulletZone2D", "BulletTurret2D", "BulletHurtbox2D",
			"BulletActor2D", "BulletPlayer2D", "BulletWave2D", "BulletHealthBar"]:
		var at := have.find(cls)
		if at >= 0:
			have[at] = "" # taken
			continue
		var node: CanvasItem = ClassDB.instantiate(cls)
		node.name = "Storm" + cls.trim_prefix("Bullet").trim_suffix("2D")
		node.position = Vector2(rng.randf_range(0, 500), rng.randf_range(0, 400))
		if node is PatternSpawner2D:
			node.shoot_interval_sec = 0.2
			node.helper_bullets_amount = 6
			node.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
			if node is BulletSpawner2D:
				node.spawn_data = resources["BulletVolleyData2D"].back()
				node.volley_fired.connect(_seen)
			else:
				node.laser_data = resources["LaserData2D"][0]
				node.laser_fired.connect(_seen)
		if node is BulletActor2D:
			var state := ActorState2D.new()
			state.move = ActorState2D.MOVE_CHASE
			node.add_child(state)
			node.target_group = GROUP
			nodes.append(state)
		if node is BulletWave2D:
			for i in 2:
				var child := BulletActor2D.new()
				child.name = "Actor%d" % i
				node.add_child(child)
			node.sends = BulletWave2D.SENDS_AT_RANDOM
			node.reuse_characters = true
			node.max_pooled_characters = 2
			node.seed = rng.seed
			node.weights = { "Actor0": 2, "Actor1": 1 }
		_listen(node)
		_add_to_battle(node)
		nodes.append(node)


func _add_to_battle(node: CanvasItem) -> void:
	if node is BulletHurtbox2D:
		# DEATH_FREE_BODY frees the parent. Give it a disposable one.
		var body := Node2D.new()
		world.add_child(body)
		body.add_child(node)
	else:
		world.add_child(node)


func _seen(what: Object, _pattern: Variant = null) -> void:
	if not what in fired:
		fired.append(what)
		_listen(what)


## Every plugin signal of `emitter` may answer with a random call of its own.
func _listen(emitter: Object) -> void:
	var cls := emitter.get_class()
	while _is_plugin_class(cls):
		for s: Dictionary in ClassDB.class_get_signal_list(cls, true):
			emitter.connect(s.name, _heard.unbind(s.args.size()) if s.args.size() > 0 else _heard, CONNECT_REFERENCE_COUNTED)
		cls = ClassDB.get_parent_class(cls)


func _heard() -> void:
	if signals_left <= 0 or resources.is_empty() or rng.randf() > 0.1:
		return
	signals_left -= 1
	_note("(inside a signal)")
	_act()


# ---- The storm -----------------------------------------------------------------

func _subject() -> Object:
	var roll := rng.randf()
	if roll < 0.45:
		return _pick(nodes.filter(is_instance_valid))
	if roll < 0.75 and not fired.is_empty():
		return _pick(fired.slice(-12).filter(is_instance_valid))
	return _pick(_pick(resources.values().filter(func(list: Array) -> bool: return not list.is_empty())))


func _act() -> void:
	var it := _subject()
	if it == null:
		return
	if it is Node and it != factory and rng.randf() < 0.06:
		_move_about(it)
		return
	if it is BulletWave2D and rng.randf() < 0.25:
		var weight: float = _pick([0.0, 0.5, 1e308, NAN, -INF])
		var key: StringName = _pick([&"Actor0", &"Actor1"])
		_note("wave.weights[%s] = %s" % [key, weight])
		it.weights[key] = weight # in-place, even from a signal
		return
	var api := _api(it.get_class())
	if rng.randf() < 0.6 and not api.properties.is_empty():
		var p: Dictionary = _pick(api.properties)
		var value: Variant = _value(p)
		_note("%s.%s = %s" % [it, p.name, _text(value)])
		it.set(p.name, value)
	elif not api.methods.is_empty():
		var m: Dictionary = _pick(api.methods)
		var args: Array = m.args.map(func(a: Dictionary) -> Variant: return _value(a))
		if not m.default_args.is_empty() and rng.randf() < 0.4:
			args.resize(args.size() - m.default_args.size())
		_note("%s.%s(%s)" % [it, m.name, ", ".join(args.map(_text))])
		var result: Variant = it.callv(m.name, args)
		if is_instance_valid(result) and (result is BulletVolley2D or result is LaserVolley2D):
			_seen(result)
	calls += 1


## What a game does to any node.
func _move_about(node: Node) -> void:
	_note("%s: about" % node)
	if not node is CanvasItem: # a state
		node.process_mode = _pick([Node.PROCESS_MODE_INHERIT, Node.PROCESS_MODE_DISABLED])
		return
	match rng.randi() % 5:
		0:
			node.visible = not node.visible
		1:
			node.queue_free()
		2:
			if node in nodes:
				var parent := node.get_parent()
				parent.remove_child(node)
				parent.add_child(node)
		3:
			node.position = Vector2(rng.randf_range(-100, 600), rng.randf_range(-100, 500))
		4:
			node.process_mode = _pick([Node.PROCESS_MODE_INHERIT, Node.PROCESS_MODE_INHERIT, Node.PROCESS_MODE_DISABLED])


func _text(value: Variant) -> String:
	if typeof(value) == TYPE_OBJECT and not is_instance_valid(value):
		return "<freed>"
	return str(value).left(120)


func _note(what: String) -> void:
	recent.append(what)
	if recent.size() > 12:
		recent.pop_front()
	if log_file != null:
		log_file.store_line("%d ms  %s" % [Time.get_ticks_msec(), what])
		log_file.flush()


# ---- What must hold ------------------------------------------------------------

func _problems() -> Array:
	var out := []
	for err in get_errors():
		if err.handled:
			continue
		err.handled = true
		if String(err.code).contains("slot >= slot_max"):
			continue # Godot's own word for a made-up instance id
		if not err.is_push_error() and not err.is_push_warning():
			out.append("not the plugin's own words: %s %s (%s:%s)" % [err.code, err.rationale, err.file, err.line])
	if not is_instance_valid(factory):
		return out + ["the factory is gone"]
	var books: Dictionary = factory.debug_assert_no_dangling()
	if not books["ok"]:
		out.append("books: %s" % books["error"])
	fired = fired.filter(func(f: Variant) -> bool: return is_instance_valid(f)).slice(-40)
	for v: Object in fired:
		if v is BulletVolley2D and v.debug_get_life_state() == "active":
			for i: int in v.get_amount_bullets():
				if v.is_bullet_status_enabled(i) and not (v.get_bullet_transform(i).is_finite() and v.get_bullet_velocity(i).is_finite() and v.get_bullet_drawn_transform(i).is_finite()):
					out.append("bullet %d of %s is nowhere" % [i, v])
					break
	out.append_array(render_data_problems(factory, INF).slice(0, 3))
	return out


func test_a_hurtbox_can_die_without_taking_the_battle_with_it() -> void:
	world = add(Node2D.new())
	var box := BulletHurtbox2D.new()
	_add_to_battle(box)
	box.health = 0.0
	await idle(1)
	assert_false(is_instance_valid(box))
	assert_true(is_instance_valid(world), "the battle must survive a death")


func test_teardown_releases_an_explosion_that_gives_its_own_status() -> void:
	var blast := BulletExplosion2D.new()
	var status := BulletStatus2D.new()
	blast.statuses = [status]
	status.end_explosion = blast
	resources = {"BulletExplosion2D": [blast], "BulletStatus2D": [status]}
	var ref: WeakRef = weakref(blast)
	_untie_resources()
	resources = {}
	blast = null
	status = null
	assert_null(ref.get_ref())


## Fragments that explode like what threw them, and bullets that shatter into
## their own kind: circles of the user's making, which Godot never frees.
func test_teardown_releases_circles_over_several_resources() -> void:
	var blast := BulletExplosion2D.new()
	var data := BulletVolleyData2D.new()
	blast.fragments = data
	data.explosion = blast
	var status := BulletStatus2D.new()
	var chain := BulletSplitData2D.new()
	var stage := BulletSplitStage2D.new()
	var child := BulletVolleyData2D.new()
	child.hit_statuses = [status]
	status.bullet_split = chain
	chain.stages = [stage]
	stage.child_data = child
	var refs := [blast, data, status, chain, stage, child].map(func(r: Resource) -> WeakRef: return weakref(r))
	resources = {"All": [blast, data, status, chain, stage, child]}
	_untie_resources()
	resources = {}
	blast = null
	data = null
	status = null
	chain = null
	stage = null
	child = null
	assert_eq(refs.map(func(r: WeakRef) -> bool: return r.get_ref() == null), [true, true, true, true, true, true])
	expect_no_errors("a teardown is quiet")


func test_no_call_breaks_a_running_battle(storm_seed: int = use_parameters(_seeds())) -> void:
	H.audio_used = true
	rng.seed = storm_seed
	seed(storm_seed)
	factory.debug_seed_cosmetic_rng(storm_seed)
	hostility = [0.0, 0.05, 0.2, 0.5][storm_seed % 4]
	if OS.get_environment("STORM_LOG") != "":
		log_file = FileAccess.open(OS.get_environment("STORM_LOG"), FileAccess.WRITE)
		log_file.store_line("seed %d" % storm_seed)
	_build()
	await idle(1)
	var problems: Array = []
	for step in maxi(int(OS.get_environment("STORM_STEPS")), STEPS):
		var from := work_msec()
		for k in rng.randi_range(1, 6):
			_act()
		await physics(rng.randi_range(1, 3))
		await idle(1)
		_restock()
		if factory.get_active_bullet_count() > 5000: # work without end is what the calls asked for: a game would clear the screen
			factory.clear_active_bullets()
		if factory.get_active_laser_count() > 60:
			factory.clear_active_lasers()
		await idle(1) # what the handlers of these calls queued for deletion is gone
		problems = _problems()
		if work_msec() - from > time_budget_ms(STEP_BUDGET_MS):
			problems.append("the step took %d ms: %s" % [work_msec() - from, factory.get_frame_stats()])
		if not problems.is_empty():
			problems.push_front("seed %d step %d" % [storm_seed, step])
			for problem: String in problems:
				_note("PROBLEM " + problem)
			break
	signals_left = 0
	assert_eq("\n".join(problems), "", "after %d calls, the last ones:\n%s" % [calls, "\n".join(recent)])
	if problems.is_empty():
		assert_eq(await _as_good_as_new(), "", "seed %d: a plain volley after the storm" % storm_seed)
	log_file = null
	_untie_resources()
	resources = {}


## Resources that hold each other in a circle (custom data, a status ending in an
## explosion that gives it, fragments that explode the same way) are never freed,
## as with any Godot resource: the storm's own doing, not a leak of the plugin.
## Whatever the plugin itself still held would leak all the same.
func _untie_resources() -> void:
	for list: Array in resources.values():
		for res: Variant in list:
			if res is Resource:
				for p: Dictionary in res.get_property_list():
					if (p.name.ends_with("custom_data") and p.type != TYPE_BOOL) or (p.type == TYPE_NIL and p.usage & PROPERTY_USAGE_NIL_IS_VARIANT) or _holds_plugin_resources(p):
						res.set(p.name, [] if p.type == TYPE_ARRAY else null)


## A property for one resource of the plugin or an array of them.
func _holds_plugin_resources(p: Dictionary) -> bool:
	if p.type != TYPE_OBJECT and p.type != TYPE_ARRAY:
		return false
	var hint := String(p.hint_string)
	var cls := hint.get_slice(":", hint.get_slice_count(":") - 1)
	return _is_plugin_class(cls) and ClassDB.is_parent_class(cls, "Resource")


## Every setting back to its default and a full reset: a plain shot flies like in a fresh factory.
func _as_good_as_new() -> String:
	for node: Variant in nodes:
		if is_instance_valid(node) and node != factory:
			node.free()
	nodes = []
	fired = []
	for p: Dictionary in _api("BulletFactory2D").properties:
		factory.set(p.name, ClassDB.class_get_property_default_value(&"BulletFactory2D", p.name))
	factory.clear_time_scales_for_masks() # a reset keeps them (documented)
	factory.set_is_factory_processing_bullets(true)
	factory.process_mode = Node.PROCESS_MODE_INHERIT
	await idle(2)
	factory.reset()
	await idle(2)
	for err in get_errors():
		err.handled = true
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(6, 220.0, 3.0))
	if v == null:
		return "it did not spawn"
	var starts := origins(v)
	step_factory(10)
	for i in starts.size():
		var expected: Vector2 = starts[i] + Vector2(220.0, 0).rotated(v.get_bullet_direction(i).angle()) * (10.0 / 60.0)
		if v.get_bullet_transform(i).origin.distance_to(expected) > 0.01:
			return "bullet %d is at %s instead of %s" % [i, v.get_bullet_transform(i).origin, expected]
	v.clear_all_bullets()
	return ""
