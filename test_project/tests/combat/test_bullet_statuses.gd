extends BlastTest
## BulletStatus2D on bullets in flight: API and refusals, stacking and
## ends_statuses, delay law and pace scaling, continuous collision at varied
## paces, frozen interactions (hit, graze, clash, expiry, culling), formation
## and escort immunity, emitter fire_rate_scale, timed endings (Fly On, Destroy,
## Split) with handler variants, end/death explosions, silent drops, bursts,
## world time controls, pool neutrality, and signal routing.

const DT := 1.0 / 60.0


func _status(status_name: StringName, duration := 1.0, pace := 1.0) -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = status_name
	s.duration_sec = duration
	s.speed_scale = pace
	s.fade_sec = 0.0
	return s


func _bullet_data(n := 1, speed := 120.0, life := 10.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, speed, life)
	d.transforms = H.transforms_at(range(n).map(func(i: int) -> Vector2: return Vector2(0.0, i * 40.0)))
	d.collision_shape = H.make_circle_shape(6.0)
	d.monitorable = true
	return d


# ---- 1. API, refusals, stacking, ends_statuses, no-op damage fields ----------


func test_volley_status_api_happy_path_and_stacking() -> void:
	var v := quick_volley(3, 120.0, 10.0)
	for m in [
		"bullet_add_status",
		"all_bullets_add_status",
		"bullet_clear_status",
		"bullet_has_status",
		"bullet_get_statuses",
		"bullet_get_status_time_left",
		"bullet_get_status_stacks",
		"bullet_get_status_speed_scale",
	]:
		assert_has_method(v, m)
	assert_has_signal(factory, "bullet_status_started")
	assert_has_signal(factory, "bullet_status_ended")
	var sp := make_spawner(H.make_volley_data(1))
	assert_has_signal(sp, "bullet_status_started")
	assert_has_signal(sp, "bullet_status_ended")

	# STACKING_ADD_STACK multiplies speed_scale and caps at max_stacks
	var slow := _status(&"slow", 2.0, 0.5)
	slow.stacking = BulletStatus2D.STACKING_ADD_STACK
	slow.max_stacks = 3
	assert_false(v.bullet_has_status(0, &"slow"))
	assert_eq(v.bullet_get_status_speed_scale(0), 1.0)
	assert_eq(v.bullet_get_status_time_left(0, &"slow"), 0.0)
	assert_eq(v.bullet_get_status_stacks(0, &"slow"), 0)
	assert_true(v.bullet_add_status(0, slow))
	assert_true(v.bullet_has_status(0, &"slow"))
	assert_eq(v.bullet_get_status_stacks(0, &"slow"), 1)
	assert_almost_eq(v.bullet_get_status_time_left(0, &"slow"), 2.0, 0.001)
	assert_almost_eq(v.bullet_get_status_speed_scale(0), 0.5, 0.001)
	assert_eq(v.bullet_get_statuses(0), [slow] as Array[BulletStatus2D])
	for _k in 4:
		assert_true(v.bullet_add_status(0, slow))
	assert_eq(v.bullet_get_status_stacks(0, &"slow"), 3, "capped at max_stacks")
	assert_almost_eq(v.bullet_get_status_speed_scale(0), 0.125, 0.0001)

	# STACKING_ADD_TIME adds duration; duration_sec == 0 is endless (-1 time left)
	var add_t := _status(&"haste", 1.0, 2.0)
	add_t.stacking = BulletStatus2D.STACKING_ADD_TIME
	assert_true(v.bullet_add_status(0, add_t))
	assert_true(v.bullet_add_status(0, add_t))
	assert_almost_eq(v.bullet_get_status_time_left(0, &"haste"), 2.0, 0.001)
	assert_almost_eq(v.bullet_get_status_speed_scale(0), 0.25, 0.0001, "0.125 * 2.0")

	var endless := _status(&"endless", 0.0, 1.0)
	assert_true(v.bullet_add_status(1, endless))
	assert_eq(v.bullet_get_status_time_left(1, &"endless"), -1.0, "endless reports -1")

	# all_bullets_add_status respects ranges and skips disabled bullets
	v.disable_bullet(1)
	assert_eq(v.all_bullets_add_status(_status(&"mark", 2.0), -1.0, 1.0, null, 0, 2), 2, "only live bullets 0 and 2")
	assert_false(v.bullet_has_status(1, &"mark"), "disabled bullet skipped")
	assert_true(v.bullet_has_status(2, &"mark"))

	# bullet_clear_status by name and empty (all)
	assert_true(v.bullet_clear_status(0, &"slow"))
	assert_false(v.bullet_has_status(0, &"slow"))
	assert_true(v.bullet_has_status(0, &"haste"))
	assert_true(v.bullet_clear_status(0))
	assert_eq(v.bullet_get_statuses(0), [] as Array[BulletStatus2D])
	assert_false(v.bullet_clear_status(0))


func test_volley_status_refusals_pooled_handle_and_ranges() -> void:
	var v := quick_volley(3, 120.0, 10.0)
	var s := _status(&"s", 1.0)

	# Bad arguments
	assert_false(v.bullet_add_status(0, null))
	expect_error("BulletVolley2D.bullet_add_status: status is null, nothing changed.")
	assert_false(v.bullet_add_status(0, s, NAN))
	expect_error("BulletVolley2D.bullet_add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.")
	assert_false(v.bullet_add_status(0, s, 1.0, -1.0))
	expect_error("BulletVolley2D.bullet_add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.")
	var freed := Node2D.new()
	freed.free()
	assert_false(v.bullet_add_status(0, s, 1.0, 1.0, freed))
	expect_error("BulletVolley2D.bullet_add_status: source must be a Object or null (a freed object is neither), nothing changed.")

	assert_eq(v.all_bullets_add_status(null), 0)
	expect_error("BulletVolley2D.all_bullets_add_status: status is null, nothing changed.")
	assert_eq(v.all_bullets_add_status(s, INF), 0)
	expect_error("BulletVolley2D.all_bullets_add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.")
	assert_eq(v.all_bullets_add_status(s, -1.0, 1.0, freed), 0)
	expect_error("BulletVolley2D.all_bullets_add_status: source must be a Object or null (a freed object is neither), nothing changed.")

	# Bad indexes and ranges
	assert_false(v.bullet_add_status(99, s))
	expect_error("Invalid bullet index in bullet_add_status: 99 (amount_bullets: 3)")
	assert_eq(v.all_bullets_add_status(s, -1.0, 1.0, null, 2, 1), 0)
	expect_error("Invalid index range in all_bullets_add_status (start > end). Nothing was applied.")
	assert_eq(v.all_bullets_add_status(s, -1.0, 1.0, null, 99, 99), 0)
	expect_error("Invalid index range in all_bullets_add_status (99..99 outside 0..2; use -1 as the end for \"through the last bullet\"). Nothing was applied.")
	assert_false(v.bullet_clear_status(-1))
	expect_error("Invalid bullet index in bullet_clear_status: -1 (amount_bullets: 3)")
	assert_false(v.bullet_has_status(5, &"s"))
	expect_error("Invalid bullet index in bullet_has_status: 5 (amount_bullets: 3)")
	assert_eq(v.bullet_get_statuses(5), [] as Array[BulletStatus2D])
	expect_error("Invalid bullet index in bullet_get_statuses: 5 (amount_bullets: 3)")
	assert_eq(v.bullet_get_status_time_left(5, &"s"), 0.0)
	expect_error("Invalid bullet index in bullet_get_status_time_left: 5 (amount_bullets: 3)")
	assert_eq(v.bullet_get_status_stacks(5, &"s"), 0)
	expect_error("Invalid bullet index in bullet_get_status_stacks: 5 (amount_bullets: 3)")
	assert_eq(v.bullet_get_status_speed_scale(5), 1.0)
	expect_error("Invalid bullet index in bullet_get_status_speed_scale: 5 (amount_bullets: 3)")

	# Pooled handle refuses writes and returns neutral on reads
	v.clear_all_bullets()
	assert_true(v.is_pooled())
	assert_false(v.bullet_add_status(0, s))
	expect_errors_containing("bullet_add_status", 1)
	assert_eq(v.all_bullets_add_status(s), 0)
	expect_errors_containing("all_bullets_add_status", 1)
	assert_false(v.bullet_clear_status(0))
	expect_errors_containing("bullet_clear_status", 1)
	assert_false(v.bullet_has_status(0, &"s"))
	assert_eq(v.bullet_get_statuses(0), [] as Array[BulletStatus2D])
	assert_eq(v.bullet_get_status_time_left(0, &"s"), 0.0)
	assert_eq(v.bullet_get_status_stacks(0, &"s"), 0)
	assert_eq(v.bullet_get_status_speed_scale(0), 1.0)


func test_damage_fields_do_nothing_on_bullets_and_no_error() -> void:
	var v := quick_volley(1, 100.0, 10.0)
	var poison := _status(&"poison", 0.5, 1.0)
	poison.damage_per_sec = 50.0
	poison.damage_interval_sec = 0.1
	poison.damage_taken_scale = 3.0
	assert_true(v.bullet_add_status(0, poison))
	await idle(45)
	assert_true(v.is_bullet_status_enabled(0), "bullet has no health so damage_per_sec leaves it flying")
	assert_false(v.bullet_has_status(0, &"poison"), "status timed out cleanly")
	expect_no_errors()


