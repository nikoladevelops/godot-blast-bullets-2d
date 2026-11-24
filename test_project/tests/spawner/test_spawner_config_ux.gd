extends BlastTest
## Misconfiguration UX + muzzle offset space:
## - spawn_position_offset_space GLOBAL (default, compat) vs LOCAL (turns
##   with the generator), and the preview draws the offset exactly where
##   the bullets spawn (spin included);
## - editor configuration warnings list every blocking misconfiguration;
## - an auto-firing misconfigured spawner reports ONCE, not every interval
##   (manual shoot_once calls always report), re-armed by a config change.
##
## get_setup_warnings() (the editor's warning icon) names every
## misconfiguration that would make shots fail or a feature silently do
## nothing - and is empty for a correctly wired spawner.

func _first_bullet(sp: BulletSpawner2D) -> Vector2:
	watch_signals(sp)
	assert_true(sp.shoot_once(), "shot fires")
	var v: BulletVolley2D = get_signal_parameters(sp, "volley_fired", get_signal_emit_count(sp, "volley_fired") - 1)[0]
	return v.get_bullet_transform(0).origin


func test_offset_space_global_vs_local() -> void:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.global_position = Vector2(100, 100)
	sp.rotation = PI / 2.0
	sp.spawn_position_offset = Vector2(20, 0)
	assert_eq(sp.spawn_position_offset_space, BulletSpawner2D.SPAWN_OFFSET_GLOBAL, "default stays GLOBAL (scene compatibility)")
	assert_almost_eq(_first_bullet(sp), Vector2(120, 100), Vector2(0.01, 0.01), "GLOBAL: world-space shift")
	sp.spawn_position_offset_space = BulletSpawner2D.SPAWN_OFFSET_LOCAL
	assert_almost_eq(_first_bullet(sp), Vector2(100, 120), Vector2(0.01, 0.01), "LOCAL: the muzzle turns with the spawner")
	@warning_ignore("int_as_enum_without_match") # deliberate invalid value: the API must reject it
	sp.spawn_position_offset_space = (5 as BulletSpawner2D.SpawnOffsetSpace)
	expect_error_sequence(["spawn_position_offset_space must be 0 (Global) or 1 (Local)"])
	assert_eq(sp.spawn_position_offset_space, BulletSpawner2D.SPAWN_OFFSET_LOCAL, "invalid space rejected")


## A spawner out of the tree shoots from its generator (still in it): a
## Local offset turns with that generator there too, like in the tree.
func test_a_detached_spawner_turns_its_local_offset_with_the_generator(cls: String = use_parameters(["BulletSpawner2D", "LaserSpawner2D"])) -> void:
	var gen: Node2D = add(Node2D.new())
	gen.position = Vector2(200, 100)
	gen.rotation = PI / 2.0
	var sp: PatternSpawner2D = ClassDB.instantiate(cls)
	sp.set_shooting_enabled(false)
	if sp is BulletSpawner2D:
		sp.spawn_data = H.make_volley_data(1, 0.0, 30.0)
	else:
		sp.laser_data = H.make_laser(0.0, 0.0, 5.0, 0.0)
	sp.pattern_source = PatternSpawner2D.PATTERN_FROM_SELF
	sp.helper_bullets_amount = 1
	sp.position = Vector2(900, 100)
	sp.spawn_position_offset = Vector2(50, 0)
	sp.spawn_position_offset_space = PatternSpawner2D.SPAWN_OFFSET_LOCAL
	add(sp)
	sp.set_transforms_generator(gen)
	sp.set_bullet_factory(factory)
	var muzzles := []
	var shots := []
	var on_shot := func(x, _n) -> void: shots.append(x)
	sp.connect("volley_fired" if sp is BulletSpawner2D else "laser_fired", on_shot)
	for detached in [false, true]:
		if detached:
			sp.get_parent().remove_child(sp)
		assert_true(sp.shoot_once(), "fires (detached %s)" % detached)
		var shot: Object = shots[-1]
		muzzles.append(shot.get_bullet_transform(0).origin if shot is BulletVolley2D else shot.get_beam_start(0))
	assert_almost_eq(muzzles[0], Vector2(200, 150), Vector2(0.01, 0.01), "in the tree: the generator's frame")
	assert_almost_eq(muzzles[1], Vector2(200, 150), Vector2(0.01, 0.01), "detached: the same muzzle")
	sp.free()


