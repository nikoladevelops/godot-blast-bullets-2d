extends BlastTest
## BulletFormation2D, its edges: when each signal fires and what its handlers
## may do (free anything, join, launch, reset, pause), the spawner's Formation
## group, the preview, the inspector, and a scene that saves and loads it.

const DT := 1.0 / 60.0


func _spawner(f: BulletFormation2D, amount := 4) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(1, 200.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, amount)
	sp.formation_path = sp.get_path_to(f)
	return sp


# ---- Signals ---------------------------------------------------------------


func test_signals_name_the_bullet_and_come_once() -> void:
	var f := make_formation(2)
	var log := []
	f.bullet_seated.connect(func(v: BulletVolley2D, i: int, slot: int, returned: bool) -> void:
		log.append(["seated", i, slot, returned, v.bullet_get_formation_phase(i) == BulletFormation2D.PHASE_SEATED]))
	f.bullet_launched.connect(func(v: BulletVolley2D, i: int, slot: int) -> void:
		log.append(["launched", i, slot, v.bullet_get_formation_phase(i) == BulletFormation2D.PHASE_LAUNCHED]))
	f.formation_filled.connect(func() -> void: log.append("filled"))
	f.formation_emptied.connect(func() -> void: log.append("emptied"))
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 200.0, 30.0))
	f.join(v)
	step_factory(60)
	assert_eq(log.size(), 3)
	assert_true(["seated", 0, 0, false, true] in log and ["seated", 1, 1, false, true] in log)
	assert_eq(log.back(), "filled", "after the bullet that filled it")
	log.clear()
	f.launch(1)
	assert_eq(log, [], "a launch from a script is announced with the next step")
	step_factory()
	assert_eq(log, [["launched", 0, 0, true]])
	f.launch()
	step_factory()
	assert_eq(log.slice(1), [["launched", 1, 1, true], "emptied"])
	step_factory(60)
	assert_eq(log.size(), 3, "nothing twice")


func test_a_bullet_gone_before_its_signal_is_not_announced() -> void:
	var f := make_formation(3)
	var v := seat_volley(f, 3)
	var heard := []
	f.bullet_launched.connect(func(volley: BulletVolley2D, i: int, _slot: int) -> void:
		heard.append(i)
		volley.clear_bullet(2))
	f.launch()
	step_factory()
	assert_eq(heard, [0, 1], "the first handler took bullet 2 out")
	assert_eq(v.get_active_bullet_count(), 2)


func test_a_bullet_woken_again_is_a_new_life_the_old_event_is_not_about() -> void:
	var f := make_formation(2)
	seat_volley(f, 2)
	var heard := []
	f.bullet_launched.connect(func(volley: BulletVolley2D, i: int, _slot: int) -> void:
		heard.append(i)
		volley.disable_bullet(1)
		volley.enable_bullet(1))
	f.launch()
	step_factory()
	assert_eq(heard, [0])