# ---- 2. Delay law (exact for per-bullet physics; bounded steps for others) ---


func test_delay_law_exact_for_straight_gravity_drift_acceleration_and_spin() -> void:
	# Freeze for T = 0.5 s (30 ticks at 60 fps). Afterwards, at every tick k >= 30,
	# the frozen bullet must sit at the exact pose/angle/speed its untouched twin
	# had at tick k - 30.
	var freeze_ticks := 30
	var freeze_sec := freeze_ticks * DT
	var total_ticks := 80

	var make_pair := func(kind: String) -> Array:
		var d := _bullet_data(2, 120.0, 10.0)
		d.transforms = [Transform2D(0.0, Vector2.ZERO), Transform2D(0.0, Vector2.ZERO)]
		var drift := Vector2.ZERO
		match kind:
			"straight":
				pass
			"gravity":
				d.gravity = Vector2(0.0, 240.0)
			"drift":
				drift = Vector2(30.0, -45.0)
			"accel":
				d.shared_bullet_speed_data = H.make_speed(60.0, 400.0, 180.0)
			"spin":
				d.shared_bullet_rotation_data = H.make_rotation(3.0, 12.0, 2.0)
				d.adjust_direction_based_on_rotation = true
		var v := factory.spawn_volley(d, drift)
		return [v]

	for kind in ["straight", "gravity", "drift", "accel", "spin"]:
		var v: BulletVolley2D = make_pair.call(kind)[0]
		# Record twin (bullet 0) at tick 0..total_ticks, freeze bullet 1 at tick 10 for T = 0.5s
		var twin_poses: Array[Transform2D] = []
		var frozen_poses: Array[Transform2D] = []
		for tick in total_ticks:
			if tick == 10:
				assert_true(v.bullet_add_status(1, _status(&"ice", freeze_sec, 0.0)))
			twin_poses.append(v.get_bullet_transform(0))
			frozen_poses.append(v.get_bullet_transform(1))
			factory.debug_advance_time(DT)
		# During the freeze (ticks 10..40), bullet 1 did not move or spin
		for tick in range(10, 10 + freeze_ticks + 1):
			assert_eq(frozen_poses[tick].origin, frozen_poses[10].origin, "%s held position at tick %d" % [kind, tick])
			assert_almost_eq(frozen_poses[tick].get_rotation(), frozen_poses[10].get_rotation(), 1e-5, "%s held rotation at tick %d" % [kind, tick])
		# After thaw (ticks 40..79), bullet 1 matches twin at tick - 30!
		for tick in range(10 + freeze_ticks, total_ticks):
			var expected: Transform2D = twin_poses[tick - freeze_ticks]
			var actual: Transform2D = frozen_poses[tick]
			assert_almost_eq(actual.origin, expected.origin, Vector2(0.01, 0.01), "%s delay law origin at tick %d" % [kind, tick])
			assert_almost_eq(actual.get_rotation(), expected.get_rotation(), 0.001, "%s delay law angle at tick %d" % [kind, tick])
		v.clear_all_bullets()


func test_freeze_and_thaw_never_jump_for_wobble_patterns_orbit_homing_and_curves() -> void:
	# Why the exact delay law cannot hold for these:
	# - Curves, time-phased wobble, and homing delay/duration read the volley-wide
	#   clock (`curves_elapsed_time`), which keeps ticking while one bullet is frozen.
	# - Homing and orbiting around a moving target see the target continue to move
	#   during the freeze.
	# In every one of them, freezing and thawing must stay continuous: no tick
	# around freeze or thaw moves farther than the bullet's fastest normal tick.
	var target := Node2D.new()
	target.position = Vector2(240, 0)
	add(target)

	var cases := ["wobble_time", "wobble_dist", "pattern", "orbit_still", "orbit_moving", "homing", "curves"]
	for kind in cases:
		target.position = Vector2(120, 0)
		var d := _bullet_data(1, 180.0, 10.0)
		d.transforms = [Transform2D(0.0, Vector2.ZERO)]
		var pattern_curve: Curve2D = null
		match kind:
			"wobble_time":
				var w := BulletWobbleData2D.new()
				w.amplitude = 40.0
				w.frequency_hz = 3.0
				d.shared_bullet_wobble_data = w
			"wobble_dist":
				var w := BulletWobbleData2D.new()
				w.amplitude = 40.0
				w.frequency_hz = 3.0
				w.distance_phased = true
				d.shared_bullet_wobble_data = w
			"pattern":
				pattern_curve = Curve2D.new()
				pattern_curve.add_point(Vector2(0, 0))
				pattern_curve.add_point(Vector2(40, 30))
				pattern_curve.add_point(Vector2(80, 0))
			"orbit_still", "orbit_moving":
				d.transforms = [Transform2D(0.0, Vector2(40, 0))] # 80 px from target at (120, 0)
				d.homing_take_control_of_texture_rotation = true
			"homing":
				d.homing_take_control_of_texture_rotation = true
				d.homing_smoothing = 6.0
			"curves":
				var c := BulletCurvesData2D.new()
				c.y_direction_curve = H.make_flat_curve(0.4)
				c.movement_speed_curve = H.make_flat_curve(180.0)
				d.shared_bullet_curves_data = c

		var v := factory.spawn_volley(d)
		if pattern_curve != null:
			v.all_bullets_set_movement_pattern_from_curve(pattern_curve, false, true)
		if kind == "orbit_still" or kind == "orbit_moving":
			v.shared_homing_deque_push_back_node2d_target(target)
			v.bullet_enable_orbiting(0, 80.0, BulletVolley2D.OrbitRight, BulletVolley2D.FaceOrbitingDirection)
		elif kind == "homing":
			v.shared_homing_deque_push_back_node2d_target(target)

		var max_normal_step := 0.0
		var max_thaw_step := 0.0
		var prev := v.get_bullet_transform(0).origin
		for tick in 80:
			if kind == "orbit_moving":
				target.position += Vector2(1.5, 0.0) # 90 px/s target motion
			if tick == 20:
				assert_true(v.bullet_add_status(0, _status(&"ice", 20 * DT, 0.0)))
			factory.debug_advance_time(DT)
			var now := v.get_bullet_transform(0).origin
			var step := now.distance_to(prev)
			prev = now
			if tick < 20:
				max_normal_step = maxf(max_normal_step, step)
			elif tick >= 20 and tick < 40:
				assert_eq(step, 0.0, "%s froze at tick %d" % [kind, tick])
			else:
				max_thaw_step = maxf(max_thaw_step, step)
		# Tolerance accounts for normal speed + target motion (<= 1.05x fastest normal step + 0.5 px)
		assert_lte(max_thaw_step, maxf(max_normal_step, 180.0 * DT) * 1.05 + 0.5, "%s had no jump around thaw (normal=%.3f, thaw=%.3f)" % [kind, max_normal_step, max_thaw_step])
		v.clear_all_bullets()


# ---- 3. Pace 0.5 / 2, stacking, zone field, continuous_collision -------------


func test_pace_scales_way_multiplies_with_statuses_and_zone_and_keeps_readouts() -> void:
	var v := quick_volley(4, 120.0, 10.0) # 2 px/tick
	var half := _status(&"half", 0.5, 0.5)
	var fast := _status(&"fast", 0.5, 2.0)
	var extra_half := _status(&"half2", 0.5, 0.5)

	v.bullet_add_status(1, half)
	v.bullet_add_status(2, fast)
	v.bullet_add_status(3, half)
	v.bullet_add_status(3, extra_half) # 0.5 * 0.5 = 0.25

	# Stored speed and velocity readouts stay untouched
	for i in 4:
		assert_almost_eq(v.get_bullet_speed(i), 120.0, 0.001, "stored speed unchanged")
		assert_almost_eq(v.get_bullet_velocity(i), Vector2(120.0, 0.0), Vector2(0.01, 0.01), "stored velocity unchanged")

	var start := origins(v)
	step_factory(30) # 0.5 s
	var end_p := origins(v)
	assert_almost_eq(end_p[0].x - start[0].x, 60.0, 0.05, "twin: 1x")
	assert_almost_eq(end_p[1].x - start[1].x, 30.0, 0.05, "pace 0.5: half the way")
	assert_almost_eq(end_p[2].x - start[2].x, 120.0, 0.05, "pace 2.0: double the way")
	assert_almost_eq(end_p[3].x - start[3].x, 15.0, 0.05, "0.5 * 0.5 = 0.25")

	# After status ends, all resume at 120 px/s without a jump
	var after_end := origins(v)
	step_factory(10)
	var resumed := origins(v)
	for i in 4:
		assert_almost_eq(resumed[i].x - after_end[i].x, 20.0, 0.05, "bullet %d resumed at 1x" % i)

	# Multiplies with a BulletZone2D field's speed_scale
	var zone := make_zone(Vector2.ZERO, 2000.0, BulletZone2D.RESPONSE_LET_THROUGH)
	zone.speed_scale = 0.5
	var vz := quick_volley(1, 240.0, 10.0) # 4 px/tick base
	vz.bullet_add_status(0, _status(&"s", 1.0, 0.5)) # 0.5 * 0.5 = 0.25 -> 1 px/tick
	var z0 := vz.get_bullet_transform(0).origin
	await idle(10)
	assert_almost_eq(vz.get_bullet_transform(0).origin.x - z0.x, 10.0, 0.1, "status pace multiplies zone field speed_scale")


