extends BlastTest
## BulletZone2D's Reflect response: every mode's heading, what turned bullets
## keep, the solid edge (nothing that comes from outside gets in, whatever the
## shield does), bullets that begin inside, replacements from reflected_data.

const STEP := 1.0 / 60.0
const RADIUS := 6.0


func _shield(at := Vector2.ZERO, radius := 100.0, mode := BulletZone2D.REFLECT_MIRROR) -> BulletZone2D:
	var zone := make_zone(at, radius, BulletZone2D.RESPONSE_REFLECT)
	zone.reflect_mode = mode
	return zone


## One bullet per pose, a circle of RADIUS px, flying along its rotation.
func _fire(poses: Array, speed := 300.0) -> BulletVolley2D:
	var data := H.make_flight_data(poses, speed)
	data.collision_shape = H.make_circle_shape(RADIUS)
	return factory.spawn_volley(data)


func test_mirror_reflects_like_a_wall() -> void:
	var wall := _shield()
	wall.shape = BulletZone2D.SHAPE_RECTANGLE
	wall.size = Vector2(40, 400)
	watch_signals(wall)
	var v := _fire([Transform2D(deg_to_rad(30.0), Vector2(-60, 0))])
	for i in 20:
		step_factory()
	assert_almost_eq(v.get_bullet_direction(0), Vector2.from_angle(deg_to_rad(150.0)), Vector2.ONE * 1e-4, "x turned around, y kept")
	assert_almost_eq(v.get_bullet_speed(0), 300.0, 1e-3)
	assert_almost_eq(v.get_bullet_transform(0).get_rotation(), deg_to_rad(150.0), 1e-3, "the sprite turned along")
	assert_signal_emit_count(wall, "bullets_reflected", 1)
	assert_signal_emitted_with_parameters(wall, "bullets_reflected", [v, PackedInt32Array([0])])
	assert_signal_emit_count(wall, "bullets_entered", 1)
	assert_signal_emit_count(wall, "bullets_exited", 1)
	assert_eq(wall.get_taken_count(), 1)


func test_the_touching_place_is_on_the_edge() -> void:
	var wall := _shield()
	wall.shape = BulletZone2D.SHAPE_RECTANGLE
	wall.size = Vector2(40, 400)
	watch_signals(wall)
	_fire([Transform2D(deg_to_rad(20.0), Vector2(-50, 0))], 1800.0)
	step_factory()
	var places: PackedVector2Array = get_signal_parameters(wall, "bullets_entered")[2]
	assert_almost_eq(places[0], Vector2(-26, 24.0 * tan(deg_to_rad(20.0))), Vector2.ONE * 1e-3, "center one radius off the wall, where it met it")


func test_back_returns_every_bullet_the_way_it_came() -> void:
	_shield(Vector2.ZERO, 100.0, BulletZone2D.REFLECT_BACK)
	var v := _fire([Transform2D(0.0, Vector2(-130, 60)), Transform2D(PI, Vector2(130, -40))])
	for i in 15:
		step_factory()
	assert_almost_eq(v.get_bullet_direction(0), Vector2.LEFT, Vector2.ONE * 1e-4)
	assert_almost_eq(v.get_bullet_direction(1), Vector2.RIGHT, Vector2.ONE * 1e-4)


func test_outward_sends_them_away_from_the_center() -> void:
	_shield(Vector2.ZERO, 100.0, BulletZone2D.REFLECT_OUTWARD)
	var v := _fire([Transform2D(0.0, Vector2(-130, 60))])
	for i in 15:
		step_factory()
	var place: Vector2 = v.get_bullet_transform(0).origin
	assert_almost_eq(v.get_bullet_direction(0).angle_to(place), 0.0, 1e-3, "straight away from the middle")


func test_at_shooter_flies_back_to_a_moving_shooter() -> void:
	_shield(Vector2(200, 0), 60.0, BulletZone2D.REFLECT_AT_SHOOTER)
	var sp := make_spawner(H.make_volley_data(1, 600.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_LINE, 1)
	assert_true(sp.shoot_once())
	sp.position = Vector2(0, 150)
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	var nearest := INF
	for i in 40:
		step_factory()
		nearest = minf(nearest, v.get_bullet_transform(0).origin.distance_to(sp.position))
	assert_lt(nearest, 8.0, "it met the shooter where it stands now")


func test_at_shooter_without_one_goes_back() -> void:
	_shield(Vector2(200, 0), 60.0, BulletZone2D.REFLECT_AT_SHOOTER)
	var v := _fire([Transform2D(0.0, Vector2(100, 20))])
	for i in 15:
		step_factory()
	assert_almost_eq(v.get_bullet_direction(0), Vector2.LEFT, Vector2.ONE * 1e-4)


func test_reflected_speed_is_scaled() -> void:
	_shield().reflect_speed_scale = 1.5
	var v := _fire([Transform2D(0.0, Vector2(-130, 0))])
	for i in 10:
		step_factory()
	assert_almost_eq(v.get_bullet_speed(0), 450.0, 1e-2)
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(-450, 0), Vector2.ONE * 1e-2)