## Everything a handler may do, in every signal, the release way of freeing
## included. No error, no broken bullet, balanced books (after_each).
func test_handlers_may_do_anything(what: String = use_parameters([
		"free formation", "free formation like release", "free volley", "free factory", "reset later", "clear", "launch", "recall", "release", "leave", "join more", "pause", "settings", "spawn"])) -> void:
	for sig: String in ["bullet_seated", "bullet_launched", "formation_filled", "formation_emptied"]:
		if not is_instance_valid(factory) or factory.is_queued_for_deletion():
			return # "free factory" ran
		var f := make_formation(4)
		f.travel_speed = 3000.0
		var state := {"count": 0, "v": seat_volley(f, 2)}
		f.formation_filled.connect(handler_guard)
		var act := func(_a = null, _b = null, _c = null, _d = null) -> void:
			state.count += 1
			if state.count > 6 or not is_instance_valid(f):
				return
			var v: Variant = state.v # may be freed already
			match what:
				"free formation":
					f.queue_free()
				"free formation like release":
					BulletFactory2D.debug_free_like_release(f)
				"free volley":
					if is_instance_valid(v):
						v.queue_free()
				"free factory":
					factory.queue_free()
				"reset later":
					factory.reset_deferred()
				"clear":
					factory.clear_active_bullets()
				"launch":
					f.launch()
				"recall":
					f.recall()
				"release":
					f.release_all()
				"leave":
					if is_instance_valid(v) and v.get_formation() != null:
						v.leave_formation()
				"join more", "spawn":
					var w: BulletVolley2D = factory.spawn_volley(H.make_volley_data(3, 100.0, 5.0))
					if what == "join more":
						f.join(w)
				"pause":
					factory.set_is_factory_processing_bullets(false)
				"settings":
					f.slot_count = 2 + state.count
					f.layout = BulletFormation2D.LAYOUT_GRID
		f.connect(sig, act)
		var w: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 200.0, 30.0))
		f.join(w)
		for i in 40:
			if i == 30 and is_instance_valid(f):
				f.launch()
			await idle(1)
			if not is_instance_valid(factory):
				return
			factory.set_is_factory_processing_bullets(true)
		assert_gt(int(state.count), 0, "%s fired while its handler did: %s" % [sig, what])
		if is_instance_valid(f):
			f.queue_free()
		await idle(2)


func handler_guard() -> void:
	pass


func test_a_pause_holds_events_back_until_the_resume() -> void:
	var f := make_formation(1)
	seat_volley(f, 1)
	watch_signals(f)
	f.launch()
	factory.set_is_factory_processing_bullets(false)
	await idle(5)
	assert_signal_emit_count(f, "bullet_launched", 0)
	factory.set_is_factory_processing_bullets(true)
	await idle(2)
	assert_signal_emit_count(f, "bullet_launched", 1)


func test_a_factory_reset_empties_the_formation_and_it_fills_again() -> void:
	var f := make_formation(3)
	seat_volley(f, 3)
	factory.reset()
	assert_eq(f.get_member_count(), 0)
	step_factory(2)
	seat_volley(f, 3)
	assert_eq(f.get_seated_count(), 3)


# ---- The spawner's Formation group -----------------------------------------


func test_a_spawner_fills_the_free_slots_and_then_waits() -> void:
	var f := make_formation(6)
	var sp := _spawner(f, 4)
	watch_signals(sp)
	assert_true(sp.shoot_once())
	assert_eq(f.get_member_count(), 4)
	assert_true(sp.shoot_once())
	assert_eq(f.get_member_count(), 6)
	assert_eq(factory.get_active_bullet_count(), 6, "the second shot fired only the two that fit")
	assert_false(sp.shoot_once())
	assert_eq(get_signal_parameters(sp, "volley_skipped"), [&"formation_full"])
	step_factory(120)
	assert_eq(f.get_seated_count(), 6)
	assert_eq(sp.get_formation(), f)
	assert_eq(sp.get_volleys_fired(), 2, "a skipped shot is not counted")


func test_auto_fire_refills_a_shield() -> void:
	var f := make_formation(5)
	f.travel_speed = 2000.0
	var sp := _spawner(f, 1)
	sp.shoot_interval_sec = 0.05
	sp.shooting_enabled = true
	await idle(60)
	assert_eq(f.get_seated_count(), 5)
	f.launch(3)
	await idle(60)
	assert_eq(f.get_seated_count(), 5, "three left, three new ones came")


func test_fill_only_off_fires_the_whole_pattern() -> void:
	var f := make_formation(2)
	var sp := _spawner(f, 5)
	sp.formation_fill_only = false
	assert_true(sp.shoot_once())
	assert_eq([f.get_member_count(), factory.get_active_bullet_count()], [2, 5])
	assert_true(sp.shoot_once(), "a full formation stops nothing")
	f.when_full = BulletFormation2D.FULL_LAUNCH_OLDEST
	sp.formation_fill_only = true
	assert_true(sp.shoot_once(), "with Launch Oldest there is always room")
	assert_eq(factory.get_active_bullet_count(), 5 + 5 + 2, "for as many as there are slots")