func test_continuous_collision_at_varied_paces_matches_half_pixel_walk() -> void:
	# Place a thin 6 px wall at x = 60, bullets start at x = 0 with base speed
	# 1200 px/s (20 px/tick): pace 0.5 -> 10 px/tick, pace 1 -> 20 px/tick,
	# pace 3 -> 60 px/tick. All three must hit the thin wall just like a slow walk.
	var wall := make_area(Vector2(60, 0), Vector2(6, 200), 4)
	await idle(2)

	for pace: float in [0.5, 1.0, 3.0]:
		var hits := [0]
		var on_hit := func(_a: Area2D, _v: BulletVolley2D, _i: int) -> void: hits[0] += 1
		factory.area_entered.connect(on_hit)
		var d := _bullet_data(1, 1200.0, 5.0)
		d.transforms = [Transform2D(0.0, Vector2.ZERO)]
		d.continuous_collision = true
		d.bullet_max_collision_count = 1
		d.collision_shape = H.make_circle_shape(4.0)
		d.set_collision_mask_from_array([3]) # layer value 4
		var v := factory.spawn_volley(d)
		if pace != 1.0:
			v.bullet_add_status(0, _status(&"p", 5.0, pace))
		await idle(15)
		factory.area_entered.disconnect(on_hit)
		assert_eq(hits[0], 1, "continuous_collision hit thin wall at pace %.1f" % pace)
		assert_false(v.is_bullet_status_enabled(0), "bullet consumed on hit at pace %.1f" % pace)
	assert_not_null(wall)


# ---- 4. Frozen bullet interactions (hit, graze, clash, expiry, culling) ------


func test_frozen_bullet_hit_grazed_clashes_expires_and_survives_culling() -> void:
	# Enable collision culling aggressively so the frozen bullet sleeps while empty
	factory.collision_culling_enabled = true
	factory.collision_culling_min_bullets = 0
	factory.collision_culling_margin = 16.0

	var d := _bullet_data(3, 120.0, 0.5) # 0.5 s lifetime
	d.transforms = H.transforms_at([Vector2(0, 0), Vector2(0, 120), Vector2(0, 240)])
	d.set_collision_mask_from_array([3]) # layer value 4
	d.bullet_max_collision_count = 1
	var v := factory.spawn_volley(d)
	v.all_bullets_add_status(_status(&"ice", 5.0, 0.0))

	# Graze target starts far away, then walks into bullet 1's graze ring
	var grazed := [0]
	factory.bullet_grazed.connect(func(_t: Node2D, _v: BulletVolley2D, i: int, _z: GrazeZone2D, _r: int) -> void:
		if i == 1:
			grazed[0] += 1)
	var player := make_graze_target(Vector2(500, 120), &"frozen_graze")
	v.graze_set_zones([H.make_graze_zone([30.0])], &"frozen_graze")

	# Clash armed on bullet 2 (and whole volley)
	var clashed := [0]
	factory.bullet_clashed.connect(func(_v: BulletVolley2D, i: int, _o: Object, _oi: int, _at: Vector2) -> void:
		if i == 2:
			clashed[0] += 1)
	var c := BulletClash2D.new()
	c.response = BulletClash2D.CLASH_REPORT
	v.clash_join(c)

	# Let culling put shapes to sleep for a few ticks
	await idle(5)

	# Walk an area into frozen bullet 0 -> wakes shape from culling & hits it!
	var hits := [0]
	factory.area_entered.connect(func(_a: Area2D, _v: BulletVolley2D, i: int) -> void:
		if i == 0:
			hits[0] += 1)
	var walker := make_area(Vector2(100, 0), Vector2(20, 20), 4)
	await idle(2)
	walker.position = Vector2(0, 0) # walks right onto frozen bullet 0
	# Walk graze target onto bullet 1
	player.position = Vector2(10, 120)
	# Spawn a bullet that flies onto frozen bullet 2
	var hitter := quick_volley(1, 0.0, 5.0)
	hitter.set_bullet_transform(0, Transform2D(0.0, Vector2(0, 240)))
	hitter.clash_join(c)

	await idle(4)
	assert_eq(hits[0], 1, "frozen bullet was hit by walking target (even under culling)")
	assert_false(v.is_bullet_status_enabled(0), "hit killed frozen bullet 0")
	assert_eq(grazed[0], 1, "frozen bullet 1 was grazed")
	assert_gt(clashed[0], 0, "frozen bullet 2 clashed")
	assert_eq(v.get_bullet_transform(1).origin, Vector2(0, 120), "bullet 1 stayed frozen")

	# Lifetime still runs on while frozen (0.5 s = 30 ticks total; ~11 elapsed so far)
	await idle(25)
	assert_false(v.is_bullet_status_enabled(1), "frozen bullet 1 expired on time")
	assert_false(v.is_bullet_status_enabled(2), "frozen bullet 2 expired on time")


# ---- 5. Formation and escort immunity (Contract 4) ---------------------------


func test_formation_and_escort_bullets_ignore_pace_until_on_their_own() -> void:
	# Formation bullet keeps its seat at pace 0, then freezes when launched
	var form := BulletFormation2D.new()
	form.position = Vector2(0, 0)
	form.radius = 50.0
	form.orbit_speed_degrees = 180.0
	form.slot_count = 2
	add(form)
	var vf := quick_volley(2, 120.0, 10.0)
	form.join(vf)
	vf.all_bullets_add_status(_status(&"ice", 5.0, 0.0))
	await idle(10) # seat & orbit
	var p_before := vf.get_bullet_transform(0).origin
	await idle(10)
	assert_gt(vf.get_bullet_transform(0).origin.distance_to(p_before), 5.0, "held formation bullet keeps orbiting despite pace 0")
	form.launch()
	await idle(1)
	var p_launched := vf.get_bullet_transform(0).origin
	await idle(5)
	assert_eq(vf.get_bullet_transform(0).origin, p_launched, "once on its own, pace 0 freezes it")

	# Escort bullet keeps riding its leader at pace 0, then freezes on leave_escort
	var leader := quick_volley(1, 180.0, 10.0)
	var esc := quick_volley(1, 120.0, 10.0)
	var cfg := BulletEscort2D.new()
	cfg.spin_speed_degrees = 0.0
	assert_eq(esc.escort_bullets(leader, cfg, PackedInt32Array([0]), PackedVector2Array([Vector2(0, 30)])), 1)
	esc.bullet_add_status(0, _status(&"ice", 5.0, 0.0))
	var e0 := esc.get_bullet_transform(0).origin
	await idle(10)
	assert_gt(esc.get_bullet_transform(0).origin.x - e0.x, 20.0, "riding escort keeps following leader despite pace 0")
	esc.leave_escort()
	var e_left := esc.get_bullet_transform(0).origin
	await idle(5)
	assert_eq(esc.get_bullet_transform(0).origin, e_left, "once on its own, pace 0 freezes it")


# ---- 6. Emitter fire_rate_scale (Contract 5) ---------------------------------


func test_emitter_fire_rate_scale_slows_speeds_up_and_stops_without_catchup() -> void:
	var child_tpl := make_spawner(H.make_volley_data(1, 0.0, 0.5))
	child_tpl.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	child_tpl.helper_bullets_amount = 1
	child_tpl.helper_ring_radius = 0.0
	var shots := [0]
	var emitted_volleys: Array = []
	child_tpl.volley_fired.connect(func(ev: BulletVolley2D, _n: int) -> void:
		shots[0] += 1
		emitted_volleys.append(ev))

	var em := BulletEmitterData2D.new()
	em.interval_sec = 0.2
	em.start_delay_sec = 0.2

	# 1. fire_rate_scale = 0.0: fires nothing while frozen and does NOT catch up
	var v0 := quick_volley(1, 0.0, 10.0)
	v0.emitter_set(em, child_tpl)
	v0.bullet_add_status(0, _status(&"mute", 1.0, 1.0))
	var mute := _status(&"mute", 1.0, 1.0)
	mute.fire_rate_scale = 0.0
	v0.bullet_clear_status(0)
	v0.bullet_add_status(0, mute)
	await idle(60) # full 1.0 s while muted
	assert_eq(shots[0], 0, "fired nothing while fire_rate_scale == 0")
	# Status just ended: start_delay_sec = 0.2 s still remains -> no immediate burst!
	await idle(6) # 0.1 s after thaw
	assert_eq(shots[0], 0, "did not catch up after thaw")
	await idle(8) # past 0.2 s after thaw
	assert_eq(shots[0], 1, "fired exactly once after its remaining delay")
	v0.clear_all_bullets()

	# 2. fire_rate_scale = 0.5 vs 2.0 over 1.0 s
	shots[0] = 0
	var v_slow := quick_volley(1, 0.0, 10.0)
	v_slow.emitter_set(em, child_tpl)
	var slow := _status(&"slow_gun", 5.0, 1.0)
	slow.fire_rate_scale = 0.5
	v_slow.bullet_add_status(0, slow)
	await idle(61) # 1.0 s -> effective 0.5 s -> shots at 0.4s and 0.8s = 2 shots
	var slow_shots: int = shots[0]
	v_slow.clear_all_bullets()

	shots[0] = 0
	emitted_volleys.clear()
	var v_fast := quick_volley(1, 0.0, 10.0)
	v_fast.emitter_set(em, child_tpl)
	var fast := _status(&"fast_gun", 5.0, 1.0)
	fast.fire_rate_scale = 2.0
	v_fast.bullet_add_status(0, fast)
	await idle(61) # 1.0 s -> effective 2.0 s -> 9..10 shots
	var fast_shots: int = shots[0]
	assert_gt(emitted_volleys.size(), 0, "emitter fired child volleys")
	for child_v in emitted_volleys:
		if is_instance_valid(child_v) and not (child_v as BulletVolley2D).is_pooled():
			assert_eq((child_v as BulletVolley2D).bullet_get_statuses(0), [] as Array[BulletStatus2D], "emitted bullets inherit no statuses")
	v_fast.clear_all_bullets()

	assert_eq(slow_shots, 2, "half fire rate -> 2 shots in 1 s")
	assert_between(fast_shots, 9, 10, "double fire rate -> ~10 shots in 1 s")


