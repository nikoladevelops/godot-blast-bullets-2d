extends BlastTest
## BulletTurret2D's edges: handlers and property getters that free or change
## anything, a script on the turret, the inspector, refusals, a scene that saves
## and loads it, the preview, many turrets, what it keeps in memory.


func test_setters_refuse_bad_values_and_keep_the_old_one() -> void:
	var turret := make_turret()
	var refused := 0
	var swept := 0
	for p: Dictionary in turret.get_property_list():
		if not (p.usage & PROPERTY_USAGE_STORAGE and ClassDB.class_has_method(&"BulletTurret2D", "set_" + p.name, true)):
			continue
		swept += 1
		var before: Variant = turret.get(p.name)
		var bad: Array = {TYPE_FLOAT: [NAN, INF, -INF, 1e300, -1.0], TYPE_INT: [-5000], TYPE_COLOR: [Color(NAN, 0, 0)]}.get(p.type, [])
		for value: Variant in ([-1, 99] if p.hint == PROPERTY_HINT_ENUM else bad):
			turret.set(p.name, value)
			assert_eq(turret.get(p.name), before, "%s = %s" % [p.name, value])
			refused += 1
	assert_gt(swept, 20, "every property has its setter")
	expect_errors_containing("keeping the old value.", refused)
	turret.arc_degrees = 361.0
	turret.fire_angle_degrees = 181.0
	turret.wall_mask = 1 << 40
	expect_error_sequence([
		"BulletTurret2D: arc_degrees must be between 0 and 360 (360 = all around), keeping the old value.",
		"BulletTurret2D: fire_angle_degrees must be between 0 and 180, keeping the old value.",
		"BulletTurret2D: wall_mask must be between 0 and 4294967295 (0 = it sees through everything), keeping the old value.",
	])


func test_the_inspector_shows_what_the_modes_use() -> void:
	var turret := make_turret()
	var shown := func(names: Array) -> Array: return names.filter(func(n: String) -> bool: return is_editor_visible(turret, n))
	var names := ["target_group", "filter_group", "target_path", "pick", "pick_property", "keep_target", "lead_speed", "fire_angle_degrees"]
	assert_eq(shown.call(names), ["target_group", "filter_group", "pick", "keep_target", "fire_angle_degrees"])
	turret.pick = BulletTurret2D.PICK_HIGHEST_VALUE
	turret.lead_target = true
	turret.guns_need_target = false
	assert_eq(shown.call(names), ["target_group", "filter_group", "pick", "pick_property", "keep_target", "lead_speed"])
	turret.target_group = &""
	turret.min_range = 50.0
	turret.max_range = 20.0
	assert_eq(turret.get_setup_warnings().size(), 3)
	turret.target_source = BulletTurret2D.SOURCE_NODE_PATH
	assert_eq(shown.call(names), ["target_path", "lead_speed"])
	turret.target_source = BulletTurret2D.SOURCE_MOUSE
	turret.max_range = 0.0
	assert_eq(shown.call(names), ["lead_speed"])
	assert_eq(turret.get_setup_warnings().size(), 0)


func test_a_saved_scene_brings_every_setting_back() -> void:
	var turret := BulletTurret2D.new()
	var values := {
		"enabled": false, "target_source": 1, "target_group": &"creeps", "filter_group": &"flying", "target_path": ^"../Boss", "pick": 3, "pick_property": "health:x",
		"keep_target": false, "max_range": 190.0, "min_range": 12.0, "wall_mask": 4294967295, "search_interval_sec": 0.3, "turn_speed_degrees": 90.0,
		"arc_degrees": 120.0, "lead_target": true, "lead_speed": 400.0, "return_to_rest": true, "guns_need_target": false, "fire_angle_degrees": 3.0,
		"preview_enabled": false, "preview_z_index": 12,
	}
	for key: String in values:
		assert_true(key in turret, key)
		turret.set(key, values[key])
	var scene := PackedScene.new()
	assert_eq(scene.pack(turret), OK)
	turret.free()
	var back: BulletTurret2D = scene.instantiate()
	add(back)
	for key: String in values:
		assert_eq(back.get(key), values[key], key)