func test_preview_draws_the_offset(space: int = use_parameters([0, 1])) -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	sp.position = Vector2(400, 300)
	sp.rotation = 0.7
	sp.spawn_position_offset = Vector2(30, -12)
	sp.spawn_position_offset_space = (space as BulletSpawner2D.SpawnOffsetSpace)
	sp.spin_enabled = true
	sp.spin_speed_deg_per_sec = 45.0
	await idle(12)
	var drawn := preview_drawn_transform(sp)
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	watch_signals(sp)
	assert_true(sp.shoot_once())
	var v: BulletVolley2D = get_signal_parameters(sp, "volley_fired", 0)[0]
	for i in dots.size():
		assert_almost_eq(drawn * dots[i], v.get_bullet_transform(i).origin, Vector2(0.05, 0.05), "space %d: dot %d drawn where bullet %d spawned" % [space, i, i])


func test_configuration_warnings() -> void:
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	add_in_own_world(sp) # no factory in its world to fall back on
	var w: PackedStringArray = sp.get_setup_warnings()
	assert_true(_has(w, "No BulletFactory2D in this world"), "missing factory listed")
	assert_true(_has(w, "No spawn_data"), "missing spawn data listed")
	sp.set_bullet_factory(factory)
	sp.set_spawn_data(H.make_volley_data(2))
	sp.movement_enabled = true
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
	w = sp.get_setup_warnings()
	assert_false(_has(w, "No BulletFactory2D"), "factory fixed")
	assert_false(_has(w, "No spawn_data"), "spawn data fixed")
	assert_true(_has(w, "movement_path is empty"), "movement without a path listed")
	assert_true(_has(w, "Aimed pattern needs helper_aimed_target"), "aimed without a target listed")
	var bare := H.make_volley_data(1)
	bare.sprite_frames = null
	sp.set_spawn_data(bare)
	assert_true(_has(sp.get_setup_warnings(), "bullets will be invisible"), "invisible bullets listed")
	await idle(1)
	expect_warning_sequence(["BulletSpawner2D: movement_path is not a Path2D with a non-empty curve in the tree; the spawner stays where it is."], "and the first frame that travels names the missing path")


func _has(w: PackedStringArray, needle: String) -> bool:
	for s in w:
		if s.contains(needle):
			return true
	return false


func test_auto_fire_reports_a_misconfiguration_once() -> void:
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.shoot_interval_sec = 0.05
	add(sp)
	sp.set_bullet_factory(factory)
	sp.set_shooting_enabled(true) # no spawn_data: every interval fails
	await idle(30) # ~10 attempts
	assert_eq(expect_errors_containing("shoot_once: no spawn_data assigned", 1, "", true), 1, "auto-fire: one report, not one per interval") # lint: at-least the count is asserted exactly by assert_eq
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING # a real configuration change: re-armed
	await idle(10)
	expect_errors_containing("shoot_once: no spawn_data assigned", 1, "re-armed after a config change")
	sp.set_shooting_enabled(false)
	sp.shoot_once()
	sp.shoot_once()
	expect_errors_containing("shoot_once: no spawn_data assigned", 2, "manual calls always report")


