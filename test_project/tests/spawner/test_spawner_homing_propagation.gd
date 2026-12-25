extends BlastTest
## Spawner homing/orbit settings reach every volley it fires (and every
## retarget pass), the homing signals fire with exact counts and payloads,
## the fire arc follows spin and reuses the targets it approved, and
## orbiting without homing warns once and stays silent otherwise.

var target: Node2D


func before_each() -> void:
	await super()
	target = Node2D.new()
	target.position = Vector2(400, 0)
	add(target)


func _homing_spawner(amount: int = 3, speed: float = 50.0) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(amount, speed, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, amount)
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	watch_signals(sp)
	return sp


func test_steering_settings_reach_the_volley() -> void:
	var sp := _homing_spawner()
	sp.set_homing_smoothing(7.5)
	sp.set_homing_update_interval(0.2)
	sp.set_homing_distance_before_reached(12.0)
	sp.set_homing_take_control_of_texture_rotation(false)
	sp.set_homing_delay_sec(0.3)
	sp.set_homing_duration_sec(2.0)
	sp.set_homing_lose_range_px(900.0)
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	assert_almost_eq(v.get_homing_smoothing(), 7.5, 0.0001, "smoothing")
	assert_almost_eq(v.get_homing_update_interval(), 0.2, 0.0001, "update interval")
	assert_almost_eq(v.get_homing_distance_before_reached(), 12.0, 0.0001, "reached distance")
	assert_false(v.get_homing_take_control_of_texture_rotation(), "texture control")
	assert_almost_eq(v.get_homing_delay_sec(), 0.3, 0.0001, "delay")
	assert_almost_eq(v.get_homing_duration_sec(), 2.0, 0.0001, "duration")
	assert_almost_eq(v.get_homing_lose_range_px(), 900.0, 0.0001, "lose range")
	await physics(2)
	expect_warning_sequence(["BulletVolley2D has homing targets but homing_take_control_of_texture_rotation is false (and no movement pattern/rotation data), so homing will not steer bullets. Set it to true."], "texture control off: the volley says homing does not steer")


func test_per_bullet_smoothing_fans_out() -> void:
	var sp := _homing_spawner(4)
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	sp.set_homing_per_bullet_smoothing_enabled(true)
	sp.set_homing_smoothing_start(5.0)
	sp.set_homing_smoothing_step(1.5)
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	for i in 4:
		assert_almost_eq(v.bullet_get_homing_smoothing(i), 5.0 + 1.5 * i, 0.0001, "bullet %d smoothing" % i)


## Turning the per-bullet fan OFF must hand control back to the shared
## homing_smoothing on volleys already flying: the volley latches the
## per-bullet values once written, so without the clear every later edit is
## silently ignored. The retarget pass is what re-applies steering.
func test_turning_per_bullet_smoothing_off_restores_the_shared_value() -> void:
	var sp := _homing_spawner(4)
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	sp.set_homing_per_bullet_smoothing_enabled(true)
	sp.set_homing_smoothing_start(5.0)
	sp.set_homing_smoothing_step(1.5)
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	assert_almost_eq(v.bullet_get_homing_smoothing(3), 9.5, 0.0001, "fanned while on")
	sp.set_homing_per_bullet_smoothing_enabled(false)
	sp.set_homing_smoothing(20.0)
	assert_eq(sp.retarget_live_volleys(), 1, "the retarget pass re-applies steering")
	for i in 4:
		assert_almost_eq(v.bullet_get_homing_smoothing(i), 20.0, 0.0001, "bullet %d is back on the shared value" % i)