func test_gravity_and_drift_reflect_too() -> void:
	var floor_zone := _shield(Vector2(0, 200))
	floor_zone.shape = BulletZone2D.SHAPE_RECTANGLE
	floor_zone.size = Vector2(2000, 40)
	var data := H.make_flight_data([Transform2D(0.0, Vector2.ZERO)], 100.0)
	data.collision_shape = H.make_circle_shape(RADIUS)
	data.gravity = Vector2(0, 900)
	var v: BulletVolley2D = factory.spawn_volley(data)
	var bounced := false
	for i in 120:
		step_factory()
		assert_lt(v.get_bullet_transform(0).origin.y, 174.05, "never sinks in (tick %d)" % i)
		bounced = bounced or v.get_bullet_velocity(0).y < -200.0
	assert_true(bounced, "it hops off the floor")
	assert_almost_eq(v.get_bullet_velocity(0).x, 100.0, 0.5, "and keeps travelling")


func test_back_retraces_an_arc() -> void:
	var net := _shield(Vector2(400, 0), 100.0, BulletZone2D.REFLECT_BACK)
	net.shape = BulletZone2D.SHAPE_RECTANGLE
	net.size = Vector2(20, 2000)
	var data := H.make_flight_data([Transform2D(-0.6, Vector2.ZERO)], 700.0)
	data.gravity = Vector2(0, 900)
	var v: BulletVolley2D = factory.spawn_volley(data)
	var nearest := INF
	var turned := false
	for i in 120:
		step_factory()
		turned = turned or v.get_bullet_velocity(0).x < 0.0
		if turned:
			nearest = minf(nearest, v.get_bullet_transform(0).origin.length())
	assert_true(turned)
	assert_lt(nearest, 20.0, "thrown back it lands where it was thrown")


func test_bullets_that_begin_inside_fly_out_unharmed_and_a_shield_keeps_them_out_later() -> void:
	var zone := _shield()
	var v := _fire([Transform2D(0.0, Vector2(80, 0)), Transform2D(0.0, Vector2(30, 0))])
	v.set_bullet_direction(1, Vector2.LEFT)
	watch_signals(zone)
	step_factory()
	var at: Vector2 = v.get_bullet_transform(0).origin
	assert_almost_eq(at, Vector2(85, 0), Vector2.ONE * 1e-3, "one on its way out is not touched")
	assert_eq(v.get_bullet_direction(0), Vector2.RIGHT)
	assert_almost_eq(v.get_bullet_direction(1), Vector2.RIGHT, Vector2.ONE * 1e-4, "one flying further in is turned")
	assert_almost_eq(v.get_bullet_transform(1).origin, Vector2(25, 0), Vector2.ONE * 1e-3, "where it is, never thrown out")
	for i in 60:
		step_factory()
	assert_signal_emit_count(zone, "bullets_exited", 2)


func test_a_ring_reflects_from_both_sides() -> void:
	var ring := _shield(Vector2.ZERO, 120.0)
	ring.inner_radius = 100.0
	var v := _fire([Transform2D(0.0, Vector2.ZERO), Transform2D(PI, Vector2(200, 0))])
	var farthest := 0.0
	var nearest := INF
	for i in 180:
		step_factory()
		farthest = maxf(farthest, v.get_bullet_transform(0).origin.length())
		nearest = minf(nearest, v.get_bullet_transform(1).origin.length())
	assert_almost_eq(farthest, 94.0, 0.01, "caged")
	assert_almost_eq(nearest, 126.0, 0.01, "kept out")


func test_a_shield_pushes_what_it_catches_up_with(speed: float = use_parameters([0.0, 100.0])) -> void:
	var zone := _shield(Vector2.ZERO, 50.0, BulletZone2D.REFLECT_MIRROR)
	var v := _fire([Transform2D(0.0, Vector2(80, 0))], speed)
	for tick in 30:
		zone.position.x += 400.0 * STEP
		step_factory()
		assert_gte(v.get_bullet_transform(0).origin.x, zone.position.x + 50.0 + RADIUS - 0.01, "tick %d" % tick)
	assert_eq(zone.get_taken_count(), 0, "pushed, not reflected")
	assert_almost_eq(v.get_bullet_speed(0), speed, 0.001)


