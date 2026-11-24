extends BlastTest
## BulletSpawner2D Graze group: knobs gate in the inspector, setters reject
## and keep with exact texts, every fired volley (single shots, bursts,
## pattern lists, pooled reuse) is armed before any shot signal, nothing
## arms while graze is off, events bubble spawner -> factory exactly once
## each (factory volleys never touch a spawner), a spawner never grazes
## its own bullets, zones edited or removed after a shot keep the flying
## volley's arming, presets and adoption keep graze settings, setup warnings
## name empty zones and an empty node group (no default group), and an
## array mutated in place still arms its usable zones with one warning.


func _spawner(zones: Array, speed: float = 0.0) -> BulletSpawner2D:
	var d := H.make_volley_data(1, speed, 60.0)
	d.collision_shape = H.make_circle_shape(4.0)
	var sp := make_spawner(d, BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.graze_zones = zones
	sp.graze_enabled = true
	sp.graze_node_group = &"graze_targets"
	return sp


func _shoot(sp: BulletSpawner2D) -> BulletVolley2D:
	var got: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fired")
	return got[0] if not got.is_empty() else null


func test_graze_api_is_bound() -> void:
	var sp := make_spawner()
	for m in ["get_graze_enabled", "set_graze_enabled", "get_graze_zones", "set_graze_zones", "get_graze_show_preview", "set_graze_show_preview", "get_graze_preview_during_runtime", "set_graze_preview_during_runtime", "get_graze_preview_line_width", "set_graze_preview_line_width", "resolve_graze_targets", "debug_get_graze_preview_circles", "debug_get_graze_preview_stats"]:
		assert_true(sp.has_method(m), "BulletSpawner2D.%s is bound" % m)
	for s in ["bullet_grazed", "bullet_graze_exited"]:
		assert_true(sp.has_signal(s), "BulletSpawner2D.%s is declared" % s)
	assert_false(sp.graze_enabled, "off by default")
	assert_eq(sp.graze_zones, [], "no zones by default")
	assert_true(sp.graze_show_preview, "editor preview on by default")
	assert_false(sp.graze_preview_during_runtime, "runtime preview off by default")
	assert_eq(sp.graze_preview_line_width, 1.5, "line width")


func test_graze_knobs_gate_in_the_inspector() -> void:
	var sp := make_spawner()
	var knobs := ["graze_zones", "graze_show_preview", "graze_preview_during_runtime", "graze_preview_line_width"]
	assert_true(is_editor_visible(sp, &"graze_enabled"), "the master switch always shows")
	for k in knobs:
		assert_false(is_editor_visible(sp, StringName(k)), k + " hides while graze is off")
	sp.graze_enabled = true
	sp.graze_node_group = &"graze_targets"
	for k in knobs:
		assert_true(is_editor_visible(sp, StringName(k)), k + " shows with graze on")
	sp.graze_show_preview = false
	assert_false(is_editor_visible(sp, &"graze_preview_line_width"), "the width hides without a preview toggle")
	sp.graze_preview_during_runtime = true
	assert_true(is_editor_visible(sp, &"graze_preview_line_width"), "a runtime preview shows it again")


func test_setters_reject_and_keep() -> void:
	var sp := make_spawner()
	var z := H.make_graze_zone()
	sp.graze_zones = [z]
	sp.graze_zones = [z, z, z, z, z]
	# Script-side typing already refuses these literals at parse time; an
	# untyped array reaches the setter's own checks.
	sp.set_graze_zones([z, BulletSpeedData2D.new()] as Array)
	sp.set("graze_zones", [7])
	sp.graze_preview_line_width = NAN
	sp.graze_preview_line_width = 0.0
	expect_error_sequence([
		"BulletSpawner2D: graze_zones holds at most 4 zones, keeping the old value.",
		"BulletSpawner2D: graze_zones entries must be GrazeZone2D or null, keeping the old value.",
		"BulletSpawner2D: graze_zones entries must be GrazeZone2D or null, keeping the old value.",
		"BulletSpawner2D: graze_preview_line_width must be finite and > 0, keeping the old value.",
		"BulletSpawner2D: graze_preview_line_width must be finite and > 0, keeping the old value.",
	])
	assert_eq(sp.graze_zones, [z], "zones kept")
	assert_eq(sp.graze_preview_line_width, 1.5, "width kept")
	sp.graze_zones = [null, z, null, null]
	assert_eq(sp.graze_zones, [null, z, null, null], "four entries with nulls are accepted as they are")


func test_every_shot_arms_its_volley_before_any_shot_signal() -> void:
	var z := H.make_graze_zone()
	var sp := _spawner([null, z])
	sp.homing_enabled = true
	sp.homing_node_group = &"graze_nobody"
	var seen: Array = []
	sp.pre_shoot.connect(func(v: BulletVolley2D, _n: int) -> void: seen.append(["pre_shoot", v.is_graze_armed()]))
	sp.homing_targets_resolved.connect(func(v: BulletVolley2D, _t: Array) -> void: seen.append(["homing_targets_resolved", v.is_graze_armed()]))
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: seen.append(["volley_fired", v.is_graze_armed(), v.get_graze_zones()]))
	sp.shoot_once()
	expect_warning_sequence(["homing"]) # the empty homing group is reported once
	assert_eq(seen[0], ["pre_shoot", true], "pre_shoot sees the armed volley (its own arming would stick)")
	assert_eq(seen[1], ["homing_targets_resolved", true], "armed before the homing signals")
	assert_eq(seen[2], ["volley_fired", true, [null, z]], "armed with the spawner's zones, nulls in place")