# ---- 7. Rules 7..10: bullet_end, explosions, early ends, silent drops --------


func test_timed_endings_fly_on_destroy_and_split_plus_explosions_and_event_log() -> void:
	factory.debug_set_bullet_event_log_enabled(true)
	factory.is_debugger_enabled = true

	var exp_fly := BulletExplosion2D.new()
	exp_fly.radius = 20.0
	var exp_dest := BulletExplosion2D.new()
	exp_dest.radius = 20.0
	var exp_split := BulletExplosion2D.new()
	exp_split.radius = 20.0

	var events: Array = []
	factory.bullet_status_ended.connect(func(_v: BulletVolley2D, i: int, s: BulletStatus2D) -> void:
		events.append(["ended", i, s.status_name]))
	factory.exploded.connect(func(e: BulletExplosion2D, at: Vector2) -> void:
		events.append(["exploded", e, at]))
	var splits: Array = []
	factory.bullet_split.connect(func(pos: Vector2, _cause: int, children: BulletVolley2D, depth: int) -> void:
		splits.append([pos, children, depth]))

	var s_fly := _status(&"fly", 0.2, 0.0)
	s_fly.end_explosion = exp_fly
	s_fly.bullet_end = BulletStatus2D.BULLET_END_FLY_ON

	var s_dest := _status(&"dest", 0.2, 0.0)
	s_dest.end_explosion = exp_dest
	s_dest.bullet_end = BulletStatus2D.BULLET_END_DESTROY

	var stage := BulletSplitStage2D.new()
	stage.count = 3
	stage.spread_degrees = 90.0
	var split_data := BulletSplitData2D.new()
	split_data.stages = [stage]
	var s_split := _status(&"shatter", 0.2, 0.0)
	s_split.end_explosion = exp_split
	s_split.bullet_end = BulletStatus2D.BULLET_END_SPLIT
	s_split.bullet_split = split_data

	var d := _bullet_data(3, 120.0, 10.0)
	d.transforms = [
		Transform2D(0.0, Vector2(10, 0)),
		Transform2D(0.0, Vector2(10, 50)),
		Transform2D(PI * 0.5, Vector2(10, 100)), # flying +Y
	]
	var v := factory.spawn_volley(d)
	v.bullet_add_status(0, s_fly)
	v.bullet_add_status(1, s_dest)
	v.bullet_add_status(2, s_split)

	await idle(15) # > 0.2 s
	assert_true(v.is_bullet_status_enabled(0), "BULLET_END_FLY_ON stays alive")
	assert_false(v.is_bullet_status_enabled(1), "BULLET_END_DESTROY leaves")
	assert_false(v.is_bullet_status_enabled(2), "BULLET_END_SPLIT leaves")

	# Event log records cause "status" for Destroy and "split" for Split
	var log_rows: Array = factory.debug_get_bullet_event_log()
	var causes_by_bullet := {}
	for row in log_rows:
		if row["kind"] == "disable" and int(row["volley"]) == v.get_instance_id():
			causes_by_bullet[int(row["bullet"])] = String(row["cause"])
	assert_eq(causes_by_bullet.get(1, ""), "status", "Destroy cause is 'status'")
	assert_eq(causes_by_bullet.get(2, ""), "split", "Split cause is 'split'")

	# All three end_explosions fired (and after their bullet_status_ended)
	assert_eq(events.filter(func(e: Array) -> bool: return e[0] == "ended").size(), 3)
	assert_eq(events.filter(func(e: Array) -> bool: return e[0] == "exploded").size(), 3)
	assert_eq(events[0][0], "ended", "signal fires before explosion")

	# Split spawned 3 children at bullet 2's frozen pose, centered on its +Y flight direction, with no statuses
	assert_eq(splits.size(), 1, "one split volley")
	var children: BulletVolley2D = splits[0][1]
	assert_eq(children.get_amount_bullets(), 3)
	assert_eq(splits[0][0], Vector2(10, 100), "split at bullet 2's frozen pose")
	assert_eq(splits[0][2], 1, "depth 1 (from stage 0)")
	var mid_dir := children.get_bullet_direction(1)
	assert_almost_eq(mid_dir, Vector2.DOWN, Vector2(0.01, 0.01), "centered on bullet 2's flight direction")
	for c in 3:
		assert_eq(children.bullet_get_statuses(c), [] as Array[BulletStatus2D], "split children inherit no statuses")

	# Also verify BULLET_END_SPLIT with explicit stage.child_data
	var custom_child := _bullet_data(1, 250.0, 5.0)
	var stage2 := BulletSplitStage2D.new()
	stage2.count = 2
	stage2.spread_degrees = 30.0
	stage2.speed_mode = BulletSplitStage2D.SPEED_FROM_SPAWN_DATA
	stage2.child_data = custom_child
	var split_data2 := BulletSplitData2D.new()
	split_data2.stages = [stage2]
	var s_split2 := _status(&"shatter_custom", 0.1, 0.0)
	s_split2.bullet_end = BulletStatus2D.BULLET_END_SPLIT
	s_split2.bullet_split = split_data2
	var v_custom := quick_volley(1, 60.0, 10.0)
	v_custom.bullet_add_status(0, s_split2)
	await idle(10)
	assert_eq(splits.size(), 2, "second split fired with explicit child_data")
	var custom_children: BulletVolley2D = splits[1][1]
	assert_eq(custom_children.get_amount_bullets(), 2)
	assert_almost_eq(custom_children.get_bullet_speed(0), 250.0, 0.1, "used stage.child_data speed")

	factory.debug_set_bullet_event_log_enabled(false)
	factory.is_debugger_enabled = false


func test_early_end_fires_signal_only_no_explosion_no_bullet_end() -> void:
	var exp_end := BulletExplosion2D.new()
	var s1 := _status(&"ice", 5.0, 0.0)
	s1.end_explosion = exp_end
	s1.bullet_end = BulletStatus2D.BULLET_END_DESTROY
	var s2 := _status(&"fire", 5.0, 1.0)
	s2.ends_statuses = PackedStringArray(["ice"])

	var exploded := [0]
	var ended_names: Array = []
	factory.exploded.connect(func(_e: BulletExplosion2D, _at: Vector2) -> void: exploded[0] += 1)
	factory.bullet_status_ended.connect(func(_v: BulletVolley2D, _i: int, s: BulletStatus2D) -> void: ended_names.append(s.status_name))

	var v := quick_volley(2, 100.0, 10.0)
	v.bullet_add_status(0, s1)
	v.bullet_add_status(1, s1)
	# Early end by script
	assert_true(v.bullet_clear_status(0, &"ice"))
	# Early end by ends_statuses
	assert_true(v.bullet_add_status(1, s2))
	await idle(3)
	assert_eq(ended_names, [&"ice", &"ice"], "signal came for both early ends")
	assert_eq(exploded[0], 0, "no end_explosion on early end")
	assert_true(v.is_bullet_status_enabled(0) and v.is_bullet_status_enabled(1), "no bullet_end on early end")