## Its handler took one of the two out: only the other one is reflected.
func test_a_bullet_the_handler_took_out_is_not_reflected() -> void:
	var zone := _shield(Vector2.ZERO, 50.0, BulletZone2D.REFLECT_MIRROR)
	watch_signals(zone)
	zone.bullets_entered.connect(func(v: BulletVolley2D, bullets: PackedInt32Array, _p: PackedVector2Array) -> void: v.disable_bullet(bullets[0]))
	var v := _fire([Transform2D(PI, Vector2(60, 0)), Transform2D(PI, Vector2(60, 5))], 600.0)
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [1])
	assert_eq(zone.get_taken_count(), 1)
	assert_signal_emitted_with_parameters(zone, "bullets_reflected", [v, PackedInt32Array([1])])


## Half a ring in front of a knight: it covers his front, never his back, and
## a bullet that comes in from behind meets its hollow side.
## Where a bullet meets the edge its distance to it is rounding: the way it is
## turned must not be read from that (points were sent anywhere, or stopped dead).
func test_a_curved_shield_turns_what_meets_it_like_a_round_one(counts_size: bool = use_parameters([true, false])) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 11
	for from_hole: bool in [false, true]:
		factory.reset()
		var zone := _shield()
		zone.arc_degrees = 200.0
		zone.rotation = 0.7
		zone.inner_radius = 60.0
		zone.count_bullet_size = counts_size
		var poses: Array = []
		var expected: Array[Vector2] = []
		var edge: float = (60.0 - RADIUS * float(counts_size)) if from_hole else 100.0 + RADIUS * float(counts_size)
		for i in 200:
			# It meets the edge here, 5 to 45 px after its start.
			var normal := Vector2.from_angle(0.7 + rng.randf_range(-1.6, 1.6)) * (-1.0 if from_hole else 1.0)
			var way := (-normal).rotated(rng.randf_range(-1.0, 1.0))
			poses.append(Transform2D(way.angle(), normal * edge * (-1.0 if from_hole else 1.0) - way * rng.randf_range(5.0, 45.0)))
			expected.append(way.bounce(normal))
		var v := _fire(poses, 300.0)
		var wrong := PackedStringArray()
		for i in 12:
			step_factory()
			for k in poses.size():
				var heading := v.get_bullet_direction(k)
				if minf(heading.distance_to(expected[k]), heading.distance_to((poses[k] as Transform2D).x)) > 0.01:
					wrong.append("tick %d: bullet %d flies %s, not %s" % [i, k, heading, expected[k]])
		assert_eq("\n".join(wrong.slice(0, 3)), "", "%d wrong, from the hole: %s" % [wrong.size(), from_hole])
		for k in poses.size():
			assert_almost_eq(v.get_bullet_direction(k), expected[k], Vector2(0.01, 0.01), "bullet %d is turned" % k)
		zone.free()


## As large as a level, or as a float holds: no way is turned into a broken one.
func test_a_huge_curved_shield_never_breaks_a_heading() -> void:
	for radius: float in [1e4, 1e6, 1e12, 1e25]:
		for counts_size: bool in [true, false]:
			factory.reset()
			var zone := _shield(Vector2(-radius, 0), radius)
			zone.arc_degrees = 200.0
			zone.count_bullet_size = counts_size
			var v := _fire(range(-20, 21).map(func(i: int) -> Transform2D: return Transform2D(PI, Vector2(12, i * 9))), 900.0)
			step_factory(4)
			for k in 41:
				assert_almost_eq(v.get_bullet_direction(k).length(), 1.0, 0.001, "radius %s: bullet %d still flies somewhere" % [radius, k])
			zone.free()