func test_the_preview_draws_range_and_arc_only_when_asked() -> void:
	var turret := make_turret(Vector2(40, 0), 100.0)
	assert_false(turret.debug_get_preview().visible, "nothing at runtime by default")
	turret.preview_during_runtime = true
	assert_eq([turret.debug_get_preview().visible, turret.debug_get_preview().points], [true, 65])
	turret.min_range = 20.0
	assert_eq(turret.debug_get_preview().points, 130)
	turret.arc_degrees = 90.0
	assert_eq(turret.debug_get_preview().points, 134, "and the two sides of the arc")
	assert_eq(turret.get_child_count(true), 0, "never a node")
	make_foe(Vector2(120, 30))
	await idle(2)
	var draws: int = turret.debug_get_preview().draws
	turret.turn_speed_degrees = 20.0
	draws = turret.debug_get_preview().draws
	await idle(20)
	assert_ne(turret.rotation, 0.0)
	assert_eq(turret.debug_get_preview().draws, draws, "turning draws nothing new")
	turret.position.y = 5.0
	await idle(2)
	assert_gt(turret.debug_get_preview().draws, draws)


func test_handlers_may_do_anything(what: String = use_parameters([
		"free turret", "free turret like release", "free target", "free gun", "free factory", "free factory like release", "off", "leave tree", "focus", "settings", "clear group"])) -> void:
	for sig: String in ["target_changed", "locked_on", "volley_fired"]:
		if not is_instance_valid(factory) or factory.is_queued_for_deletion():
			factory = BulletFactory2D.new()
			add(factory)
		var foe := make_foe(Vector2(100, 5))
		var other := make_foe(Vector2(-100, 5))
		var turret := make_turret()
		var gun := BulletSpawner2D.new()
		gun.spawn_data = H.make_volley_data(1, 100.0, 0.2)
		gun.shoot_interval_sec = 0.05
		turret.add_child(gun)
		var ran := [0]
		var once := _act.bind(what, turret, gun, foe)
		var act := func(_a: Variant = null, _b: Variant = null) -> void:
			ran[0] += 1
			if ran[0] == 1:
				once.call()
		(gun if sig == "volley_fired" else turret).connect(sig, act)
		await idle(20)
		assert_gt(ran[0], 0, "%s in %s" % [what, sig])
		for left: Variant in [turret, foe, other, gun]:
			if is_instance_valid(left):
				left.queue_free()
		await idle(2)


func _act(what: String, turret: BulletTurret2D, gun: BulletSpawner2D, foe: Node2D) -> void:
	match what:
		"free turret": turret.queue_free()
		"free turret like release": factory.debug_free_like_release(turret)
		"free target": foe.queue_free()
		"free gun": gun.queue_free()
		"free factory", "free factory like release":
			gun.shooting_enabled = false # it would say that it has no factory
			if what == "free factory":
				factory.queue_free()
			else:
				factory.debug_free_like_release(factory)
		"off": turret.enabled = false
		"leave tree": turret.get_parent().remove_child.call_deferred(turret)
		"focus": turret.focus(Vector2(5, 5))
		"settings":
			turret.target_source = BulletTurret2D.SOURCE_MOUSE
			turret.arc_degrees = 10.0
		"clear group": get_tree().call_group(&"foes", &"remove_from_group", &"foes")