## The fan's off path clears only what the fan wrote: per-bullet smoothing a
## script set on a flying volley survives every retarget pass.
func test_script_per_bullet_smoothing_survives_the_fan_off_path() -> void:
	var sp := _homing_spawner(4)
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	assert_true(sp.shoot_once(), "shot (fan off)")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	v.bullet_set_homing_smoothing(2, 33.0)
	assert_eq(sp.retarget_live_volleys(), 1, "retarget pass")
	assert_almost_eq(v.bullet_get_homing_smoothing(2), 33.0, 0.0001, "the script's value is kept")
	# A fanned volley that a script then edits is the script's too.
	sp.set_homing_per_bullet_smoothing_enabled(true)
	sp.set_homing_smoothing_start(5.0)
	assert_eq(sp.retarget_live_volleys(), 1, "fan on: re-fanned")
	assert_almost_eq(v.bullet_get_homing_smoothing(2), 5.0, 0.0001, "fanned")
	v.bullet_set_homing_smoothing(1, 44.0)
	sp.set_homing_per_bullet_smoothing_enabled(false)
	assert_eq(sp.retarget_live_volleys(), 1, "fan off again")
	assert_almost_eq(v.bullet_get_homing_smoothing(1), 44.0, 0.0001, "edited after the fan: kept")


## The off path is per bullet: one script write after the fan keeps that
## bullet's value, while every slot the fan wrote goes back to the shared
## value (a single volley-wide flag once kept the whole fan latched).
func test_the_fan_off_path_releases_the_fans_slots_beside_a_script_slot() -> void:
	var sp := _homing_spawner(4)
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	sp.set_homing_per_bullet_smoothing_enabled(true)
	sp.set_homing_smoothing_start(5.0)
	sp.set_homing_smoothing_step(1.5)
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	v.bullet_set_homing_smoothing(1, 44.0)
	sp.set_homing_per_bullet_smoothing_enabled(false)
	sp.set_homing_smoothing(20.0)
	assert_eq(sp.retarget_live_volleys(), 1, "the retarget pass re-applies steering")
	assert_eq(Array(v.all_bullets_get_homing_smoothing()), [20.0, 44.0, 20.0, 20.0], "the fan's slots take the shared value, the script's slot is kept")


## A fan whose values pass what real_t holds is clamped per bullet (like the
## orbiting fan): every bullet gets a valid value, nothing errors per pass.
func test_a_huge_smoothing_fan_is_clamped_per_bullet() -> void:
	var sp := _homing_spawner(3)
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	sp.set_homing_per_bullet_smoothing_enabled(true)
	sp.set_homing_smoothing_start(3.0e38)
	sp.set_homing_smoothing_step(3.0e38) # bullet 1 would need 6e38: INF as a float
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	assert_eq(sp.retarget_live_volleys(), 1, "a retarget pass re-applies the fan")
	expect_no_errors()
	for i in 3:
		var s := v.bullet_get_homing_smoothing(i)
		assert_true(is_finite(s) and s >= 2.9e38, "bullet %d holds a finite, clamped rate (%s)" % [i, s])


func test_homing_signals_fire_once_per_volley_with_payloads() -> void:
	var sp := _homing_spawner()
	assert_true(sp.shoot_once(), "shot")
	assert_signal_emit_count(sp, "homing_targets_resolved", 1, "targets resolved once")
	assert_eq(get_signal_parameters(sp, "homing_targets_resolved", 0)[1], [target], "with the resolved targets")
	assert_signal_emit_count(sp, "volley_homing_configured", 1, "configured once")
	assert_eq(get_signal_parameters(sp, "volley_homing_configured", 0)[1], 1, "names the volley index")


func test_reaching_the_target_is_forwarded_once_per_bullet() -> void:
	target.position = Vector2(60, 0)
	var sp := _homing_spawner(1, 400.0)
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_SELF
	sp.set_homing_distance_before_reached(20.0)
	# No retarget pass: a pass replaces the queue and re-arms the reach (a
	# legit second event), and when one lands here depends on the default
	# stagger, which is seeded from the instance id.
	sp.set_homing_retarget_mode(BulletSpawner2D.HOMING_RETARGET_OFF)
	assert_true(sp.shoot_once(), "shot")
	for i in 60:
		await physics()
		if get_signal_emit_count(sp, "volley_bullet_homing_target_reached") > 0:
			break
	await idle(2)
	assert_signal_emit_count(sp, "volley_bullet_homing_target_reached", 1, "reached once")
	var params: Array = get_signal_parameters(sp, "volley_bullet_homing_target_reached", 0)
	assert_eq(params[1], 0, "bullet index")
	assert_eq(params[2], target, "the target reached")