func test_a_curved_shield_covers_only_its_arc() -> void:
	var zone := _shield()
	zone.inner_radius = 80.0
	zone.arc_degrees = 120.0 # around the way it points: to the right
	var v := _fire([Transform2D(PI, Vector2(200, 0)), Transform2D(0.0, Vector2(-200, 0)), Transform2D(PI / 2, Vector2(0, -200))])
	watch_signals(zone)
	step_factory(20) # 100 px
	assert_eq(range(3).map(func(i: int) -> Vector2: return v.get_bullet_velocity(i).round()), [Vector2(300, 0), Vector2(300, 0), Vector2(0, 300)], "only the one in front is turned")
	step_factory(40)
	assert_signal_emit_count(zone, "bullets_reflected", 2)
	var hollow := v.get_bullet_transform(1).origin
	assert_lt(v.get_bullet_velocity(1).x, 0.0, "back out of the hollow side: %s" % hollow)
	assert_eq(v.get_bullet_velocity(2).round(), Vector2(0, 300), "past the shield's end")
	zone.rotation = PI
	zone.arc_degrees = 361.0
	expect_error_sequence(["BulletZone2D: arc_degrees must be between 0 and 360 (360 = all around), keeping the old value."])
	assert_eq([zone.arc_degrees, zone.contains_point(Vector2(-90, 0)), zone.contains_point(Vector2(90, 0))], [120.0, true, false], "it turns with the node")


## A shield that moves, turns and pulses among bullets of every speed.
## SHIELD_SEEDS=<n> soaks. 31: a point pressed against the hollow side, 766: one
## that crosses a hollow of half a pixel in a tick.
func test_nothing_from_outside_gets_through_a_shield() -> void:
	var turned := 0
	for s: int in range(maxi(int(OS.get_environment("SHIELD_SEEDS")), 24)) + [31, 766]:
		turned += await _storm(s)
		if is_failing():
			return
	assert_gt(turned, 100, "the storm hits the shield")


func _storm(s: int) -> int:
	var rng := RandomNumberGenerator.new()
	rng.seed = s
	var zone := _shield(Vector2.ZERO, rng.randf_range(30, 120), (s / 2) % 4 as BulletZone2D.ReflectMode)
	zone.shape = s % 2 as BulletZone2D.Shape
	zone.size = Vector2(rng.randf_range(60, 240), rng.randf_range(20, 60))
	if s % 3 == 1:
		zone.shape = BulletZone2D.SHAPE_CIRCLE
		zone.inner_radius = zone.radius * rng.randf_range(0.0, 0.8)
		zone.arc_degrees = rng.randf_range(20, 340)
	zone.count_bullet_size = s / 6 % 2 == 0
	var keeps_off := RADIUS if zone.count_bullet_size else 0.0
	var opens := rng.randf_range(-4, 4) if s % 2 == 0 else 0.0 # degrees a tick
	var poses: Array = []
	for i in 50:
		var at := Vector2.from_angle(rng.randf() * TAU) * rng.randf_range(135, 420)
		poses.append(Transform2D((-at).angle() + rng.randf_range(-0.3, 0.3), at))
	var v := _fire(poses, [0.0, rng.randf_range(20, 200), rng.randf_range(200, 2500)][s % 3]) # resting and slow ones are pushed along
	if s % 5 == 0:
		v.set_gravity(Vector2(0, 400))
	var drift := Vector2.from_angle(rng.randf() * TAU) * rng.randf_range(0, 500)
	var spin := rng.randf_range(-4, 4)
	for tick in 90:
		zone.position += drift * STEP
		zone.rotation += spin * STEP
		if zone.arc_degrees < 360.0:
			zone.arc_degrees = clampf(zone.arc_degrees + opens, 20.0, 340.0)
		if tick == 30:
			drift = -drift
		step_factory()
		for i in 50:
			var p: Vector2 = zone.global_transform.affine_inverse() * v.get_bullet_transform(i).origin
			var gap := p.length() - zone.radius
			if zone.shape == BulletZone2D.SHAPE_RECTANGLE:
				var q := p.abs() - zone.size * 0.5
				gap = Vector2(maxf(q.x, 0.0), maxf(q.y, 0.0)).length() + minf(maxf(q.x, q.y), 0.0)
			elif zone.arc_degrees < 360.0:
				var way := Vector2.from_angle(deg_to_rad(zone.arc_degrees) * 0.5 * (-1.0 if p.y < 0.0 else 1.0))
				var ends := p.distance_to(Geometry2D.get_closest_point_to_segment(p, way * zone.inner_radius, way * zone.radius))
				gap = maxf(gap, zone.inner_radius - p.length())
				if absf(p.angle()) > deg_to_rad(zone.arc_degrees) * 0.5:
					gap = ends
				elif gap < 0.0:
					gap = maxf(gap, -ends)
			if gap < keeps_off - 0.1:
				fail_test("seed %d tick %d: bullet %d is %.2f px inside the shield (mode %d, shape %d)" % [s, tick, i, keeps_off - gap, zone.reflect_mode, zone.shape])
				return 0
			if absf(v.get_bullet_direction(i).length() - 1.0) > 0.001:
				fail_test("seed %d tick %d: bullet %d has lost its heading: %s" % [s, tick, i, v.get_bullet_direction(i)])
				return 0
	if not broken_bullets(v).is_empty():
		fail_test("seed %d: %s" % [s, broken_bullets(v)])
	var turned := zone.get_taken_count()
	factory.clear_active_bullets()
	zone.free()
	await idle(1)
	return turned