## A rejected or no-op config write is not a configuration change: it must not
## reset the auto-fire error latch and re-fire the same misconfiguration.
func test_a_rejected_write_does_not_rearm_the_auto_fire_error() -> void:
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.shoot_interval_sec = 0.05
	add(sp)
	sp.set_bullet_factory(factory)
	sp.set_shooting_enabled(true) # no spawn_data: every interval fails
	await idle(30)
	expect_errors_containing("shoot_once: no spawn_data assigned", 1, "one report, latched")
	@warning_ignore("int_as_enum_without_match") # deliberate invalid value: the API must reject it
	sp.set_pattern_source(99 as BulletSpawner2D.PatternSource) # rejected: not a config change
	sp.set_movement_enabled(sp.get_movement_enabled()) # no-op: not a config change
	expect_errors_containing("invalid pattern_source", 1, "the rejection reports")
	await idle(20)
	expect_errors_containing("shoot_once: no spawn_data assigned", 0, "rejected/no-op writes keep the latch")
	sp.set_shooting_enabled(false)


## A no-op feature switch is not a configuration change either: it must not
## reset the auto-fire error latch.
func test_a_noop_feature_switch_does_not_rearm_the_auto_fire_error() -> void:
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.shoot_interval_sec = 0.05
	add(sp)
	sp.set_bullet_factory(factory)
	sp.set_shooting_enabled(true) # no spawn_data: every interval fails
	await idle(30)
	expect_errors_containing("shoot_once: no spawn_data assigned", 1, "one report, latched")
	sp.set_graze_enabled(sp.get_graze_enabled()) # no-op (false -> false)
	sp.set_sound_enabled(sp.get_sound_enabled()) # no-op
	await idle(20)
	expect_errors_containing("shoot_once: no spawn_data assigned", 0, "no-op switches keep the latch")
	sp.set_shooting_enabled(false)


## Every stored property written back with its own value keeps the latch:
## a script that writes its whole config every frame must not re-arm the
## auto-fire report each frame (ClassDB-driven: new setters are covered).
func test_every_same_value_write_keeps_the_auto_fire_latch(kind: String = use_parameters(["BulletSpawner2D", "LaserSpawner2D"])) -> void:
	var text := "no spawn_data assigned" if kind == "BulletSpawner2D" else "no laser_data assigned"
	var sp: PatternSpawner2D = ClassDB.instantiate(kind)
	sp.set_shooting_enabled(false)
	sp.shoot_interval_sec = 0.05 # 3 frames
	add(sp)
	sp.set_bullet_factory(factory)
	sp.set_shooting_enabled(true) # no data: every interval fails
	await idle(10)
	expect_errors_containing(text, 1, "one report, latched")
	var rearmed: Array = []
	for prop in sp.get_property_list():
		if not (prop.usage & PROPERTY_USAGE_STORAGE) or prop.name in ["script", "owner"]:
			continue
		if prop.type == TYPE_ARRAY:
			continue # an Array write always counts: a script may have edited it in place
		if not ClassDB.class_has_method(kind, "set_" + prop.name) and not prop.name in ["process_mode"]:
			continue
		sp.set(prop.name, sp.get(prop.name))
		await idle(4) # longer than one interval
		var seen := 0
		for err in get_errors():
			if not err.handled and err.contains_text(text):
				err.handled = true
				seen += 1
		if seen > 0:
			rearmed.append(prop.name)
	assert_eq(", ".join(rearmed), "", "same-value writes that re-armed the report")
	expect_no_errors()
	sp.set_shooting_enabled(false)