func test_death_explosion_only_on_hit_or_clash_and_silent_drops() -> void:
	handle_events(factory)
	var blast := BulletExplosion2D.new()
	blast.radius = 25.0
	var s := _status(&"volatile", 10.0, 1.0)
	s.death_explosion = blast

	var blasts := [0]
	var ended := [0]
	factory.exploded.connect(func(e: BulletExplosion2D, _at: Vector2) -> void:
		if e == blast:
			blasts[0] += 1)
	factory.bullet_status_ended.connect(func(_v: BulletVolley2D, _i: int, _s: BulletStatus2D) -> void: ended[0] += 1)

	# 1. Hit kills bullet -> death_explosion goes off, no status_ended signal
	make_wall(Vector2(40, 0), Vector2(20, 40), 4)
	await idle(2)
	var d_hit := _bullet_data(1, 300.0, 5.0)
	d_hit.transforms = [Transform2D(0.0, Vector2.ZERO)]
	d_hit.set_collision_mask_from_array([3])
	d_hit.bullet_max_collision_count = 1
	var v_hit := factory.spawn_volley(d_hit)
	v_hit.bullet_add_status(0, s)
	await idle(12)
	assert_false(v_hit.is_bullet_status_enabled(0), "hit killed bullet")
	assert_eq(blasts[0], 1, "death_explosion went off on hit")
	assert_eq(ended[0], 0, "leaving drops statuses without a signal")

	# 2. Clear, despawn, expiry, pickup conversion, disable_bullet -> NO death_explosion, NO signal
	var v_clear := quick_volley(2, 0.0, 5.0)
	v_clear.all_bullets_add_status(s)
	v_clear.disable_bullet(0)
	v_clear.clear_bullet(1)
	assert_false(v_clear.bullet_has_status(0, &"volatile"))

	# Woken bullet starts without any status
	var v_park := quick_volley(1, 0.0, 5.0)
	v_park.is_auto_pooling_enabled = false
	v_park.bullet_add_status(0, s)
	v_park.disable_bullet(0)
	v_park.enable_bullet(0)
	assert_false(v_park.bullet_has_status(0, &"volatile"), "woken bullet starts clean")

	# Expiry
	var v_exp := quick_volley(1, 0.0, 0.1)
	v_exp.bullet_add_status(0, s)
	await idle(10)

	# Despawn
	factory.despawn_bounds_rect = Rect2(-50, -50, 100, 100)
	factory.despawn_bounds_enabled = true
	var v_desp := quick_volley(1, 1200.0, 5.0)
	v_desp.bullet_add_status(0, s)
	await idle(10)
	factory.despawn_bounds_enabled = false

	# Pickup conversion: no death_explosion, pickup inherits no status
	var v_pick := quick_volley(1, 0.0, 5.0)
	v_pick.bullet_add_status(0, s)
	var collector := Node2D.new()
	collector.position = Vector2(500, 0)
	add(collector)
	var pdata := BulletPickupData2D.new()
	factory.convert_all_bullets_to_pickups(pdata, collector)
	await idle(3)
	for active_v in factory.get_active_volleys():
		if (active_v as BulletVolley2D).is_pickup_volley():
			assert_eq((active_v as BulletVolley2D).bullet_get_statuses(0), [] as Array[BulletStatus2D], "pickups inherit none")

	assert_eq(blasts[0], 1, "death_explosion did NOT fire on clear, disable, expiry, despawn, or pickup")
	assert_eq(ended[0], 0, "none of those emitted bullet_status_ended")


