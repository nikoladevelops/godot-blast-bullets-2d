extends BlastTest
## bullet_turn / all_bullets_turn / BulletSpawner2D.turn_live_volleys: a turn
## rotates everything a bullet flies with at once (heading, fall speed,
## inherited drift, direction curves, movement pattern, wobble, sprite and
## hitbox), so from then on it flies exactly the path it would have flown,
## rotated around where it was turned. Proof: a turned volley against an
## untouched twin. Nothing moves in the turn itself, broken values are
## refused, the pool starts clean.

const DT := 1.0 / 60.0
const CASES := [
	"plain",
	"accelerating",
	"drag",
	"spinning_and_steering",
	"wobble",
	"pattern",
	"drift",
	"shared_direction_curve",
	"own_direction_curves",
	"rotate_only_textures",
	"texture_offset",
]


func _direction_curves() -> BulletCurvesData2D:
	var c := BulletCurvesData2D.new()
	c.x_direction_curve = H.make_flat_curve(1.0)
	var y := Curve.new()
	y.min_value = -1.0
	y.max_value = 1.0
	y.add_point(Vector2(0, -1), 0, 0, Curve.TANGENT_LINEAR, Curve.TANGENT_LINEAR)
	y.add_point(Vector2(1, 1), 0, 0, Curve.TANGENT_LINEAR, Curve.TANGENT_LINEAR)
	c.y_direction_curve = y
	return c


func _data(case_name: String) -> BulletVolleyData2D:
	var d := H.make_volley_data(3, 200.0, 30.0)
	match case_name:
		"accelerating":
			d.all_bullet_speed_data = [H.make_speed(100.0, 900.0, 300.0), H.make_speed(50.0, 0.0, 100.0), H.make_speed(300.0, 300.0, 0.0)]
		"drag":
			d.linear_drag = 1.5
		"spinning_and_steering":
			d.all_bullet_rotation_data = [H.make_rotation(2.0, 4.0, 1.0), H.make_rotation(-1.0, 4.0, 0.0), H.make_rotation(0.5, 4.0, 0.0)]
			d.adjust_direction_based_on_rotation = true
		"wobble":
			var w := BulletWobbleData2D.new()
			w.amplitude = 40.0
			w.frequency_hz = 2.0
			w.face_movement_direction = true
			d.shared_bullet_wobble_data = w
		"pattern":
			var path := Curve2D.new()
			for p: Vector2 in [Vector2(0, 0), Vector2(60, 40), Vector2(120, -40), Vector2(180, 0)]:
				path.add_point(p)
			d.set_meta(&"pattern", path)
		"shared_direction_curve":
			d.shared_bullet_curves_data = _direction_curves()
		"own_direction_curves":
			d.all_bullet_curves_data = [_direction_curves(), _direction_curves(), _direction_curves()]
		"rotate_only_textures":
			d.rotate_only_textures = true
		"texture_offset":
			d.texture_rotation_radians = 0.7
	return d


## The case's volley (a movement pattern is a volley's, not the data's).
func _fly(case_name: String) -> BulletVolley2D:
	var d := _data(case_name)
	var v: BulletVolley2D = factory.spawn_volley(d)
	if case_name == "pattern":
		v.shared_movement_pattern_curve = d.get_meta(&"pattern")
		v.shared_movement_pattern_repeat = true
	elif case_name == "drift":
		v.set_inherited_velocity_offset(Vector2(30, -80))
	return v


func test_a_turned_flight_is_the_same_flight_rotated(case_index: int = use_parameters(range(CASES.size()))) -> void:
	var case_name: String = CASES[case_index]
	var twin := _fly(case_name)
	var v := _fly(case_name)
	step_factory(20, DT)
	var problems: Array = []
	for angle: float in [PI, 0.9]: # a second turn composes with the first
		var pivots := origins(v)
		var starts := origins(twin)
		var facings: Array = v.all_bullets_get_transforms()
		var twin_facings: Array = twin.all_bullets_get_transforms()
		var velocities: Array = v.all_bullets_get_velocity()
		v.all_bullets_turn(angle)
		assert_eq(origins(v), pivots, "%s: the turn itself moves nothing" % case_name)
		for i in 3:
			if not (v.get_bullet_velocity(i) as Vector2).is_equal_approx((velocities[i] as Vector2).rotated(angle)):
				problems.append("bullet %d: velocity %s after turning %s by %s" % [i, v.get_bullet_velocity(i), velocities[i], angle])
		# What the flights differ by from here on: the angle between them.
		var between: Array = []
		for i in 3:
			between.append((facings[i] as Transform2D).get_rotation() + angle - (twin_facings[i] as Transform2D).get_rotation())
		for k in 25:
			step_factory(1, DT)
			for i in 3:
				var flown: Vector2 = v.get_bullet_transform(i).origin - pivots[i]
				var expected: Vector2 = (twin.get_bullet_transform(i).origin - starts[i]).rotated(between[i])
				if flown.distance_to(expected) > 0.05:
					problems.append("step %d bullet %d: flew %s, the rotated twin %s" % [k, i, flown, expected])
				var facing := wrapf(v.get_bullet_transform(i).get_rotation() - twin.get_bullet_transform(i).get_rotation() - between[i], -PI, PI)
				if absf(facing) > 0.005:
					problems.append("step %d bullet %d: faces %s rad off" % [k, i, facing])
	assert_eq(problems.slice(0, 4), [], "%s: the rotated twin's flight" % case_name)
	v.debug_check_invariants()