## A real change of any pattern knob re-arms the auto-fire report (the
## table-driven helper_* setters once only refreshed the pattern).
func test_every_pattern_knob_change_rearms_the_auto_fire_latch() -> void:
	var sp: PatternSpawner2D = ClassDB.instantiate("BulletSpawner2D")
	sp.set_shooting_enabled(false)
	sp.shoot_interval_sec = 0.05
	add(sp)
	sp.set_bullet_factory(factory)
	sp.set_shooting_enabled(true)
	await idle(10)
	expect_errors_containing("no spawn_data assigned", 1, "one report, latched")
	var silent: Array = []
	for prop in sp.get_property_list():
		var name := str(prop.name)
		if not name.begins_with("helper_") or not (prop.usage & PROPERTY_USAGE_STORAGE):
			continue
		var value: Variant = sp.get(name)
		match typeof(value):
			TYPE_FLOAT:
				sp.set(name, value + 0.5 if value < 1.0 else value - 0.5)
			TYPE_INT:
				sp.set(name, value + 1 if value < 2 else value - 1)
			TYPE_BOOL:
				sp.set(name, not value)
			_:
				continue
		for err in get_errors(): # a knob that refused the nudge is not a change
			if not err.handled and err.contains_text("keeping the old value"):
				err.handled = true
		if sp.get(name) == value:
			continue
		await idle(4)
		var seen := 0
		for err in get_errors():
			if not err.handled and err.contains_text("no spawn_data assigned"):
				err.handled = true
				seen += 1
		if seen == 0:
			silent.append(name)
	assert_eq(", ".join(silent), "", "knob changes that kept the stale latch")
	for err in get_errors():
		err.handled = true # warnings of odd knob values are not the subject
	sp.set_shooting_enabled(false)