func test_handler_variants_on_status_ended() -> void:
	var exp := BulletExplosion2D.new()
	var s_dest := _status(&"boom", 0.1, 0.0)
	s_dest.end_explosion = exp
	s_dest.bullet_end = BulletStatus2D.BULLET_END_DESTROY

	var blasts := [0]
	factory.exploded.connect(func(_e: BulletExplosion2D, _at: Vector2) -> void: blasts[0] += 1)

	# Variant A: handler disables bullet -> vetoes explosion and bullet_end
	var v1 := quick_volley(1, 0.0, 10.0)
	v1.is_auto_pooling_enabled = false
	v1.bullet_add_status(0, s_dest)
	var c1 := func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		if v == v1:
			v.disable_bullet(i)
	factory.bullet_status_ended.connect(c1)
	await idle(10)
	factory.bullet_status_ended.disconnect(c1)
	assert_eq(blasts[0], 0, "handler disabling bullet vetoed end_explosion")

	# Variant B: handler disables + wakes bullet (new life) -> vetoes explosion and bullet_end
	var v2 := quick_volley(1, 0.0, 10.0)
	v2.is_auto_pooling_enabled = false
	v2.bullet_add_status(0, s_dest)
	var c2 := func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		if v == v2:
			v.disable_bullet(i)
			v.enable_bullet(i)
	factory.bullet_status_ended.connect(c2)
	await idle(10)
	factory.bullet_status_ended.disconnect(c2)
	assert_eq(blasts[0], 0, "new life vetoed end_explosion")
	assert_true(v2.is_bullet_status_enabled(0), "new life stayed alive")

	# Variant C: handler gives the same status again on Fly On -> keeps running
	var s_re := _status(&"re", 0.1, 0.0)
	var v3 := quick_volley(1, 100.0, 10.0)
	v3.bullet_add_status(0, s_re)
	var reapplied := [0]
	var c3 := func(v: BulletVolley2D, i: int, s: BulletStatus2D) -> void:
		if v == v3 and reapplied[0] == 0:
			reapplied[0] += 1
			v.bullet_add_status(i, s)
	factory.bullet_status_ended.connect(c3)
	await idle(8)
	factory.bullet_status_ended.disconnect(c3)
	assert_eq(reapplied[0], 1)
	assert_true(v3.bullet_has_status(0, &"re"), "re-applied status stayed active")

	# Variant D: handler frees volley (queue_free) and calls reset_deferred
	var v4 := quick_volley(1, 0.0, 10.0)
	v4.bullet_add_status(0, s_dest)
	var c4 := func(v: BulletVolley2D, _i: int, _s: BulletStatus2D) -> void:
		if v == v4:
			v.queue_free()
			factory.reset_deferred()
	factory.bullet_status_ended.connect(c4)
	await idle(10)
	factory.bullet_status_ended.disconnect(c4)
	assert_false(is_instance_valid(v4), "freed volley gone cleanly")
	assert_eq(factory.get_active_bullet_count(), 0, "reset_deferred ran cleanly")

	# Variant E: handler frees owning spawner (queue_free)
	var sp := make_spawner(_bullet_data(1, 0.0, 10.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.helper_ring_radius = 0.0
	var fired_sp: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: fired_sp.append(v))
	assert_true(sp.shoot_once())
	var v5: BulletVolley2D = fired_sp[0]
	var sp_freed := [false]
	sp.bullet_status_ended.connect(func(_v: BulletVolley2D, _i: int, _s: BulletStatus2D) -> void:
		sp_freed[0] = true
		sp.queue_free())
	v5.bullet_add_status(0, s_dest)
	await idle(10)
	assert_true(sp_freed[0], "spawner handler ran")
	assert_false(is_instance_valid(sp), "spawner freed cleanly")

	# Variant F: handler frees an isolated factory (queue_free)
	var f2 := BulletFactory2D.new()
	add(f2)
	var v6 := f2.spawn_volley(_bullet_data(1, 0.0, 10.0))
	var f2_freed := [false]
	f2.bullet_status_ended.connect(func(_v: BulletVolley2D, _i: int, _s: BulletStatus2D) -> void:
		f2_freed[0] = true
		f2.queue_free())
	v6.bullet_add_status(0, s_dest)
	await idle(10)
	assert_true(f2_freed[0], "factory handler ran")
	assert_false(is_instance_valid(f2), "factory freed cleanly")


func test_status_bursts_thrown_at_bullet_in_bullet_size() -> void:
	var burst := LookBurst2D.new()
	burst.every_sec = 0.1
	burst.flash_sec = 0.5
	var layer := LookParticles2D.new()
	burst.layers = [layer]
	var s := _status(&"spark", 0.35, 1.0)
	s.bursts = [burst]
	var d := _bullet_data(1, 0.0, 5.0)
	d.texture_size = Vector2(40, 40)
	d.transforms = [Transform2D(0.0, Vector2(123, 45))]
	var v := factory.spawn_volley(d)
	v.bullet_add_status(0, s)
	await idle(10)
	var stats: Dictionary = factory.debug_get_look_stats()
	assert_gt(int(stats.get("ghosts", 0)), 0, "status burst created look ghosts at the bullet")
	var drawn: Array = stats.get("drawn", [])
	assert_gt(drawn.size(), 0, "ghost block drawn")
	var mm: MultiMesh = drawn[0].get("multimesh", null)
	assert_not_null(mm, "ghost multimesh present")
	var buf: PackedFloat32Array = mm.buffer
	assert_gte(buf.size(), 16, "ghost buffer populated")
	# MultiMesh 2D buffer (stride 16): [axis_x.x, axis_y.x, spare.x, origin.x, axis_x.y, axis_y.y, spare.y, origin.y, ...]
	assert_almost_eq(Vector2(buf[3], buf[7]), Vector2(123, 45), Vector2(0.5, 0.5), "burst thrown at the bullet's position")
	assert_almost_eq(Vector2(buf[0], buf[4]).length(), 40.0, 1.0, "burst sized to the bullet")


# ---- 8. World time controls (Contract 12) ------------------------------------


func test_world_time_controls_hold_or_scale_status_clocks() -> void:
	var s := _status(&"hold", 0.5, 0.0)
	var d1 := _bullet_data(1, 100.0, 10.0)
	d1.set_collision_mask_from_array([3]) # bit 4
	var d2 := _bullet_data(1, 100.0, 10.0)
	d2.set_collision_mask_from_array([4]) # bit 8
	var v1 := factory.spawn_volley(d1)
	var v2 := factory.spawn_volley(d2)
	v1.bullet_add_status(0, s)
	v2.bullet_add_status(0, s)

	# 1. Paused factory holds clocks
	factory.set_is_factory_processing_bullets(false)
	await idle(20)
	assert_almost_eq(v1.bullet_get_status_time_left(0, &"hold"), 0.5, 0.001, "paused factory holds clock")
	factory.set_is_factory_processing_bullets(true)

	# 2. time_scale 0 holds clocks
	factory.time_scale = 0.0
	await idle(20)
	assert_almost_eq(v1.bullet_get_status_time_left(0, &"hold"), 0.5, 0.001, "time_scale 0 holds clock")
	factory.time_scale = 1.0

	# 3. hit_stop holds clocks
	factory.hit_stop(0.25)
	await idle(12) # inside hit-stop
	assert_almost_eq(v1.bullet_get_status_time_left(0, &"hold"), 0.5, 0.001, "hit_stop holds clock")
	factory.cancel_hit_stop()

	# 4. set_time_scale_for_mask slows/holds only matching mask
	factory.set_time_scale_for_mask(4, 0.0)
	await idle(15) # 0.25 s passes for v2, 0 for v1
	assert_almost_eq(v1.bullet_get_status_time_left(0, &"hold"), 0.5, 0.001, "mask time_scale 0 held v1")
	assert_almost_eq(v2.bullet_get_status_time_left(0, &"hold"), 0.25, 0.03, "v2 ran on at full speed")
	factory.clear_time_scales_for_masks()

	# 5. Volley own time_scale 0 holds clock; parked volley has no running statuses
	v1.set_time_scale(0.0)
	await idle(15)
	assert_almost_eq(v1.bullet_get_status_time_left(0, &"hold"), 0.5, 0.001, "volley time_scale 0 held v1")
	v1.set_time_scale(1.0)
	v1.is_auto_pooling_enabled = false
	v1.disable_bullet(0)
	assert_true(v1.is_parked(), "volley parked")
	assert_false(v1.bullet_add_status(0, s), "parked bullet rejects status")
	await idle(10)
	assert_false(v1.bullet_has_status(0, &"hold"), "parked volley holds no active status")


# ---- 9. Pool neutrality & weakref release ------------------------------------


func _apply_temp_status(v: BulletVolley2D) -> WeakRef:
	var temp := _status(&"temp", 5.0, 0.25)
	v.all_bullets_add_status(temp)
	return weakref(temp)


func test_pool_neutrality_and_status_reference_release() -> void:
	var d := _bullet_data(2, 120.0, 10.0)
	var v1 := factory.spawn_volley(d)
	var wr := _apply_temp_status(v1)
	await idle(2)
	v1.clear_all_bullets()
	assert_true(v1.is_pooled())
	assert_null(wr.get_ref(), "pooled volley keeps no reference to BulletStatus2D")

	# Reused volley flies identically to a cold volley
	var reused := factory.spawn_volley(d)
	assert_same(reused, v1, "reused from pool")
	var cold := factory.spawn_volley(d)
	assert_eq(reused.bullet_get_statuses(0), [] as Array[BulletStatus2D])
	assert_eq(reused.bullet_get_status_speed_scale(0), 1.0)
	step_factory(15)
	assert_eq(origins(reused), origins(cold), "reused volley flies identically to cold volley")


# ---- 10. Signal routing (spawner vs factory vs orphan) -----------------------


func test_signal_routing_spawner_factory_and_orphan() -> void:
	var sp := make_spawner(_bullet_data(1, 0.0, 10.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.helper_ring_radius = 0.0
	var sp_started := []
	var sp_ended := []
	var f_started := []
	var f_ended := []
	factory.bullet_status_started.connect(func(v: BulletVolley2D, i: int, s: BulletStatus2D) -> void: f_started.append([v, i, s]))
	factory.bullet_status_ended.connect(func(v: BulletVolley2D, i: int, s: BulletStatus2D) -> void: f_ended.append([v, i, s]))

	# 1. Spawner has nothing connected -> falls through to factory
	var fired := []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: fired.append(v))
	assert_true(sp.shoot_once())
	var v1: BulletVolley2D = fired.pop_back()
	var s := _status(&"tag", 0.1, 1.0)
	v1.bullet_add_status(0, s)
	await idle(10)
	assert_eq(f_started.size(), 1, "fell through to factory (started)")
	assert_eq(f_ended.size(), 1, "fell through to factory (ended)")

	# 2. Spawner connected -> spawner ONLY, factory stays silent
	f_started.clear()
	f_ended.clear()
	sp.bullet_status_started.connect(func(v: BulletVolley2D, i: int, st: BulletStatus2D) -> void: sp_started.append([v, i, st]))
	sp.bullet_status_ended.connect(func(v: BulletVolley2D, i: int, st: BulletStatus2D) -> void: sp_ended.append([v, i, st]))
	assert_true(sp.shoot_once())
	var v2: BulletVolley2D = fired.pop_back()
	v2.bullet_add_status(0, s)
	await idle(10)
	assert_eq(sp_started.size(), 1, "spawner heard started")
	assert_eq(sp_ended.size(), 1, "spawner heard ended")
	assert_eq(f_started.size(), 0, "factory silent when spawner connected")
	assert_eq(f_ended.size(), 0, "factory silent when spawner connected")

	# 3. Silent orphan (KEEP_FLYING) emits on neither
	sp.orphaned_volleys = BulletSpawner2D.ORPHANED_VOLLEYS_KEEP_FLYING
	assert_true(sp.shoot_once())
	var v3: BulletVolley2D = fired.pop_back()
	sp.free()
	await idle(1)
	v3.bullet_add_status(0, s)
	await idle(10)
	assert_eq(f_started.size(), 0, "silent orphan stays silent")
	assert_eq(f_ended.size(), 0, "silent orphan stays silent")


# ---- 11. Linear 10k scaling, half-pace steering/speed law, orbit StayLocked, ends_statuses re-entry


func test_10k_status_add_thaw_clear_stays_within_linear_time_budget() -> void:
	var d := _bullet_data(10000, 100.0, 10.0)
	var v := factory.spawn_volley(d)
	var ice := _status(&"ice", 0.05, 0.0)
	ice.fade_sec = 0.0

	var t0 := work_msec()
	assert_eq(v.all_bullets_add_status(ice), 10000)
	step_factory(4) # 3 ticks to expire + 1 tick to erase all 10k entries
	assert_eq(v.bullet_get_statuses(0).size(), 0, "all 10k thawed")
	assert_eq(v.all_bullets_add_status(ice), 10000)
	v.clear_all_bullets()
	var elapsed_ms := float(work_msec() - t0)
	# Quadratic O(n^2) takes ~175 ms CPU here; O(n) takes < 15 ms CPU.
	assert_lt(elapsed_ms, time_budget_ms(50.0), "10k add + thaw-erase + clear must stay linear (took %s ms)" % str(elapsed_ms))


func test_pace_half_matches_twin_at_half_time_for_acceleration_drag_and_homing() -> void:
	var half := _status(&"chill", 10.0, 0.5)

	# 1. Per-bullet acceleration: pace 0.5 for 2T (60 ticks) vs twin at T (30 ticks)
	var d_acc := _bullet_data(2, 100.0, 10.0)
	d_acc.shared_bullet_speed_data = H.make_speed(100.0, 500.0, 120.0)
	d_acc.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(0, 40))]
	var v_acc := factory.spawn_volley(d_acc)
	v_acc.bullet_add_status(1, half)
	step_factory(30)
	var twin_acc_pos := v_acc.get_bullet_transform(0).origin.x
	var twin_acc_spd := v_acc.get_bullet_speed(0)
	step_factory(30)
	var chill_acc_pos := v_acc.get_bullet_transform(1).origin.x
	var chill_acc_spd := v_acc.get_bullet_speed(1)
	assert_almost_eq(chill_acc_spd, twin_acc_spd, 0.5, "pace 0.5 speed after 2T matches twin after T (acceleration)")
	assert_almost_eq(chill_acc_pos, twin_acc_pos, 3.0, "pace 0.5 distance after 2T matches twin after T (acceleration)")
	v_acc.clear_all_bullets()

	# 2. Linear drag: pace 0.5 for 2T vs twin at T
	var d_drag := _bullet_data(2, 240.0, 10.0)
	d_drag.linear_drag = 1.5
	d_drag.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(0, 40))]
	var v_drag := factory.spawn_volley(d_drag)
	v_drag.bullet_add_status(1, half)
	step_factory(30)
	var twin_drag_pos := v_drag.get_bullet_transform(0).origin.x
	var twin_drag_spd := v_drag.get_bullet_speed(0)
	step_factory(30)
	var chill_drag_pos := v_drag.get_bullet_transform(1).origin.x
	var chill_drag_spd := v_drag.get_bullet_speed(1)
	assert_almost_eq(chill_drag_spd, twin_drag_spd, 2.0, "pace 0.5 speed after 2T matches twin after T (drag)")
	assert_almost_eq(chill_drag_pos, twin_drag_pos, 3.0, "pace 0.5 distance after 2T matches twin after T (drag)")
	v_drag.clear_all_bullets()

	# 3. Homing turn: pace 0.5 for 2T vs twin at T (position + heading)
	var target := Node2D.new()
	target.position = Vector2(200, 200)
	add(target)
	var d_home := _bullet_data(2, 180.0, 10.0)
	d_home.homing_smoothing = 2.0
	d_home.homing_take_control_of_texture_rotation = true
	d_home.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(0, 0))]
	var v_home := factory.spawn_volley(d_home)
	v_home.shared_homing_deque_push_back_node2d_target(target)
	v_home.bullet_add_status(1, half)
	step_factory(24)
	var twin_home_pos := v_home.get_bullet_transform(0).origin
	var twin_home_dir := v_home.get_bullet_direction(0)
	step_factory(24)
	var chill_home_pos := v_home.get_bullet_transform(1).origin
	var chill_home_dir := v_home.get_bullet_direction(1)
	assert_almost_eq(chill_home_dir, twin_home_dir, Vector2(0.05, 0.05), "pace 0.5 heading after 2T matches twin after T (homing)")
	assert_almost_eq(chill_home_pos, twin_home_pos, Vector2(4.0, 4.0), "pace 0.5 position after 2T matches twin after T (homing)")
	v_home.clear_all_bullets()