func test_nothing_arms_while_graze_is_off_or_has_no_zone() -> void:
	var sp := _spawner([H.make_graze_zone()])
	sp.graze_enabled = false
	assert_false(_shoot(sp).is_graze_armed(), "graze off")
	sp.graze_enabled = true
	sp.graze_node_group = &"graze_targets"
	sp.graze_zones = []
	assert_false(_shoot(sp).is_graze_armed(), "no zones")
	expect_warning_sequence(["BulletSpawner2D: graze_enabled is on but graze_zones is empty: no bullet of this spawner can be grazed. Add a GrazeZone2D."]) # once, at the shot: a spawner built in code has no editor warning
	sp.graze_zones = [null, null]
	assert_false(_shoot(sp).is_graze_armed(), "only empty slots")
	expect_warning_sequence([]) # the same misconfiguration: said once


func test_events_bubble_spawner_then_factory_exactly_once_each() -> void:
	var t := make_graze_target(Vector2(10, 0))
	var z := H.make_graze_zone([20.0])
	var sp := _spawner([z])
	var order: Array = []
	sp.bullet_grazed.connect(func(target: Node2D, volley: BulletVolley2D, i: int, zone: GrazeZone2D, r: int) -> void: order.append(["spawner", target, volley, i, zone, r]))
	factory.bullet_grazed.connect(func(target: Node2D, volley: BulletVolley2D, i: int, zone: GrazeZone2D, r: int) -> void: order.append(["factory", target, volley, i, zone, r]))
	var v := _shoot(sp)
	step_factory(3)
	assert_eq(order, [["spawner", t, v, 0, z, 0], ["factory", t, v, 0, z, 0]], "the spawner first, then the factory, same payload, once each")


func test_a_spawner_only_listener_handles_the_graze() -> void:
	make_graze_target(Vector2(10, 0))
	var sp := _spawner([H.make_graze_zone([20.0])])
	var log_entries := H.record_graze(sp)
	_shoot(sp)
	step_factory(2)
	assert_eq(H.graze_kinds(log_entries), ["enter:0:0"], "the spawner alone is enough (no unhandled warning)")