## Gravity pulls down whatever way a bullet is turned: only the speed it fell
## with so far turns along.
func test_gravity_still_pulls_down_after_a_turn() -> void:
	var d := H.make_volley_data(2, 200.0, 30.0)
	d.gravity = Vector2(0, 600)
	var v: BulletVolley2D = factory.spawn_volley(d)
	step_factory(30, DT)
	var before: Vector2 = v.get_bullet_velocity(0)
	assert_gt(before.y, 200.0, "falling")
	v.bullet_turn(0, PI)
	assert_almost_eq(v.get_bullet_velocity(0), -before, Vector2(0.01, 0.01), "the exact way back")
	assert_almost_eq(v.get_bullet_velocity(1), before, Vector2(0.01, 0.01), "only bullet 0 turned")
	var at: Vector2 = v.get_bullet_transform(0).origin
	step_factory(1, DT)
	assert_almost_eq(v.get_bullet_transform(0).origin, at + (-before + Vector2(0, 600) * DT) * DT, Vector2(0.01, 0.01), "and gravity goes on pulling down")


## A volley turned from a timer flies back over the way it came: the
## boomerang needs one line.
func test_a_timer_turns_a_volley_into_a_boomerang() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(3, 240.0, 30.0))
	var starts := origins(v)
	v.attach_time_based_function(0.5, func() -> void: v.all_bullets_turn(PI))
	for i in 30:
		await idle(1)
	var reached: float = v.get_bullet_transform(0).origin.distance_to(starts[0])
	assert_between(reached, 110.0, 125.0, "half a second out")
	for i in 30:
		await idle(1)
	assert_lt(v.get_bullet_transform(0).origin.distance_to(starts[0]), 9.0, "and back where it started")
	assert_almost_eq(v.get_bullet_direction(0), Vector2.LEFT, Vector2(0.001, 0.001), "flying back")
	assert_almost_eq(absf(v.get_bullet_transform(0).get_rotation()), PI, 0.001, "facing back")


## The hitbox turns along in both modes: rotate_only_textures freezes it
## against spins, but a turned bullet flies another way as a whole.
func test_the_hitbox_turns_with_the_bullet(only_textures: bool = use_parameters([true, false])) -> void:
	var d := H.make_volley_data(1, 0.0, 30.0)
	d.rotate_only_textures = only_textures
	var shape := RectangleShape2D.new()
	shape.size = Vector2(120, 8)
	d.collision_shape = shape
	var v: BulletVolley2D = factory.spawn_volley(d)
	var hurtbox := make_area(v.get_bullet_transform(0).origin + Vector2(0, 50), Vector2(200, 20), d.collision_mask)
	watch_signals(factory)
	handle_events(factory)
	await physics(4)
	assert_signal_emit_count(factory, "area_entered", 0, "lying flat it misses the hurtbox below")
	v.all_bullets_turn(PI / 2.0)
	for i in 10:
		await physics()
		if get_signal_emit_count(factory, "area_entered") > 0:
			break
	assert_signal_emit_count(factory, "area_entered", 1, "standing up it reaches it")
	assert_not_null(hurtbox, "the hurtbox")


func test_a_spawner_turns_all_it_fired() -> void:
	var sp := make_spawner(H.make_volley_data(4, 100.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	assert_eq(sp.turn_live_volleys(PI), 0, "nothing fired yet")
	assert_true(sp.shoot_once(), "first")
	assert_true(sp.shoot_once(), "second")
	var stranger: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 100.0, 30.0))
	await idle(1)
	var volleys: Array = factory.get_volleys_owned_by(sp)
	assert_eq(volleys.size(), 2, "two live volleys")
	var before: Array = volleys.map(func(v: BulletVolley2D) -> Array: return Array(v.all_bullets_get_direction()))
	var alone: Vector2 = stranger.get_bullet_direction(0)
	assert_eq(sp.turn_live_volleys(PI), 2, "both turned")
	for k in 2:
		for i in 4:
			assert_almost_eq((volleys[k] as BulletVolley2D).get_bullet_direction(i), -(before[k][i] as Vector2), Vector2(0.001, 0.001), "volley %d bullet %d" % [k, i])
	assert_eq(stranger.get_bullet_direction(0), alone, "another volley is left alone")
	assert_eq(sp.turn_live_volleys(NAN), 0, "refused")
	expect_error_sequence(["BulletSpawner2D::turn_live_volleys: radians must be finite, nothing changed."])


func test_broken_turns_are_refused_and_change_nothing() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(3, 100.0, 30.0))
	await idle(1)
	var before: Array = v.all_bullets_get_transforms()
	v.bullet_turn(0, NAN)
	expect_error_sequence(["bullet_turn: radians must be finite, keeping the old direction."])
	v.all_bullets_turn(INF)
	expect_error_sequence(["all_bullets_turn: radians must be finite, keeping the old directions."])
	v.bullet_turn(3, 1.0)
	expect_errors_containing("bullet_turn", 1)
	v.all_bullets_turn(1.0, 2, 1)
	expect_errors_containing("Invalid index range in all_bullets_turn", 1)
	assert_eq(Array(v.all_bullets_get_transforms()), before, "nothing turned")


## A turned life leaves nothing for the next one (the frame its drift flew in).
func test_a_turned_volley_is_pooled_clean() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 100.0, 30.0))
	v.set_inherited_velocity_offset(Vector2(0, 50))
	v.all_bullets_turn(1.0)
	assert_true(v.debug_get_bounce_frame(0)["active"], "the drift turned along")
	step_factory(2, DT)
	v.disable_bullet(0)
	v.disable_bullet(1)
	var again: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 100.0, 30.0))
	assert_eq(again, v, "taken from the pool")
	assert_false(again.debug_get_bounce_frame(0)["active"], "a fresh frame")
	assert_eq(again.get_bullet_velocity(0), Vector2(100, 0), "a fresh flight")