## A real transforms_generator change re-arms the auto-fire report; writing
## the same generator back keeps the latch (the documented policy).
func test_a_transforms_generator_change_rearms_the_auto_fire_error() -> void:
	var sp := make_spawner(H.make_volley_data(4), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	sp.shoot_interval_sec = 0.05
	sp.set_spawn_data(null) # every shot fails: "no spawn_data assigned"
	var a := Node2D.new()
	add(a)
	var b := Node2D.new()
	add(b)
	sp.set_transforms_generator(a)
	sp.set_shooting_enabled(true)
	await idle(30)
	expect_errors_containing("shoot_once: no spawn_data assigned", 1, "one report, latched")
	sp.set_transforms_generator(a) # same generator: keeps the latch
	await idle(10)
	expect_errors_containing("shoot_once: no spawn_data assigned", 0, "a same-value write keeps it")
	sp.set_transforms_generator(b) # a real config change
	await idle(20)
	expect_errors_containing("shoot_once: no spawn_data assigned", 1, "re-armed after a real change")
	sp.set_shooting_enabled(false)


## The node setters (Variant in, Object out) store no property of their own,
## so the stored sweep above never reaches them: the same node written back
## keeps the latch, a different node re-arms it (ClassDB-driven).
func test_every_node_setter_keeps_the_latch_on_the_same_node(kind: String = use_parameters(["BulletSpawner2D", "LaserSpawner2D"])) -> void:
	var text := "no spawn_data assigned" if kind == "BulletSpawner2D" else "no laser_data assigned"
	var setters: Array = []
	for cls in ["PatternSpawner2D", kind]:
		for m in ClassDB.class_get_method_list(cls, true):
			var getter: String = "get_" + str(m.name).substr(4)
			if str(m.name).begins_with("set_") and m.args.size() == 1 and m.args[0].type == TYPE_NIL and ClassDB.class_has_method(kind, getter):
				setters.append(str(m.name).substr(4))
	assert_true(setters.has("bullet_factory") and setters.has("helper_aimed_target"), "the walk finds the node setters: %s" % [setters])
	var rearmed: Array = []
	for prop in setters:
		var path := Path2D.new() # a Node2D and a Path2D: valid for every node setter but the factory
		path.curve = Curve2D.new()
		add(path)
		var sp: PatternSpawner2D = ClassDB.instantiate(kind)
		sp.set_shooting_enabled(false)
		sp.shoot_interval_sec = 0.05 # 3 frames
		add(sp)
		sp.set_bullet_factory(factory)
		if prop != "bullet_factory":
			sp.call("set_" + prop, path)
		sp.set_shooting_enabled(true) # no data: every interval fails
		await idle(10)
		expect_errors_containing(text, 1, "%s: one report, latched" % prop)
		sp.call("set_" + prop, sp.call("get_" + prop))
		await idle(4) # longer than one interval
		var seen := 0
		for err in get_errors():
			if not err.handled and err.contains_text(text):
				err.handled = true
				seen += 1
		if seen > 0:
			rearmed.append(prop)
		sp.set_shooting_enabled(false)
	assert_eq(", ".join(rearmed), "", "same-node writes that re-armed the report")


## A real node change still re-arms, also a null written over a path that
## resolves to nothing (both sides null, but the stored path changes).
func test_a_real_node_change_rearms_the_auto_fire_error(prop: String = use_parameters(["helper_aimed_target", "helper_path2d_node", "transforms_generator", "bullet_factory"])) -> void:
	const TEXT := "shoot_once: no spawn_data assigned"
	var path_setter := {"helper_aimed_target": "set_helper_aimed_target_path", "helper_path2d_node": "set_helper_path2d_path", "transforms_generator": "set_transforms_generator_path"}
	var sp := make_spawner()
	sp.shoot_interval_sec = 0.05 # 3 frames
	sp.set_spawn_data(null) # every shot fails
	var a := Path2D.new() # a Node2D and a Path2D: valid for every node setter but the factory
	a.curve = Curve2D.new()
	add(a)
	var b := Path2D.new()
	b.curve = Curve2D.new()
	add(b)
	var other: Node = b
	if prop == "bullet_factory":
		other = BulletFactory2D.new()
		add(other)
	else:
		sp.call("set_" + prop, a)
	sp.set_shooting_enabled(true)
	await idle(10)
	expect_errors_containing(TEXT, 1, "one report, latched")
	sp.call("set_" + prop, other)
	await idle(4) # longer than one interval
	expect_errors_containing(TEXT, 1, "a different node re-arms")
	if path_setter.has(prop):
		assert_true(ClassDB.class_has_method("BulletSpawner2D", path_setter[prop]), "path setter bound")
		sp.call(path_setter[prop], NodePath("missing"))
		await idle(4)
		expect_errors_containing(TEXT, 1, "a new path re-arms")
		assert_null(sp.call("get_" + prop), "the path resolves to nothing")
		sp.call("set_" + prop, null)
		await idle(4)
		expect_errors_containing(TEXT, 1, "null over an unresolved path clears the path: a change")
		assert_eq(sp.call(path_setter[prop].replace("set_", "get_")), NodePath(), "the path is gone")
	sp.set_shooting_enabled(false)


func _has_1(sp: BulletSpawner2D, text: String) -> bool:
	return Array(sp.get_setup_warnings()).any(func(w): return text in str(w))


func test_wired_spawner_has_no_warnings() -> void:
	var sp := make_spawner()
	assert_eq(Array(sp.get_setup_warnings()), [], "nothing to fix")


func test_each_misconfiguration_is_named() -> void:
	var sp := make_spawner()
	var wrong := Node2D.new()
	add(wrong)
	sp.set_bullet_factory(null)
	move_to_own_world(sp) # no factory in its world to fall back on
	assert_true(_has_1(sp, "No BulletFactory2D in this world"), "missing factory")
	sp.set_bullet_factory(factory)
	sp.set_spawn_data(null)
	assert_true(_has_1(sp, "No spawn_data"), "missing spawn data")
	var invisible := BulletVolleyData2D.new()
	sp.set_spawn_data(invisible)
	assert_true(_has_1(sp, "bullets will be invisible"), "spawn data without art")
	sp.set_spawn_data(H.make_volley_data(2))
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
	assert_true(_has_1(sp, "Aimed pattern needs helper_aimed_target"), "aimed without a target")
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR
	assert_true(_has_1(sp, "Corridor pattern aims at helper_aimed_target"), "corridor without a target")
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_PATH2D
	assert_true(_has_1(sp, "Path2D pattern needs helper_path2d_path"), "path pattern without a path")
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM
	assert_true(_has_1(sp, "Custom pattern has no helper_custom_transforms"), "empty custom pattern")
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	sp.movement_enabled = true
	assert_true(_has_1(sp, "movement_path is empty"), "movement without a path")
	sp.movement_enabled = false
	sp.set_orbiting_enabled(true)
	assert_true(_has_1(sp, "orbiting_enabled needs homing_enabled"), "orbiting without homing")
	sp.set_orbiting_enabled(false)
	assert_eq(Array(sp.get_setup_warnings()), [], "clean again")


## A shot the FACTORY refuses (a singular transform, more bullets than the
## pattern limit) is a misconfiguration like any other: while auto firing it is
## reported once (the factory's own words), every shot still reports
## volley_skipped, and manual shots always report. It printed once per shot.
const _REFUSED_SHOTS := ["bullet_zero_pattern_scale", "bullet_zero_transforms_scale", "bullet_over_limit", "laser_zero_pattern_scale", "laser_over_limit"]


func test_auto_fire_reports_a_factory_refusal_once(case: String = use_parameters(_REFUSED_SHOTS)) -> void:
	var laser := case.begins_with("laser")
	var over_limit := case.ends_with("over_limit")
	var sp: PatternSpawner2D = (LaserSpawner2D.new() as PatternSpawner2D) if laser else (BulletSpawner2D.new() as PatternSpawner2D)
	if laser:
		sp.set("laser_data", LaserData2D.new())
	else:
		sp.set("spawn_data", H.make_volley_data(1, 0.0, 100.0))
	sp.set_shooting_enabled(false)
	sp.shoot_interval_sec = 0.05
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_CHILDREN
	for i in (9 if over_limit else 2):
		var marker := Marker2D.new()
		marker.position = Vector2(12 * i, 0)
		sp.add_child(marker)
	add(sp)
	sp.set_bullet_factory(factory)
	if over_limit:
		BulletPatterns2D.set_max_bullets_per_pattern(8)
	elif case.contains("pattern_scale"):
		sp.pattern_scale = 0.0
	else:
		sp.transforms_scale = 0.0
	var text := ""
	match case:
		"bullet_zero_pattern_scale", "bullet_zero_transforms_scale":
			text = "Error in spawn_volley: transforms[0] has zero or singular scale. Nothing was spawned."
		"bullet_over_limit":
			text = "spawn_volley: a volley holds at most 8 bullets (got 9). Raise blastbullets2d/patterns/max_bullets_per_pattern (BulletPatterns2D.max_bullets_per_pattern) for more. Nothing was spawned."
		"laser_zero_pattern_scale":
			text = "LaserSpawner2D::shoot_once: every transform must be finite and invertible, nothing fired."
		"laser_over_limit":
			text = "LaserSpawner2D::shoot_once: 9 beams is more than BulletPatterns2D.max_bullets_per_pattern (8), nothing fired."
	watch_signals(sp)
	sp.set_shooting_enabled(true)
	await idle(30) # ~10 refused attempts
	expect_error_sequence([text])
	assert_gt(get_signal_emit_count(sp, "volley_skipped"), 3, "every refused shot still reports volley_skipped")
	assert_eq(get_signal_parameters(sp, "volley_skipped"), [&"factory_refused"], "the reason is unchanged")
	sp.set_shooting_enabled(false)
	sp.shoot_once()
	sp.shoot_once()
	expect_error_sequence([text, text])


## Replacing an armed split chain: a volley holds the shared config's Ref, so
## the member drop leaves the probe alive and the LAST reference drops inside
## apply_split_config's own replacement. Its NOTIFICATION_PREDELETE may free
## the spawner; every later read of `this` (in the apply and in the setter
## after it) must be guarded (ASan: heap-use-after-free otherwise).
func test_an_armed_split_predelede_freeing_the_spawner_mid_setter_is_survived() -> void:
	var chain := BulletSplitData2D.new()
	var stage := BulletSplitStage2D.new()
	stage.count = 2
	chain.stages = [stage]
	var sp := make_spawner(H.make_volley_data(1, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.split_enabled = true
	sp.split_data = chain
	var got: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fires")
	assert_eq(got.size(), 1, "the volley armed the shared config")
	var probe := FreeSpawnerOnPredeleteSplit2D.new()
	sp.split_data = probe
	probe = null
	FreeSpawnerOnPredeleteSplit2D.fired = 0
	FreeSpawnerOnPredeleteSplit2D.victim = sp
	check_factory_after = false
	sp.split_data = null
	assert_gt(FreeSpawnerOnPredeleteSplit2D.fired, 0, "the last Ref dropped inside apply_split_config")
	assert_false(is_instance_valid(sp), "the PREDELETE handler freed the spawner")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_not_null(quick_volley(2), "the factory still spawns")


## A feature switched on with nothing to run (a spawner built in code has no
## editor warning triangle) warns once at the shot, per misconfiguration:
## later shots stay quiet, a fix then the same mistake again warns again.
const _HALF_CONFIGURED := [
	["BulletSpawner2D", "graze", "graze_enabled is on but graze_zones is empty: no bullet of this spawner can be grazed. Add a GrazeZone2D."],
	["LaserSpawner2D", "graze", "graze_enabled is on but graze_zones is empty: no laser of this spawner can be grazed. Add a GrazeZone2D."],
	["BulletSpawner2D", "clash", "clash_enabled is on but clash is empty: no bullet of this spawner clashes. Assign a BulletClash2D."],
	["LaserSpawner2D", "clash", "clash_enabled is on but clash is empty: no laser of this spawner clashes. Assign a BulletClash2D."],
	["BulletSpawner2D", "split", "split_enabled is on but split_data is empty: nothing splits. Assign a BulletSplitData2D."],
	["BulletSpawner2D", "split_stages", "split_data has no stages: nothing splits. Add a BulletSplitStage2D per generation."],
	["BulletSpawner2D", "emitter", "emitter_enabled is on but emitter_spawner_path is empty: the bullets have no pattern to fire. Point it at a BulletSpawner2D (or LaserSpawner2D) with its shooting off."],
]


func _half_configure(sp: PatternSpawner2D, feature: String, broken: bool) -> void:
	match feature:
		"graze":
			sp.graze_node_group = &"half_targets"
			sp.graze_zones = [] if broken else [H.make_graze_zone()]
			sp.graze_enabled = true
		"clash":
			sp.clash = null if broken else BulletClash2D.new()
			sp.clash_enabled = true
		"split":
			var full := BulletSplitData2D.new()
			full.stages = [BulletSplitStage2D.new()]
			sp.split_data = null if broken else full
			sp.split_enabled = true
		"split_stages":
			var data := BulletSplitData2D.new()
			if not broken:
				data.stages = [BulletSplitStage2D.new()]
			sp.split_data = data
			sp.split_enabled = true
		"emitter":
			sp.emitter_spawner_path = NodePath() if broken else sp.get_path_to(sp.get_meta(&"tpl"))
			sp.emitter_enabled = true


func test_a_half_configured_feature_warns_once_at_the_shot(row: Array = use_parameters(_HALF_CONFIGURED)) -> void:
	var sp: PatternSpawner2D = ClassDB.instantiate(row[0])
	sp.set_shooting_enabled(false)
	if sp is BulletSpawner2D:
		sp.spawn_data = H.make_volley_data(1, 0.0, 30.0)
	else:
		sp.laser_data = H.make_laser(0.0, 0.0, 5.0, 0.0)
	sp.helper_bullets_amount = 1
	add(sp)
	handle_events(sp)
	var tpl := make_spawner(H.make_volley_data(1, 0.0, 1.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.set_meta(&"tpl", tpl)
	_half_configure(sp, row[1], true)
	assert_true(sp.shoot_once(), "a half-configured feature never blocks the shot")
	expect_warning_sequence([row[0] + ": " + row[2]])
	assert_true(sp.shoot_once(), "fires again")
	expect_warning_sequence([]) # the same mistake: said once
	_half_configure(sp, row[1], false)
	assert_true(sp.shoot_once(), "fixed")
	expect_warning_sequence([])
	_half_configure(sp, row[1], true)
	assert_true(sp.shoot_once(), "broken again")
	expect_warning_sequence([row[0] + ": " + row[2]])
	await idle(2)