func test_held_and_locked_bullets_stay_where_they_belong() -> void:
	var f := make_formation(4, Vector2(300, 200))
	var v := seat_volley(f, 4)
	_shield(Vector2(300, 200), 300.0, BulletZone2D.REFLECT_BACK)
	step_factory(5)
	for i in 4:
		var slot := v.bullet_get_formation_slot(i)
		assert_almost_eq(v.get_bullet_transform(i).origin, f.get_slot_transform(slot).origin, Vector2.ONE * 0.01, "slot %d" % slot)


# ---- reflected_data ------------------------------------------------------------------

func _parry_data() -> BulletVolleyData2D:
	var data := H.make_volley_data(1, 500.0, 9.0)
	data.set_collision_mask_from_array([1])
	return data


func test_reflected_data_replaces_the_bullets_with_the_players_own() -> void:
	var zone := _shield(Vector2.ZERO, 100.0, BulletZone2D.REFLECT_BACK)
	zone.reflected_data = _parry_data()
	watch_signals(zone)
	watch_signals(factory)
	var v := _fire([Transform2D(0.0, Vector2(-108, 0)), Transform2D(0.0, Vector2(-300, 0)), Transform2D(PI, Vector2(108, 0))])
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [1], "the two that met it are gone")
	assert_signal_emit_count(zone, "bullets_reflected", 1)
	var args: Array = get_signal_parameters(zone, "bullets_reflected")
	var fresh: BulletVolley2D = args[0]
	assert_ne(fresh, v)
	assert_eq(Array(args[1]), [0, 1])
	assert_eq(fresh.get_collision_mask(), 1, "they can hit what the data says")
	assert_null(fresh.get_owner_spawner(), "and belong to the factory")
	assert_almost_eq(fresh.get_bullet_direction(0), Vector2.LEFT, Vector2.ONE * 1e-4)
	assert_almost_eq(fresh.get_bullet_direction(1), Vector2.RIGHT, Vector2.ONE * 1e-4)
	assert_almost_eq(fresh.get_bullet_transform(0).origin, Vector2(-106, 0), Vector2.ONE * 1e-2, "from where they touched")
	step_factory(30)
	assert_signal_emit_count(zone, "bullets_entered", 1, "their replacements never enter")
	assert_eq(fresh.get_active_bullet_count(), 2)
	assert_signal_emit_count(factory, "bullets_cleared", 0, "nor was anything cleared")


func test_reflected_data_takes_the_speed_scale() -> void:
	var zone := _shield(Vector2.ZERO, 100.0, BulletZone2D.REFLECT_BACK)
	zone.reflected_data = _parry_data()
	zone.reflect_speed_scale = 0.5
	watch_signals(zone)
	_fire([Transform2D(0.0, Vector2(-108, 0))])
	step_factory()
	var fresh: BulletVolley2D = get_signal_parameters(zone, "bullets_reflected")[0]
	assert_almost_eq(fresh.get_bullet_speed(0), 250.0, 1e-2)


func test_refused_reflected_data_costs_no_bullet_and_says_so_once() -> void:
	var zone := _shield(Vector2.ZERO, 100.0, BulletZone2D.REFLECT_BACK)
	zone.reflected_data = _parry_data()
	var v := _fire([Transform2D(0.0, Vector2(-108, 0)), Transform2D(PI, Vector2(108, 0))])
	BulletPatterns2D.set_max_bullets_per_pattern(1)
	step_factory(10)
	BulletPatterns2D.set_max_bullets_per_pattern(20000)
	expect_error_sequence(["spawn_volley: a volley holds at most 1 bullets (got 2). Raise blastbullets2d/patterns/max_bullets_per_pattern (BulletPatterns2D.max_bullets_per_pattern) for more. Nothing was spawned."])
	assert_eq(v.get_active_bullet_count(), 2, "no bullet lost")
	step_factory(10)
	expect_no_errors("reported once, not every step")
	zone.reflected_data = _parry_data()
	var other := _fire([Transform2D(0.0, Vector2(-108, 0))])
	step_factory()
	assert_eq(other.get_active_bullet_count(), 0, "works again once it is set right")