func test_frozen_rigid_stay_locked_orbit_does_not_jump_on_thaw() -> void:
	var center := Node2D.new()
	center.position = Vector2(0, 0)
	add(center)
	var d := _bullet_data(1, 180.0, 10.0)
	d.homing_take_control_of_texture_rotation = true
	d.homing_smoothing = 20.0
	d.transforms = [Transform2D(0.0, Vector2(60, 0))]
	var v := factory.spawn_volley(d)
	v.shared_homing_deque_push_back_node2d_target(center)
	v.bullet_enable_orbiting(0, 60.0, BulletVolley2D.OrbitRight, BulletVolley2D.FaceTarget, BulletVolley2D.FollowTarget, 0.0, BulletVolley2D.StayLocked, true)
	step_factory(5)
	assert_true(v.bullet_is_orbiting_locked(0), "locked onto rigid StayLocked orbit")

	# Freeze bullet, move center 300 px away while frozen, then thaw
	var ice := _status(&"ice", 0.2, 0.0)
	v.bullet_add_status(0, ice)
	var frozen_pos := v.get_bullet_transform(0).origin
	step_factory(6)
	center.position = Vector2(300, 0)
	step_factory(4)
	assert_eq(v.get_bullet_transform(0).origin, frozen_pos, "frozen bullet stayed still while center moved 300 px")

	# Step across thaw and verify no single tick jumps farther than a normal step (180/60 = 3 px)
	var prev := frozen_pos
	var max_step := 0.0
	for _k in 20:
		step_factory(1)
		var cur := v.get_bullet_transform(0).origin
		max_step = maxf(max_step, cur.distance_to(prev))
		prev = cur
	assert_lt(max_step, 10.0, "thawed StayLocked rigid orbiter did not jump 300 px (max_step=%s)" % str(max_step))


func test_ends_statuses_handler_clearing_new_status_skips_started_signal() -> void:
	var ice := _status(&"ice", 5.0, 0.0)
	var fire := _status(&"fire", 5.0, 1.0)
	fire.ends_statuses = PackedStringArray(["ice"])

	var v := quick_volley(1, 100.0, 10.0)
	v.bullet_add_status(0, ice)

	var log_events: Array = []
	factory.bullet_status_ended.connect(func(ev_v: BulletVolley2D, i: int, s: BulletStatus2D) -> void:
		log_events.append("ended:" + String(s.status_name))
		if ev_v == v and s == ice:
			v.bullet_clear_status(i, &"fire"))
	factory.bullet_status_started.connect(func(_v: BulletVolley2D, _i: int, s: BulletStatus2D) -> void:
		log_events.append("started:" + String(s.status_name)))

	v.bullet_add_status(0, fire)
	assert_false(v.bullet_has_status(0, &"fire"), "fire was cleared by ice's ended handler")
	assert_eq(log_events, ["ended:ice"], "unannounced fire emits neither ended nor started")

	# Sibling check on BulletHurtbox2D: handler of status_ended clearing the new status skips both ended and started
	var box := BulletHurtbox2D.new()
	box.hit_radius = 12.0
	add(box)
	await idle(1)
	box.add_status(ice)
	var box_events: Array = []
	box.status_ended.connect(func(s: BulletStatus2D) -> void:
		box_events.append("ended:" + String(s.status_name))
		if s == ice:
			box.clear_status(&"fire"))
	box.status_started.connect(func(s: BulletStatus2D) -> void:
		box_events.append("started:" + String(s.status_name)))
	box.add_status(fire)
	assert_false(box.has_status(&"fire"), "hurtbox fire cleared by ice's ended handler")
	assert_eq(box_events, ["ended:ice"], "hurtbox unannounced fire emits neither ended nor started")


func test_reapplying_same_status_in_ended_handler_vetoes_explosion_and_bullet_end() -> void:
	var blast := BulletExplosion2D.new()
	blast.radius = 25.0
	var s_dest := _status(&"freeze_bomb", 0.1, 0.0)
	s_dest.end_explosion = blast
	s_dest.bullet_end = BulletStatus2D.BULLET_END_DESTROY

	var s_renew := _status(&"freeze_bomb", 5.0, 0.0) # same status_name, different instance
	var blasts := [0]
	factory.exploded.connect(func(e: BulletExplosion2D, _at: Vector2) -> void:
		if e == blast:
			blasts[0] += 1)

	var v := quick_volley(1, 0.0, 10.0)
	v.bullet_add_status(0, s_dest)
	var renewed := [0]
	var cb := func(ev_v: BulletVolley2D, i: int, s: BulletStatus2D) -> void:
		if ev_v == v and s.status_name == &"freeze_bomb" and renewed[0] == 0:
			renewed[0] += 1
			v.bullet_add_status(i, s_renew)
	factory.bullet_status_ended.connect(cb)
	await idle(12)
	factory.bullet_status_ended.disconnect(cb)
	assert_eq(renewed[0], 1, "handler ran once")
	assert_eq(blasts[0], 0, "re-applying same status vetoed end_explosion")
	assert_true(v.is_bullet_status_enabled(0), "re-applying same status vetoed BULLET_END_DESTROY")
	assert_true(v.bullet_has_status(0, &"freeze_bomb"), "bullet kept renewed status")


func _spawn_with_dropped_full_data(non_defaults: Dictionary, with_look: bool) -> Array:
	var d := BulletVolleyData2D.new()
	for prop_name in non_defaults:
		if with_look and prop_name in ["mesh", "material", "instance_shader_parameters"]:
			continue
		if not with_look and prop_name == "look":
			continue
		d.set(prop_name, non_defaults[prop_name])
	d.transforms = [Transform2D(0.0, Vector2(10, 20))] as Array[Transform2D]
	var v := factory.spawn_volley(d)
	return [v, weakref(d)]