func test_factory_volleys_never_fire_spawner_signals() -> void:
	make_graze_target(Vector2(10, 0))
	var sp := _spawner([H.make_graze_zone([20.0])])
	var spawner_log := H.record_graze(sp)
	var factory_log := H.record_graze(factory)
	var v := graze_volley(H.transforms_at([Vector2.ZERO]), 0.0)
	v.graze_set_zones([H.make_graze_zone([20.0])], &"graze_targets")
	step_factory(2)
	assert_eq(spawner_log, [], "the spawner stays silent for a factory volley")
	assert_eq(factory_log.size(), 1, "the factory reports it")


func test_a_spawner_never_grazes_its_own_bullets() -> void:
	var sp := _spawner([H.make_graze_zone([20.0])])
	sp.add_to_group(&"graze_targets")
	var other := make_spawner(H.make_volley_data(1, 0.0, 60.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	other.position = Vector2(10, 0)
	other.add_to_group(&"graze_targets")
	other.graze_zones = [H.make_graze_zone([20.0])]
	other.graze_enabled = true
	other.graze_node_group = &"graze_targets"
	var log_entries := H.record_graze(factory)
	_shoot(sp)
	_shoot(other)
	step_factory(2)
	assert_eq(log_entries.size(), 2, "each spawner's bullet grazed the OTHER spawner only")
	assert_eq([log_entries[0][1], log_entries[1][1]], [other, sp], "never its own")
	assert_eq(sp.resolve_graze_targets(), [other], "resolve skips the spawner itself")


func test_a_spawner_among_many_targets_never_grazes_its_own_bullets() -> void:
	# Past 8 targets the volley reads the list's x-sorted view; the owner is
	# filtered out of a copy of it.
	var sp := _spawner([H.make_graze_zone([20.0])])
	sp.add_to_group(&"graze_targets") # at the bullet's spawn point
	for i in 9:
		make_graze_target(Vector2(1000 + 100 * i, 0))
	var near := make_graze_target(Vector2(15, 0))
	var log_entries := H.record_graze(factory)
	_shoot(sp)
	step_factory(2)
	assert_eq(H.graze_kinds(log_entries), ["enter:0:0"], "one graze")
	assert_eq(log_entries[0][1], near, "by the nearest OTHER target, never the spawner at distance 0")


func test_bursts_and_pattern_lists_arm_every_volley() -> void:
	var sp := _spawner([H.make_graze_zone()])
	var armed: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: armed.append(v.is_graze_armed()))
	sp.burst_enabled = true
	sp.burst_count = 3
	sp.burst_interval_sec = 0.01
	sp.begin_burst()
	for i in 30:
		await idle(1)
		if armed.size() >= 3:
			break
	assert_eq(armed, [true, true, true], "every burst shot")
	armed.clear()
	sp.spawn_pattern_list([{"helper_bullets_amount": 1}, {"helper_bullets_amount": 1}], true)
	await idle(2)
	assert_eq(armed, [true, true], "every pattern-list shot")


func test_pooled_reuse_arms_a_fresh_state() -> void:
	make_graze_target(Vector2(10, 0))
	var sp := _spawner([H.make_graze_zone([20.0])])
	var log_entries := H.record_graze(factory)
	var first := _shoot(sp)
	step_factory()
	first.disable_bullet(0)
	assert_eq(first.debug_get_life_state(), "pooled", "back in the pool")
	var second := _shoot(sp)
	assert_eq(second, first, "the pool handed back the same instance")
	step_factory()
	assert_eq(H.graze_kinds(log_entries), ["enter:0:0", "enter:0:0"], "the new life grazes again")


func test_edits_after_a_shot_keep_the_flying_volley_armed() -> void:
	var t := make_graze_target(Vector2(100, 0))
	var z := H.make_graze_zone([20.0])
	var sp := _spawner([z])
	var log_entries := H.record_graze(factory)
	var v := _shoot(sp)
	sp.graze_zones = []
	sp.graze_enabled = false
	assert_true(v.is_graze_armed(), "the flying volley keeps its zones")
	z.ring_1_radius = 120.0
	step_factory()
	assert_eq(H.graze_kinds(log_entries), ["enter:0:0"], "and follows edits made inside the zone resource")
	assert_eq(log_entries[0][1], t, "named")


func test_presets_keep_graze_settings() -> void:
	var z := H.make_graze_zone()
	var sp := _spawner([z])
	sp.graze_show_preview = false
	sp.apply_pattern_preset(1)
	assert_true(sp.graze_enabled, "graze stays on")
	assert_eq(sp.graze_zones, [z], "zones kept")
	assert_false(sp.graze_show_preview, "preview toggle kept")


func test_adoption_keeps_the_arming_and_moves_the_signals() -> void:
	make_graze_target(Vector2(10, 0))
	var z := H.make_graze_zone([20.0])
	var a := _spawner([z])
	var b := make_spawner(H.make_volley_data(1, 0.0, 60.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	var log_a := H.record_graze(a)
	var log_b := H.record_graze(b)
	var v := _shoot(a)
	v.set_is_auto_pooling_enabled(false)
	v.disable_bullet(0)
	v.enable_bullet(0)
	assert_true(b.adopt_live_volley(v), "adopted")
	assert_eq(v.get_graze_zones(), [z], "adoption leaves the zones alone")
	step_factory()
	assert_eq(log_a, [], "the old owner hears nothing")
	assert_eq(H.graze_kinds(log_b), ["enter:0:0"], "the adopter does")


func test_setup_warnings_name_empty_zones_and_an_empty_group() -> void:
	var sp := make_spawner()
	assert_eq(_graze_warnings(sp), [], "graze off: nothing")
	sp.graze_enabled = true
	assert_eq(_graze_warnings(sp), ["Graze is enabled but graze_zones is empty: no bullet of this spawner can be grazed.", "graze_target_source is Node Group but graze_node_group is empty: no graze target is found."], "no zones, no group (no default group: the developer names it)")
	sp.graze_node_group = &"graze_targets"
	sp.graze_zones = [null, H.make_graze_zone()]
	assert_eq(_graze_warnings(sp), ["graze_zones[0] is empty."], "each empty slot named")
	sp.graze_zones = [H.make_graze_zone()]
	assert_eq(_graze_warnings(sp), [], "a usable zone and group")


func _graze_warnings(sp: BulletSpawner2D) -> Array:
	var out: Array = []
	for w in sp.get_setup_warnings():
		if "graze" in w.to_lower():
			out.append(w)
	return out


func test_resolve_graze_targets_follows_the_runtime_filter() -> void:
	var a := make_graze_target(Vector2(1, 0))
	var b := make_graze_target(Vector2(2, 0))
	var dying := make_graze_target(Vector2(3, 0))
	dying.queue_free()
	var sp := _spawner([H.make_graze_zone(), null])
	assert_eq(sp.resolve_graze_targets(), [a, b], "live Node2D members in tree order (every zone rings them)")
	b.free()
	assert_eq(sp.resolve_graze_targets(), [a], "a node freed since the last tick is left out")
	sp.graze_node_group = &""
	assert_eq(sp.resolve_graze_targets(), [], "no group, no target")


func test_an_array_mutated_in_place_still_arms_its_usable_zones_and_warns_once() -> void:
	make_graze_target(Vector2(10, 0))
	var z := H.make_graze_zone([20.0])
	var sp := _spawner([z])
	var zones: Array = sp.graze_zones
	for i in 4:
		zones.append(H.make_graze_zone([5.0])) # too small to reach the target
	var log_entries := H.record_graze(factory)
	var v := _shoot(sp)
	_shoot(sp)
	expect_warning_sequence(["BulletSpawner2D: graze_zones was changed in place and holds more than 4 zones or entries that are not GrazeZone2D; only the first 4 zones are used. Assign the whole array instead (graze_zones = [...])."])
	assert_eq(v.get_graze_zones().size(), 4, "the first four arm")
	step_factory()
	assert_eq(log_entries.size(), 2, "both volleys graze with the first zone")


## Every graze handler sees a live bullet of the arming it grazed with: when
## the spawner's handler disables the bullet (or clears the zones), the
## factory's handler never receives that event afterwards.
func test_the_factory_never_hears_a_graze_the_spawner_handler_ended(how: String = use_parameters(["disable_bullet", "graze_clear"])) -> void:
	make_graze_target(Vector2(10, 0))
	var sp := _spawner([H.make_graze_zone([20.0])])
	var factory_heard: Array = []
	sp.bullet_grazed.connect(func(_t, v: BulletVolley2D, i: int, _z, _r) -> void:
		if how == "disable_bullet":
			v.disable_bullet(i)
		else:
			v.graze_clear())
	factory.bullet_grazed.connect(func(_t, v: BulletVolley2D, i: int, _z, _r) -> void: factory_heard.append(v.is_bullet_status_enabled(i)))
	_shoot(sp)
	step_factory(3)
	assert_eq(factory_heard, [], "%s: the factory never hears the ended graze" % how)


func test_graze_live_volleys_applies_the_group_to_flying_volleys() -> void:
	assert_true(ClassDB.class_has_method("BulletSpawner2D", "apply_to_live_volleys"), "bound")
	make_graze_target(Vector2(100, 0))
	var near := H.make_graze_zone([20.0])
	var wide := H.make_graze_zone([120.0])
	var sp := _spawner([near])
	sp.graze_enabled = false
	var off := _shoot(sp)
	sp.graze_enabled = true
	var on := _shoot(sp)
	var other := _shoot(_spawner([near])) # another spawner's volley is never touched
	assert_false(off.is_graze_armed(), "fired while graze was off")
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 1, "only the volley fired while off changed")
	assert_eq(off.get_graze_zones(), [near], "armed with the current zones")
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 0, "idempotent")
	var log_entries := H.record_graze(factory)
	sp.graze_zones = [wide]
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 2, "a new zone list re-arms both")
	assert_eq(on.get_graze_zones(), [wide], "with the new zones")
	assert_eq(other.get_graze_zones(), [near], "the other spawner's volley kept its own")
	step_factory()
	assert_eq(H.graze_kinds(log_entries), ["enter:0:0", "enter:0:0"], "both graze the wide ring")
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 0, "armed alike: the spent rings stay spent")
	step_factory(3)
	assert_eq(log_entries.size(), 2, "no second graze of a Once ring")
	sp.graze_enabled = false
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 2, "graze off disarms both")
	assert_false(on.is_graze_armed(), "disarmed")
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 0, "nothing left to disarm")
	assert_true(other.is_graze_armed(), "still not the other spawner's")


## A graze zone's LAST reference can drop inside `set_graze_zones`: its
## NOTIFICATION_PREDELETE is user code that may free the spawner, so the
## setter must stop before reading `this` again (ASan: heap-use-after-free).
func test_a_graze_zone_predelede_freeing_the_spawner_mid_setter_is_survived() -> void:
	var sp := make_spawner()
	var probe := FreeSpawnerOnPredeleteGrazeZone2D.new()
	sp.graze_zones = [probe]
	probe = null
	FreeSpawnerOnPredeleteGrazeZone2D.fired = 0
	FreeSpawnerOnPredeleteGrazeZone2D.victim = sp
	check_factory_after = false
	sp.graze_zones = []
	assert_gt(FreeSpawnerOnPredeleteGrazeZone2D.fired, 0, "the last Ref dropped inside the setter")
	assert_false(is_instance_valid(sp), "the PREDELETE handler freed the spawner")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_not_null(quick_volley(2), "the factory still spawns")