func test_retarget_pass_counts_and_previous_volleys_switch() -> void:
	var sp := _homing_spawner()
	sp.set_homing_retarget_interval_sec(0.05)
	sp.set_homing_retarget_phase(0.05)
	assert_true(sp.shoot_once(), "volley 1")
	assert_true(sp.shoot_once(), "volley 2")
	for i in 30:
		await idle(1)
		if get_signal_emit_count(sp, "retarget_applied") > 0:
			break
	assert_eq(get_signal_parameters(sp, "retarget_applied", 0)[0], 2, "both flying volleys re-aimed")
	sp.set_homing_retarget_previous_volleys(false)
	assert_eq(sp.retarget_live_volleys(), 1, "only the newest volley when previous volleys are off")


func test_orbit_settings_reach_every_bullet() -> void:
	var sp := _homing_spawner(3)
	sp.set_orbiting_enabled(true)
	sp.set_orbiting_radius_linear_enabled(true)
	sp.set_orbiting_radius_start(40.0)
	sp.set_orbiting_radius_step(10.0)
	sp.set_orbiting_direction(BulletVolley2D.OrbitLeft)
	sp.set_orbiting_follow_mode(BulletVolley2D.FollowDeadzone)
	sp.set_orbiting_follow_deadzone(15.0)
	sp.set_orbiting_lock_policy(BulletVolley2D.StayLocked)
	sp.set_orbiting_rigid_follow(true)
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	for i in 3:
		assert_true(v.bullet_is_orbiting_enabled(i), "bullet %d orbits" % i)
		assert_almost_eq(v.bullet_get_orbiting_radius(i), 40.0 + 10.0 * i, 0.0001, "bullet %d radius fan" % i)
		assert_eq(v.bullet_get_orbiting_direction(i), BulletVolley2D.OrbitLeft, "direction")
		assert_eq(v.bullet_get_orbiting_follow_mode(i), BulletVolley2D.FollowDeadzone, "follow mode")
		assert_almost_eq(v.bullet_get_orbiting_follow_deadzone(i), 15.0, 0.0001, "deadzone")
		assert_eq(v.bullet_get_orbiting_lock_policy(i), BulletVolley2D.StayLocked, "lock policy")
		assert_true(v.bullet_get_orbiting_rigid_follow(i), "rigid follow")


func test_orbiting_without_homing_warns_once_and_stays_silent() -> void:
	var sp := make_spawner(H.make_volley_data(2, 50.0, 30.0))
	sp.set_orbiting_enabled(true)
	watch_signals(sp)
	for i in 3:
		assert_true(sp.shoot_once(), "plain shot %d" % i)
	expect_warning_sequence(["BulletSpawner2D: orbiting_enabled needs homing_enabled (orbiting locks onto a homing target); volleys fly without orbiting."], "one warning, not one per volley")
	assert_signal_emit_count(sp, "homing_targets_resolved", 0, "no homing signals without homing")
	assert_signal_emit_count(sp, "volley_homing_configured", 0, "no homing signals without homing")