func test_a_pre_shoot_handler_sees_the_members_already() -> void:
	var f := make_formation(3)
	var sp := _spawner(f, 3)
	var seen := []
	sp.pre_shoot.connect(func(v: BulletVolley2D, _n: int) -> void:
		seen.append(v.get_formation())
		v.leave_formation(0))
	sp.shoot_once()
	assert_eq(seen, [f])
	assert_eq(f.get_member_count(), 2, "and may take one out again")


func test_a_path_to_nothing_warns_once_and_fires_plain_bullets() -> void:
	var sp := make_spawner(H.make_volley_data(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.formation_path = ^"../Nowhere"
	assert_true(sp.shoot_once())
	assert_true(sp.shoot_once())
	expect_warning_sequence(["formation_path does not point at a BulletFormation2D: the bullets fly on their own."])
	assert_eq(factory.get_active_bullet_count(), 4)
	assert_true("\n".join(sp.get_setup_warnings()).contains("formation_path does not point at a BulletFormation2D"))


func test_homing_and_formation_work_together() -> void:
	var f := make_formation(3, Vector2.ZERO)
	var foe := make_graze_target(Vector2(700, 0), &"foes")
	var sp := _spawner(f, 3)
	sp.homing_enabled = true
	sp.homing_node_group = &"foes"
	sp.homing_smoothing = 10.0
	sp.shoot_once()
	step_factory(90)
	assert_eq(f.get_seated_count(), 3, "homing never pulls a held bullet out")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	f.launch()
	var closest := INF
	for i in 300:
		step_factory()
		closest = minf(closest, v.get_bullet_transform(0).origin.distance_to(foe.position))
	assert_lt(closest, 24.0, "launched, it hunts")


# ---- Settings, inspector, preview ------------------------------------------


func test_setters_refuse_bad_values_and_keep_the_old_one() -> void:
	var f := make_formation(4)
	var before := {}
	var names := []
	for p in f.get_property_list():
		if p.usage & PROPERTY_USAGE_STORAGE and ClassDB.class_has_method(&"BulletFormation2D", "set_" + p.name, true):
			names.append(p.name)
			before[p.name] = f.get(p.name)
	assert_gt(names.size(), 40, "every property has its setter")
	var refused := 0
	var enums: Array = f.get_property_list().filter(func(p: Dictionary) -> bool: return p.hint == PROPERTY_HINT_ENUM).map(func(p: Dictionary) -> String: return p.name)
	for name: String in names:
		var bad: Array = {TYPE_FLOAT: [NAN, INF, -INF, 1e300], TYPE_INT: [-5000, 1 << 40], TYPE_VECTOR2: [Vector2(NAN, 0)], TYPE_COLOR: [Color(NAN, 0, 0)], TYPE_PACKED_VECTOR2_ARRAY: [PackedVector2Array([Vector2(0, INF)])]}.get(typeof(before[name]), [])
		for value: Variant in ([-1, 99] if name in enums else bad):
			f.set(name, value)
			assert_eq(f.get(name), before[name], "%s = %s" % [name, value])
			refused += 1
	expect_errors_containing("keeping the old value.", refused)
	f.slot_count = 0
	f.radius = -1.0
	f.travel_speed = 0.0
	f.arc_degrees = 361.0
	expect_error_sequence([
		"BulletFormation2D: slot_count must be between 1 and BulletPatterns2D.max_bullets_per_pattern, keeping the old value.",
		"BulletFormation2D: radius must be a finite number >= 0, keeping the old value.",
		"BulletFormation2D: travel_speed must be a finite number > 0, keeping the old value.",
		"BulletFormation2D: arc_degrees must be between 0 and 360, keeping the old value.",
	])


func test_the_inspector_shows_what_the_modes_use() -> void:
	var f := make_formation()
	var shown := func(names: Array) -> Array: return names.filter(func(n: String) -> bool: return is_editor_visible(f, n))
	var knobs := ["slot_count", "radius", "arc_degrees", "ring_count", "ring_spacing", "alternate_rings", "spacing", "columns", "wing_angle_degrees", "custom_slots", "orbit_speed_degrees"]
	assert_eq(shown.call(knobs), ["slot_count", "radius", "arc_degrees", "ring_count", "ring_spacing", "alternate_rings", "orbit_speed_degrees"])
	f.layout = BulletFormation2D.LAYOUT_LINE
	assert_eq(shown.call(knobs), ["slot_count", "spacing", "orbit_speed_degrees"])
	f.layout = BulletFormation2D.LAYOUT_WINGS
	assert_eq(shown.call(knobs), ["slot_count", "spacing", "wing_angle_degrees", "orbit_speed_degrees"])
	f.layout = BulletFormation2D.LAYOUT_GRID
	assert_eq(shown.call(knobs), ["slot_count", "spacing", "columns", "orbit_speed_degrees"])
	f.layout = BulletFormation2D.LAYOUT_TRAIL
	assert_eq(shown.call(knobs), ["slot_count", "spacing"])
	f.layout = BulletFormation2D.LAYOUT_CUSTOM
	assert_eq(shown.call(knobs), ["custom_slots", "orbit_speed_degrees"])
	assert_eq(shown.call(["launch_target_group", "auto_launch_interval_sec", "auto_launch_count"]), [])
	f.launch_aim = BulletFormation2D.LAUNCH_AT_TARGET
	f.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
	assert_eq(shown.call(["launch_target_group", "auto_launch_interval_sec", "auto_launch_count"]).size(), 3)
	assert_eq(f.get_setup_warnings().size(), 2, "no custom slots, no group to aim at")


func test_a_saved_scene_brings_every_setting_back() -> void:
	var f := BulletFormation2D.new()
	f.layout = BulletFormation2D.LAYOUT_CUSTOM
	f.custom_slots = PackedVector2Array([Vector2(3, 4)])
	f.when_full = BulletFormation2D.FULL_LAUNCH_OLDEST
	f.launch_aim = BulletFormation2D.LAUNCH_AT_TARGET
	f.launch_target_group = &"foes"
	f.return_after_sec = 1.5
	f.preview_z_index = 12
	var scene := PackedScene.new()
	assert_eq(scene.pack(f), OK)
	f.free()
	var g: BulletFormation2D = scene.instantiate()
	add(g)
	assert_eq([g.layout, g.custom_slots, g.when_full, g.launch_aim, g.launch_target_group, g.return_after_sec, g.preview_z_index],
			[BulletFormation2D.LAYOUT_CUSTOM, PackedVector2Array([Vector2(3, 4)]), BulletFormation2D.FULL_LAUNCH_OLDEST, BulletFormation2D.LAUNCH_AT_TARGET, &"foes", 1.5, 12])


func test_the_preview_draws_the_slots_only_when_asked() -> void:
	var f := make_formation(5)
	assert_false(f.debug_get_preview().visible, "nothing at runtime by default")
	f.preview_during_runtime = true
	assert_eq([f.debug_get_preview().visible, f.debug_get_preview().slots], [true, 5])
	f.slot_count = 9
	assert_eq(f.debug_get_preview().slots, 9)
	var draws: int = f.debug_get_preview().draws
	seat_volley(f, 1)
	assert_gt(int(f.debug_get_preview().draws), draws, "it follows the slots while they turn")
	f.visible = false
	assert_false(f.debug_get_preview().visible, "hidden with its node")
	f.visible = true
	f.preview_enabled = false
	assert_false(f.debug_get_preview().visible)
	f.preview_enabled = true
	remove_child(f)
	assert_false(f.debug_get_preview().alive, "it leaves its canvas with the node")
	add_child(f)
	assert_true(f.debug_get_preview().visible)
	assert_eq(f.get_child_count(true), 0, "a drawing, never a node")