## Reading the property a turret picks by runs a script's getter.
func test_a_getter_of_a_target_may_do_anything(what: String = use_parameters(["free turret", "free turret like release", "free target", "free others", "leave tree", "settings"])) -> void:
	var script := GDScript.new()
	script.source_code = "extends Node2D\nvar act := Callable()\nvar health := 5:\n\tget:\n\t\tif act.is_valid():\n\t\t\tact.call()\n\t\treturn health\n"
	assert_eq(script.reload(), OK)
	var foe := make_foe(Vector2(100, 5), script)
	var second := make_foe(Vector2(0, 100), script)
	var turret := make_turret()
	turret.pick = BulletTurret2D.PICK_LOWEST_VALUE
	turret.pick_property = "health"
	turret.keep_target = false
	turret.search_interval_sec = 0.0
	var ran := [0]
	var act := _act_in_getter.bind(what, turret, foe, second)
	foe.set("act", func() -> void:
		ran[0] += 1
		if ran[0] == 1:
			act.call())
	await idle(10)
	assert_gt(ran[0], 0)
	if what == "leave tree":
		turret.free()


func _act_in_getter(what: String, turret: BulletTurret2D, foe: Node2D, second: Node2D) -> void:
	match what:
		"free turret": turret.queue_free()
		"free turret like release": factory.debug_free_like_release(turret)
		"free target": foe.queue_free()
		"free others": second.free()
		"leave tree": turret.get_parent().remove_child(turret)
		"settings":
			turret.pick = BulletTurret2D.PICK_NEAREST
			turret.target_group = &"nobody"


func test_its_script_may_have_callbacks_of_its_own() -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletTurret2D\nvar frames := 0\nfunc _ready() -> void:\n\tpass\nfunc _process(_delta: float) -> void:\n\tframes += 1\nfunc _physics_process(_delta: float) -> void:\n\tpass\n"
	assert_eq(script.reload(), OK)
	var foe := make_foe(Vector2(0, 100))
	var turret: BulletTurret2D = script.new()
	turret.target_group = &"foes"
	turret.turn_speed_degrees = 0.0
	add(turret)
	await idle(5)
	assert_gte(int(turret.get("frames")), 4)
	assert_eq(turret.get_target(), foe)
	assert_almost_eq(turret.rotation, PI / 2, 0.001)
	turret.enabled = false
	await idle(5)
	assert_gte(int(turret.get("frames")), 8, "off, its script goes on")


func test_leaving_the_tree_drops_the_target_and_coming_back_finds_it_again() -> void:
	var foe := make_foe(Vector2(0, 100))
	var turret := make_turret()
	await idle(30)
	assert_true(turret.is_on_target())
	var parent := turret.get_parent()
	parent.remove_child(turret)
	assert_eq([turret.has_target(), turret.is_on_target()], [false, false])
	await idle(3)
	parent.add_child(turret)
	await idle(2)
	assert_eq(turret.get_target(), foe)


func test_warm_turrets_keep_nothing_and_grow_nothing() -> void:
	for i in 12:
		var turret := make_turret(Vector2(i * 40, 0), 500.0)
		turret.pick = i % 6 as BulletTurret2D.Pick
		turret.pick_property = "z_index"
		turret.lead_target = i % 2 == 0
		turret.wall_mask = 1 if i % 3 == 0 else 0
	var counts: Array = []
	for cycle in 8:
		var foes: Array = range(20).map(func(i: int) -> Node2D: return make_foe(Vector2(i * 30, 200)))
		await idle(20)
		foes.map(func(foe: Node2D) -> void: foe.free())
		await idle(10)
		counts.append(Performance.get_monitor(Performance.OBJECT_COUNT))
	assert_eq(counts[3], counts[7], "objects per cycle: %s" % [counts])


## 200 turrets that search every frame among 300 targets.
func test_many_turrets_stay_cheap() -> void:
	for i in 300:
		make_foe(Vector2(i % 20 * 50, i / 20 * 50))
	for i in 200:
		var turret := make_turret(Vector2(i % 20 * 50 + 25, i / 20 * 70), 150.0)
		turret.search_interval_sec = 0.0
		turret.keep_target = false
	await idle(3)
	var before := work_usec()
	await idle(20)
	var frame := (work_usec() - before) / 20.0 / 1000.0
	print("BENCH 200 turrets x 300 targets, searching every frame: %.2f ms" % frame)
	assert_lt(frame, time_budget_ms(16.0))