func test_fire_arc_follows_spin() -> void:
	var sp := _homing_spawner()
	sp.set_homing_fire_arc_deg(60.0) # +-30 deg around the facing
	target.position = Vector2(0, 400) # 90 deg off the unspun facing (+X)
	assert_false(sp.shoot_once(), "outside the arc while facing +X")
	assert_eq(str(get_signal_parameters(sp, "volley_skipped", 0)[0]), "outside_fire_arc", "reported")
	sp.set_spin_enabled(true)
	sp.set_spin_speed_deg_per_sec(5400.0) # 90 deg per frame
	await idle(1)
	assert_almost_eq(fposmod(sp.get_spin_angle_deg(), 360.0), 90.0, 0.5, "spun a quarter turn")
	sp.set_spin_enabled(false)
	assert_true(sp.shoot_once(), "the spun muzzle now faces the target")


func test_fire_arc_volley_chases_the_target_it_approved() -> void:
	for i in 3:
		var foe := Node2D.new()
		foe.position = Vector2(300, -40 + 40 * i)
		add(foe)
		foe.add_to_group("arc_foes")
	var sp := make_spawner(H.make_volley_data(1, 50.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.set_homing_enabled(true)
	sp.set_homing_node_group(&"arc_foes")
	sp.set_homing_target_selection(BulletSpawner2D.HOMING_SELECT_RANDOM)
	sp.set_homing_random_seed(3)
	sp.set_homing_fire_arc_deg(90.0)
	var reference := make_spawner(H.make_volley_data(1, 50.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	reference.set_homing_enabled(true)
	reference.set_homing_node_group(&"arc_foes")
	reference.set_homing_target_selection(BulletSpawner2D.HOMING_SELECT_RANDOM)
	reference.set_homing_random_seed(3)
	# 8 rounds: seed 3 happens to draw the same foe for the first four.
	for i in 8:
		var expected: Array = reference.resolve_homing_targets(true)
		assert_true(sp.shoot_once(), "shot %d" % i)
		var v: BulletVolley2D = sp.get_live_volleys()[i]
		assert_eq(v.shared_homing_deque_get_current_homing_target(), expected[0], "shot %d chases the seeded pick (one draw per shot)" % i)


## homing_targets_resolved runs user code: a handler that free()s the volley
## gets no volley_homing_configured for it (the second signal would carry a
## freed object), the shot is reported as dropped, and the spawner keeps
## firing.
func test_volley_freed_by_homing_targets_resolved_is_dropped() -> void:
	var sp := make_spawner(H.make_volley_data(3, 50.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 3)
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	var configured: Array = []
	var skipped: Array = []
	sp.volley_homing_configured.connect(func(v, _n) -> void: configured.append(v))
	sp.volley_skipped.connect(func(reason) -> void: skipped.append(reason))
	var once := [true]
	sp.homing_targets_resolved.connect(func(v, _t) -> void:
		if once[0]:
			once[0] = false
			v.free())
	assert_false(sp.shoot_once(), "the freed volley's shot reports false")
	assert_eq(configured.size(), 0, "no volley_homing_configured for a freed volley")
	assert_eq(skipped, [&"dropped"], "reported as dropped")
	assert_true(sp.shoot_once(), "the next shot fires")
	assert_eq(configured.size(), 1, "and is configured")


## A homing_targets_resolved handler that frees the spawner (the release way:
## the free waits for the shot) ends the shot's reports: no
## volley_homing_configured and no volley_fired from a dying spawner.
func test_spawner_freed_by_homing_targets_resolved_reports_nothing_more() -> void:
	var sp := make_spawner(H.make_volley_data(3, 50.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 3)
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	sp.orphaned_volleys = BulletSpawner2D.ORPHANED_VOLLEYS_REMOVE
	var after: Array = []
	sp.homing_targets_resolved.connect(func(_v, _t) -> void: BulletFactory2D.debug_free_like_release(sp))
	sp.volley_homing_configured.connect(func(_v, _n) -> void: after.append("volley_homing_configured"))
	sp.volley_fired.connect(func(_v, _n) -> void: after.append("volley_fired"))
	assert_false(sp.shoot_once(), "the dying spawner's shot reports false")
	assert_eq(after, [], "a dying spawner reports nothing more")
	await idle(2)
	assert_false(is_instance_valid(sp), "and is gone")


## homing_retarget_phase 0 means "stagger per spawner automatically", also
## when a script sets it at runtime: the first pass lands at the spawner's
## own offset into the interval, never on the very next frame for everyone.
func test_runtime_phase_zero_keeps_the_stagger() -> void:
	var sp := _homing_spawner()
	sp.homing_retarget_mode = BulletSpawner2D.HOMING_RETARGET_ON_INTERVAL
	sp.homing_retarget_interval_sec = 1.0
	assert_true(sp.shoot_once(), "a live homing volley to retarget")
	sp.set_homing_retarget_phase(0.5)
	await idle(2)
	sp.set_homing_retarget_phase(0.0)
	var expected_frames := 0.618034 * 60.0 # the first homing spawner of its factory: the golden ratio of the interval
	var frames := -1
	for i in 90:
		await idle(1)
		if get_signal_emit_count(sp, "retarget_applied") > 0:
			frames = i + 1
			break
	assert_almost_eq(float(frames), expected_frames, 2.0, "the first pass lands at the spawner's stagger (expected %.1f frames)" % expected_frames)


## The fire-arc gate wraps the facing angle into [-PI, PI]. A huge but
## finite angle (an oscillating spin of 1e20 degrees, a node rotated 1e20
## radians) once spun the wrap loop forever (subtracting TAU no longer changes
## a float that large): the shot must return and decide the arc.
func test_fire_arc_with_a_huge_angle_returns() -> void:
	for how in ["spin", "rotation"]:
		var sp := _homing_spawner()
		sp.set_homing_fire_arc_deg(90.0)
		if how == "spin":
			sp.spin_enabled = true
			sp.spin_mode = BulletSpawner2D.SPIN_OSCILLATE
			sp.spin_amplitude_deg = 1e20
			sp.spin_frequency_hz = 0.25
			await idle(2)
		else:
			sp.rotation = 1e20
		var t0 := work_msec()
		sp.shoot_once()
		assert_lt(float(work_msec() - t0), time_budget_ms(1000.0), "%s: the fire-arc gate returns" % how)


## The DISTRIBUTE-degenerates warning fires once per configuration. Raising
## homing_max_targets to 2+ and lowering it back to 1 is a new configuration
## that degenerates again, so it must warn again (the latch re-arms on the
## value change).
func test_distribute_warning_rearms_after_max_targets_changes() -> void:
	var foes: Array = []
	for i in 4:
		var foe := Node2D.new()
		foe.position = Vector2(100.0 * (i + 1), 0)
		add(foe)
		foe.add_to_group("enemies_rearm")
		foes.append(foe)
	var sp := make_spawner(H.make_volley_data(4, 50.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	sp.set_homing_enabled(true)
	sp.set_homing_node_group(&"enemies_rearm")
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	sp.set_homing_target_selection(BulletSpawner2D.HOMING_SELECT_DISTRIBUTE)
	sp.set_homing_max_targets(1)
	assert_true(sp.shoot_once(), "shot 1")
	expect_warning_sequence(["BulletSpawner2D: homing_target_selection is DISTRIBUTE but homing_max_targets is 1, so every bullet chases the same target (identical to SHARED). Raise homing_max_targets to 2+ to spread targets across the volley."], "1 target: warned once")
	sp.set_homing_max_targets(2)
	assert_true(sp.shoot_once(), "shot 2")
	expect_warning_sequence([], "2+ targets: no warning")
	sp.set_homing_max_targets(1)
	assert_true(sp.shoot_once(), "shot 3")
	expect_warning_sequence(["BulletSpawner2D: homing_target_selection is DISTRIBUTE but homing_max_targets is 1, so every bullet chases the same target (identical to SHARED). Raise homing_max_targets to 2+ to spread targets across the volley."], "back to 1: warns again")