func test_status_split_fallback_data_covers_every_volley_data_property() -> void:
	# Every property intentionally NOT copied by build_status_split_fallback_data(), with its reason.
	const SKIP_WITH_REASON := {
		"transforms": "per-bullet poses; split builds fresh child poses at the parent bullet",
		"texture": "folded into sprite_frames via shown_frames() at spawn; sprite_frames wins",
		"shared_movement_pattern_path": "NodePath resolved to a Curve2D at spawn; path node is not retained",
		"shared_movement_pattern_face_movement_direction": "accompanies shared_movement_pattern_path (not retained as a NodePath)",
		"shared_movement_pattern_repeat": "accompanies shared_movement_pattern_path (not retained as a NodePath)",
		"all_bullet_life_times": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_life_times": "tiling flag for per-bullet array stripped by split",
		"bullet_colors": "per-bullet array stripped by split_child_template anyway",
		"tile_bullet_colors": "tiling flag for per-bullet array stripped by split",
		"all_bullet_speed_data": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_speed_data": "tiling flag for per-bullet array stripped by split",
		"all_bullet_curves_data": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_curves_data": "tiling flag for per-bullet array stripped by split",
		"all_bullet_rotation_data": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_rotation_data": "tiling flag for per-bullet array stripped by split",
		"all_bullet_wobble_data": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_wobble_data": "tiling flag for per-bullet array stripped by split",
		"all_bullet_gravity": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_gravity": "tiling flag for per-bullet array stripped by split",
		"all_bullet_movement_pattern_paths": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_movement_pattern_paths": "tiling flag for per-bullet array stripped by split",
		"all_bullet_movement_pattern_face_movement_directions": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_movement_pattern_face_movement_directions": "tiling flag for per-bullet array stripped by split",
		"all_bullet_movement_pattern_repeats": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullet_movement_pattern_repeats": "tiling flag for per-bullet array stripped by split",
		"bullets_current_collision_count": "per-bullet array stripped by split_child_template anyway",
		"tile_bullets_current_collision_count": "tiling flag for per-bullet array stripped by split",
		"all_bullets_custom_data": "per-bullet array stripped by split_child_template anyway",
		"tile_all_bullets_custom_data": "tiling flag for per-bullet array stripped by split",
	}

	var sf := SpriteFrames.new()
	sf.add_animation(&"fly")
	sf.add_frame(&"fly", H.make_texture(24, 24))
	var quad := QuadMesh.new()
	quad.size = Vector2(22, 22)
	var shader := Shader.new()
	shader.code = "shader_type canvas_item;\ninstance uniform float glow = 0.0;\nvoid fragment() { COLOR = vec4(glow, 1.0, 1.0, 1.0); }\n"
	var mat := ShaderMaterial.new()
	mat.shader = shader
	var grad := Gradient.new()
	var fx_layer := EffectLayerData2D.new()
	fx_layer.trigger = EffectLayerData2D.EFFECT_ON_ANY_HIT
	fx_layer.sprite_frames = sf
	var custom_res := Resource.new()
	var st_hit := _status(&"burn", 1.0, 1.0)
	var exp_hit := BulletExplosion2D.new()
	var look_res := BulletLook2D.new()
	var att_scene := make_probe_scene()

	var non_defaults := {
		"look": look_res,
		"sprite_frames": sf,
		"animation": &"fly",
		"texture_size": Vector2(24, 24),
		"texture_rotation_radians": 0.5,
		"rotate_only_textures": false,
		"is_texture_rotation_permanent": true,
		"is_life_time_infinite": true,
		"max_life_time": 7.5,
		"is_life_time_over_signal_enabled": true,
		"ignore_despawn_bounds": true,
		"z_index": 7,
		"y_sort_offset": 12.0,
		"light_mask": 4,
		"visibility_layer": 8,
		"self_modulate": Color(0.2, 0.4, 0.6, 0.8),
		"use_bullet_colors": true,
		"override_frame_color": true,
		"scale_in_sec": 0.35,
		"scale_in_from": 0.25,
		"fade_in_sec": 0.2,
		"fade_out_sec": 0.4,
		"modulate_ramp": grad,
		"shared_bullet_speed_data": H.make_speed(150.0, 400.0, 20.0),
		"shared_bullet_curves_data": BulletCurvesData2D.new(),
		"adjust_direction_based_on_rotation": true,
		"shared_bullet_rotation_data": H.make_rotation(1.0, 4.0, 0.5),
		"stop_rotation_when_max_reached": true,
		"shared_bullet_wobble_data": BulletWobbleData2D.new(),
		"gravity": Vector2(0, 90),
		"gravity_delay_sec": 0.15,
		"gravity_duration_sec": 2.5,
		"linear_drag": 0.75,
		"bounce_mask": 4,
		"bounce_tilemap_layers": true,
		"bounce_strength": 0.8,
		"bounce_push_assist": false,
		"bounce_charge_amplify": false,
		"bounce_hit_consumed": true,
		"bounce_max_count": 3,
		"bounce_mode": BulletVolleyData2D.BOUNCE_PRECISE_SHAPE,
		"bounce_rotate_texture": false,
		"bounce_rotation_smooth": 2.5,
		"bounce_randomness_deg": 12.0,
		"bounce_cooldown_sec": 0.12,
		"bounce_debounce_sec": 0.22,
		"homing_smoothing": 3.5,
		"homing_update_interval": 0.08,
		"homing_distance_before_reached": 14.0,
		"homing_reach_counts_bullet_size": true,
		"homing_take_control_of_texture_rotation": true,
		"bullet_homing_auto_pop_after_target_reached": true,
		"shared_homing_deque_auto_pop_after_target_reached": true,
		"homing_delay_sec": 0.25,
		"homing_duration_sec": 3.0,
		"homing_lose_range_px": 220.0,
		"collision_layer": 2,
		"collision_mask": 12, # covers bounce_mask 4 so no warning
		"collision_shape": H.make_circle_shape(9.0),
		"collision_shape_offset": Vector2(3, -4),
		"monitorable": true,
		"continuous_collision": true,
		"emit_collision_signals": false,
		"collision_dedup_by_object": false,
		"bullet_max_collision_count": 4,
		"shared_bullets_custom_data": custom_res,
		"shared_bullet_attachment": att_scene,
		"shared_bullet_attachment_offset": Vector2(5, -6),
		"shared_bullet_attachment_stick_relative_to_bullet": false,
		"effect_layers": [fx_layer] as Array[EffectLayerData2D],
		"material": mat,
		"mesh": quad,
		"instance_shader_parameters": {"glow": 0.75},
		"damage": 17.0,
		"damage_type": &"frost",
		"hit_statuses": [st_hit] as Array[BulletStatus2D],
		"explosion": exp_hit,
		"explosion_triggers": 1 << EffectLayerData2D.EFFECT_ON_CLEAR,
		"damage_scale": 1.75,
	}

	var plain := _spawn_with_dropped_full_data(non_defaults, false)
	var v_plain: BulletVolley2D = plain[0]
	var wr_plain: WeakRef = plain[1]
	assert_null(wr_plain.get_ref(), "original BulletVolleyData2D was dropped without being kept alive")

	var fb_plain: BulletVolleyData2D = v_plain.debug_get_status_split_fallback_data()
	assert_not_null(fb_plain)

	var dressed := _spawn_with_dropped_full_data(non_defaults, true)
	var v_look: BulletVolley2D = dressed[0]
	var wr_look: WeakRef = dressed[1]
	assert_null(wr_look.get_ref(), "look BulletVolleyData2D was dropped without being kept alive")
	var fb_look: BulletVolleyData2D = v_look.debug_get_status_split_fallback_data()

	var defaults := BulletVolleyData2D.new()
	var checked := 0
	for p in ClassDB.class_get_property_list("BulletVolleyData2D", true):
		var usage := int(p.get("usage", 0))
		if (usage & PROPERTY_USAGE_STORAGE) == 0:
			continue
		var prop_name := String(p.get("name", ""))
		if prop_name == "" or SKIP_WITH_REASON.has(prop_name):
			continue
		assert_true(non_defaults.has(prop_name), "BulletVolleyData2D property '%s' must be tested in non_defaults or listed in SKIP_WITH_REASON" % prop_name)
		if not non_defaults.has(prop_name):
			continue
		var expected = non_defaults[prop_name]
		assert_ne(expected, defaults.get(prop_name), "test value for '%s' must differ from default" % prop_name)
		var actual = fb_look.get(prop_name) if prop_name == "look" else fb_plain.get(prop_name)
		if typeof(expected) == TYPE_FLOAT:
			assert_almost_eq(float(actual), float(expected), 0.001, "fallback property '%s' preserved" % prop_name)
		else:
			assert_eq(actual, expected, "fallback property '%s' preserved" % prop_name)
		checked += 1
	assert_gt(checked, 60, "ClassDB walk verified all shared BulletVolleyData2D properties")

	# Prove a live BULLET_END_SPLIT with dropped spawn data actually spawns children using the fallback
	var stage := BulletSplitStage2D.new()
	stage.count = 2
	stage.spread_degrees = 40.0
	var split_data := BulletSplitData2D.new()
	split_data.stages = [stage]
	var shatter := _status(&"shatter_fb", 0.05, 0.0)
	shatter.bullet_end = BulletStatus2D.BULLET_END_SPLIT
	shatter.bullet_split = split_data
	var splits: Array = []
	factory.bullet_split.connect(func(_pos: Vector2, _cause: int, child: BulletVolley2D, _depth: int) -> void:
		splits.append(child))
	v_plain.bullet_add_status(0, shatter)
	await idle(6)
	assert_eq(splits.size(), 1, "fallback split spawned children")
	var child: BulletVolley2D = splits[0]
	assert_eq(child.get_z_index(), 7, "child inherited z_index from fallback")
	assert_almost_eq(child.get_linear_drag(), 0.75, 0.001, "child inherited linear_drag from fallback")
	assert_eq(child.get_bounce_mask(), 4, "child inherited bounce_mask from fallback")


func test_emitter_spacing_uses_real_lateness(rate: float = use_parameters([0.5, 2.0, 3.0])) -> void:
	var child := make_spawner(H.make_volley_data(1, 300.0, 5.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	var stream: Array[BulletVolley2D] = []
	child.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: stream.append(v))
	var em := BulletEmitterData2D.new()
	em.interval_sec = 0.073
	em.start_delay_sec = em.interval_sec
	var carrier := quick_volley(1, 0.0, 5.0)
	carrier.emitter_set(em, child)
	var status := _status(&"tempo", 3.0)
	status.fire_rate_scale = rate
	carrier.bullet_add_status(0, status)
	await idle(54)
	carrier.clear_all_bullets()
	await idle(2)
	assert_gte(stream.size(), 5)
	for i in range(1, stream.size()):
		var gap := stream[i - 1].get_bullet_transform(0).origin.distance_to(stream[i].get_bullet_transform(0).origin)
		assert_almost_eq(gap, 300.0 * em.interval_sec / rate, 0.01, "gap %d at rate %s" % [i, rate])


func test_emitter_holds_an_immediately_due_shot_until_thaw() -> void:
	var child := make_spawner(H.make_volley_data(1, 300.0, 5.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	var shots := [0]
	child.volley_fired.connect(func(_v, _n) -> void: shots[0] += 1)
	var em := BulletEmitterData2D.new()
	em.interval_sec = 0.5
	em.start_delay_sec = 0.0
	var carrier := quick_volley(1, 0.0, 5.0)
	carrier.emitter_set(em, child)
	var mute := _status(&"mute", 3.0)
	mute.fire_rate_scale = 0.0
	carrier.bullet_add_status(0, mute)
	await idle(8)
	assert_eq(shots[0], 0, "even an already due shot must wait")
	carrier.bullet_clear_status(0)
	await idle(1)
	assert_eq(shots[0], 1, "released on the first tick")
	await idle(8)
	assert_eq(shots[0], 1, "no extra shot")


# The volley's own quad is resized with its next life: children that fly on must not draw it.
func test_children_without_spawn_data_have_a_quad_of_their_own() -> void:
	var fallback := func(change: Callable) -> BulletVolleyData2D:
		var d := H.make_still_data(1)
		change.call(d)
		var v := factory.spawn_volley(d)
		d = null
		return v.debug_get_status_split_fallback_data()
	assert_null(fallback.call(func(_d): pass).mesh, "built from the texture size")
	var quad := QuadMesh.new()
	var material := CanvasItemMaterial.new()
	var dressed: BulletVolleyData2D = fallback.call(func(d):
		d.mesh = quad
		d.material = material
		d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_ORB))
	assert_same(dressed.mesh, quad, "under the look: it can be taken off")
	assert_same(dressed.material, material)
