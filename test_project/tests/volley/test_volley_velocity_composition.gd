extends BlastTest
## Velocity composition contract (get_bullet_velocity docs): direction x speed
## + inherited offset + the integrated gravity fall speed whenever gravity is
## active, for shared AND per-bullet gravity, under plain acceleration, drag
## and speed curves (shared or per-bullet). Proof: a ballistic bullet's next
## tick moves it by exactly (reported velocity + gravity x delta) x delta
## (semi-implicit Euler: the fall speed grows first, then the bullet moves).

const DT := 1.0 / 60.0
const CASES := [
	"shared_gravity",
	"per_bullet_gravity",
	"per_bullet_gravity_drag",
	"per_bullet_gravity_shared_speed_curve",
	"per_bullet_gravity_per_bullet_speed_curve",
	"per_bullet_gravity_inherited",
	"shared_gravity_accel",
]


func _speed_curve() -> BulletCurvesData2D:
	var c := BulletCurvesData2D.new()
	c.movement_speed_curve = H.make_flat_curve(150.0)
	return c


func _data(case_name: String) -> BulletVolleyData2D:
	var d := H.make_volley_data(2, 200.0, 30.0)
	match case_name:
		"shared_gravity":
			d.gravity = Vector2(0, 400)
		"shared_gravity_accel":
			d.gravity = Vector2(0, 400)
			d.all_bullet_speed_data = [H.make_speed(100.0, 900.0, 300.0), H.make_speed(100.0, 900.0, 300.0)]
		"per_bullet_gravity_drag":
			d.all_bullet_gravity = [Vector2(0, 400), Vector2(250, 0)]
			d.linear_drag = 0.5
		"per_bullet_gravity_shared_speed_curve":
			d.all_bullet_gravity = [Vector2(0, 400), Vector2(250, 0)]
			d.shared_bullet_curves_data = _speed_curve()
		"per_bullet_gravity_per_bullet_speed_curve":
			d.all_bullet_gravity = [Vector2(0, 400), Vector2(250, 0)]
			d.all_bullet_curves_data = [_speed_curve(), _speed_curve()]
		_:
			d.all_bullet_gravity = [Vector2(0, 400), Vector2(250, 0)]
	return d


func test_reported_velocity_matches_the_next_tick_displacement(case_index: int = use_parameters(range(CASES.size()))) -> void:
	var case_name: String = CASES[case_index]
	var v: BulletVolley2D = factory.spawn_volley(_data(case_name))
	if case_name == "per_bullet_gravity_inherited":
		v.set_inherited_velocity_offset(Vector2(30, -20))
	await idle(1)
	for i in 20: # fall for a while: fall speed well above float noise
		factory.debug_advance_time(DT)
	var problems := PackedStringArray()
	for b in v.get_amount_bullets():
		var p0: Vector2 = v.get_bullet_transform(b).origin
		var reported: Vector2 = v.get_bullet_velocity(b)
		factory.debug_advance_time(DT)
		var moved: Vector2 = (v.get_bullet_transform(b).origin - p0) / DT
		var expected: Vector2 = reported + v.bullet_get_gravity(b) * DT
		if expected.distance_to(moved) > 0.05:
			problems.append("%s bullet %d: reported %s (+g dt = %s), moved %s (fall %.2f)" % [case_name, b, reported, expected, moved, v.debug_get_gravity_info(b)["fall_speed"]])
	assert_eq(", ".join(problems), "", "reported velocity includes the fall speed")


## Setters that change direction or speed report the same composition right
## away (not only after the next tick), and bullet_set_velocity sets the
## EXACT total velocity: the next tick moves the bullet by (set + g dt) dt.
const SETTERS := ["set_bullet_direction", "towards_position", "towards_node2d", "set_bullet_speed_data", "set_bullet_speed", "bullet_set_velocity"]


func test_setters_keep_the_fall_speed_in_the_reported_velocity(setter_index: int = use_parameters(range(SETTERS.size()))) -> void:
	var setter: String = SETTERS[setter_index]
	var d := H.make_volley_data(1, 200.0, 30.0)
	d.gravity = Vector2(0, 400)
	var v: BulletVolley2D = factory.spawn_volley(d)
	var target := Node2D.new()
	target.position = Vector2(-300, -300)
	add(target)
	await idle(1)
	for i in 20:
		factory.debug_advance_time(DT)
	var fall: Vector2 = v.get_bullet_velocity(0) - v.get_bullet_direction(0) * 200.0
	assert_gt(fall.length(), 100.0, "the bullet is falling")
	match setter:
		"set_bullet_direction":
			v.set_bullet_direction(0, Vector2(-1, 0))
		"towards_position":
			v.set_bullet_direction_towards_position(0, Vector2(-500, 0))
		"towards_node2d":
			v.set_bullet_direction_towards_node2d(0, target)
		"set_bullet_speed_data":
			v.set_bullet_speed_data(0, H.make_speed(120.0, 3000.0, 0.0))
		"set_bullet_speed":
			v.set_bullet_speed(0, 120.0)
		"bullet_set_velocity":
			v.bullet_set_velocity(0, Vector2(150, -60))
	var reported: Vector2 = v.get_bullet_velocity(0)
	if setter == "bullet_set_velocity":
		assert_almost_eq(reported, Vector2(150, -60), Vector2(0.01, 0.01), "the exact velocity that was set")
	else:
		var own: Vector2 = v.get_bullet_direction(0) * v.debug_get_bullet_info(0)["speed"]
		assert_almost_eq(reported, own + fall, Vector2(0.05, 0.05), "%s: direction x speed + the current fall speed" % setter)
	var p0: Vector2 = v.get_bullet_transform(0).origin
	factory.debug_advance_time(DT)
	var moved: Vector2 = (v.get_bullet_transform(0).origin - p0) / DT
	assert_almost_eq(moved, reported + Vector2(0, 400) * DT, Vector2(0.05, 0.05), "%s: the next tick flies the reported velocity (+ g dt)" % setter)


## max_speed 0 means unlimited: a velocity write keeps it unlimited (the
## bullet keeps accelerating past the speed that was set), while a capped
## bullet's cap rises to the written speed so the write sticks.
func test_a_velocity_write_keeps_an_unlimited_max_speed_unlimited(setter: String = use_parameters(["bullet_set_velocity", "set_bullet_speed"])) -> void:
	var d := H.make_volley_data(2, 100.0, 30.0)
	d.all_bullet_speed_data = [H.make_speed(100.0, 0.0, 60.0), H.make_speed(100.0, 150.0, 0.0)]
	var v: BulletVolley2D = factory.spawn_volley(d)
	await idle(1)
	for i in 2:
		if setter == "bullet_set_velocity":
			v.bullet_set_velocity(i, Vector2(200, 0))
		else:
			v.set_bullet_speed(i, 200.0)
	for i in 60:
		factory.debug_advance_time(DT)
	assert_eq(v.get_bullet_speed_data(0).max_speed, 0.0, "%s: still unlimited" % setter)
	assert_almost_eq(v.get_bullet_velocity(0).length(), 260.0, 0.5, "%s: one second at 60 px/s² on top of the 200 that was set" % setter)
	assert_almost_eq(v.get_bullet_velocity(1).length(), 200.0, 0.01, "%s: the 150 cap rose to the written 200" % setter)


## set_bullet_speed / get_bullet_speed: the signed speed along the direction.
## A write keeps the direction, the acceleration and the drift, and the next
## tick flies it; a negative speed flies backwards.
func test_set_bullet_speed_is_the_speed_the_next_tick_flies() -> void:
	assert_true(ClassDB.class_has_method("BulletVolley2D", "set_bullet_speed"), "bound")
	var d := H.make_volley_data(3, 100.0, 30.0)
	d.all_bullet_speed_data = [H.make_speed(100.0), H.make_speed(100.0, 3000.0, 120.0), H.make_speed(100.0)]
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_inherited_velocity_offset(Vector2(0, 30))
	await idle(1)
	v.set_bullet_speed(0, 250.0)
	v.set_bullet_speed(1, 10.0)
	v.set_bullet_speed(2, -50.0)
	assert_eq(Array(v.all_bullets_get_speed()), [250.0, 10.0, -50.0], "read back")
	assert_eq(v.get_bullet_direction(2), Vector2(1, 0), "the direction is kept")
	var p0: Array = []
	for b in 3:
		p0.append(v.get_bullet_transform(b).origin)
	factory.debug_advance_time(DT)
	var moved: Array = []
	for b in 3:
		moved.append((v.get_bullet_transform(b).origin - p0[b]) / DT)
	assert_almost_eq(moved[0], Vector2(250, 30), Vector2(0.05, 0.05), "the written speed + the drift")
	assert_almost_eq(moved[2], Vector2(-50, 30), Vector2(0.05, 0.05), "a negative speed flies backwards")
	assert_almost_eq(v.get_bullet_speed(1), 12.0, 0.001, "the acceleration applies from the written speed")


func test_set_bullet_speed_rejects_and_keeps_the_old_speed() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 100.0, 30.0))
	await idle(1)
	v.set_bullet_speed(0, NAN)
	expect_error_sequence(["set_bullet_speed: new_speed must be finite, keeping the old speed."])
	v.set_bullet_speed(0, INF)
	expect_error_sequence(["set_bullet_speed: new_speed must be finite, keeping the old speed."])
	v.set_bullet_speed(2, 10.0)
	expect_error_sequence(["Invalid bullet index in set_bullet_speed: 2 (amount_bullets: 2)"])
	assert_eq(v.get_bullet_speed(-1), 0.0, "an invalid read is 0")
	expect_error_sequence(["Invalid bullet index in get_bullet_speed: -1 (amount_bullets: 2)"])
	v.all_bullets_set_speed(10.0, 1, 5)
	expect_error_sequence(["Invalid index range in all_bullets_set_speed (1..5 outside 0..1; use -1 as the end for \"through the last bullet\"). Nothing was applied."])
	assert_eq(Array(v.all_bullets_get_speed()), [100.0, 100.0], "nothing changed")
	v.all_bullets_set_speed(40.0, 1)
	assert_eq(Array(v.all_bullets_get_speed()), [100.0, 40.0], "a range writes only its bullets")


func test_a_speed_curve_owns_the_speed() -> void:
	var d := H.make_volley_data(2, 100.0, 30.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	await idle(1)
	v.bullet_set_curves_data(1, _speed_curve())
	v.set_bullet_speed(1, 10.0)
	expect_warning_sequence(["You are trying to set bullet speed directly while having a movement speed curve assigned as an individual bullet curves data. The curve will override any direct speed changes. Set the curve to null first if you want to set speed directly."])
	v.set_bullet_speed(0, 10.0)
	expect_no_errors("bullet 0 has no curve")
	v.shared_bullet_curves_data = _speed_curve()
	var curved := v.get_bullet_speed(0)
	v.set_bullet_speed(0, 20.0)
	expect_warning_sequence(["You are trying to set bullet speed directly while having a movement speed curve assigned to the shared curves data. The curve will override any direct speed changes. Set the curve to null first if you want to set speed directly."])
	assert_eq(v.get_bullet_speed(0), curved, "the refused write changed nothing")


func test_a_written_speed_never_reaches_the_next_life() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 100.0, 0.1))
	await idle(1)
	v.all_bullets_set_speed(-700.0)
	for f in 20:
		factory.debug_advance_time(DT)
	await idle(1)
	assert_true(v.is_pooled(), "expired into the pool")
	var again: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 100.0, 0.1))
	assert_eq(again, v, "reused")
	assert_eq(Array(again.all_bullets_get_speed()), [100.0, 100.0], "the spawn data's speed")
	assert_eq(again.get_bullet_speed_data(0).max_speed, 3000.0, "and its cap")


## Calls that drop the fall speed (a new gravity, a state reset) report the
## velocity without it at once: the next tick flies exactly what is reported.
const FALL_RESETS := ["bullet_set_gravity", "set_gravity", "all_bullets_set_gravity", "bullet_reset_state", "all_bullets_reset_state"]


func test_a_dropped_fall_speed_leaves_the_reported_velocity_at_once(reset_index: int = use_parameters(range(FALL_RESETS.size()))) -> void:
	var callable_name: String = FALL_RESETS[reset_index]
	var d := H.make_volley_data(1, 200.0, 30.0)
	d.gravity = Vector2(0, 400)
	var v: BulletVolley2D = factory.spawn_volley(d)
	await idle(1)
	for i in 20:
		factory.debug_advance_time(DT)
	assert_gt(v.bullet_get_fall_speed(0), 100.0, "the bullet is falling")
	match callable_name:
		"bullet_set_gravity":
			v.bullet_set_gravity(0, Vector2(0, 100))
		"set_gravity":
			v.set_gravity(Vector2(0, 100))
		"all_bullets_set_gravity":
			v.all_bullets_set_gravity(Vector2(0, 100))
		"bullet_reset_state":
			v.bullet_reset_state(0)
		"all_bullets_reset_state":
			v.all_bullets_reset_state()
	assert_eq(v.bullet_get_fall_speed(0), 0.0, "%s drops the fall speed" % callable_name)
	var own: Vector2 = v.get_bullet_direction(0) * v.debug_get_bullet_info(0)["speed"]
	var reported: Vector2 = v.get_bullet_velocity(0)
	assert_almost_eq(reported, own, Vector2(0.05, 0.05), "%s: reported without the old fall speed at once" % callable_name)
	var g: Vector2 = v.bullet_get_gravity(0)
	var p0: Vector2 = v.get_bullet_transform(0).origin
	factory.debug_advance_time(DT)
	var moved: Vector2 = (v.get_bullet_transform(0).origin - p0) / DT
	assert_almost_eq(moved, reported + g * DT, Vector2(0.05, 0.05), "%s: the next tick flies the reported velocity (+ g dt)" % callable_name)


## all_bullets_scale_speed multiplies speed, top speed and acceleration (each
## one can be left out); the velocity follows at once, an unscaled cap below
## the new speed rises to it, a speed curve keeps owning its speeds.
func _accelerating(n: int) -> BulletVolley2D:
	var d := H.make_volley_data(n, 200.0, 30.0)
	var speeds: Array = []
	for i in n:
		speeds.append(H.make_speed(200.0, 300.0, 1000.0)) # +1000 px/s^2 up to 300 px/s
	d.all_bullet_speed_data = speeds
	return factory.spawn_volley(d)


func test_scaling_speed_scales_speed_top_speed_and_acceleration() -> void:
	var v := _accelerating(3)
	v.all_bullets_scale_speed(2.0, true, true, 0, 0)
	v.all_bullets_scale_speed(2.0, false, false, 1, 1)
	assert_eq([v.get_bullet_speed(0), v.get_bullet_speed(1), v.get_bullet_speed(2)], [400.0, 400.0, 200.0], "speeds doubled where asked")
	assert_almost_eq(v.get_bullet_velocity(0).length(), 400.0, 0.001, "the velocity follows at once")
	factory.debug_advance_time(0.1)
	assert_almost_eq(v.get_bullet_speed(0), 600.0, 0.001, "doubled acceleration up to the doubled cap: +200 -> 600")
	assert_almost_eq(v.get_bullet_speed(1), 400.0, 0.001, "an unscaled cap (300) rose to the new speed: held at 400")
	assert_almost_eq(v.get_bullet_speed(2), 300.0, 0.001, "untouched: +100 up to 300")
	v.all_bullets_scale_speed(-1.0)
	v.all_bullets_scale_speed(NAN)
	v.all_bullets_scale_speed(1e38)
	expect_error_sequence([
		"all_bullets_scale_speed: factor must be finite and >= 0, keeping the old values.",
		"all_bullets_scale_speed: factor must be finite and >= 0, keeping the old values.",
		"all_bullets_scale_speed: the scaled speed of bullet 0 (and any later one) would overflow, keeping its old values.",
	])
	assert_almost_eq(v.get_bullet_speed(0), 600.0, 0.001, "kept")
	v.all_bullets_scale_speed(0.0)
	assert_eq(v.get_bullet_velocity(2), Vector2.ZERO, "0 stops them")


## A factor does not replace a speed curve, it multiplies what the curve gives
## (an absolute write is still refused).
func test_scaling_speed_scales_what_a_speed_curve_gives(own: bool = use_parameters([false, true])) -> void:
	var d := H.make_volley_data(2, 200.0, 30.0)
	if own:
		d.all_bullet_curves_data = [_speed_curve(), _speed_curve()]
	else:
		d.shared_bullet_curves_data = _speed_curve()
	var v: BulletVolley2D = factory.spawn_volley(d)
	var before: float = v.get_bullet_speed(0)
	v.all_bullets_scale_speed(3.0, true, true, 0, 0)
	expect_warning_sequence([])
	assert_almost_eq(v.get_bullet_speed(0), before * 3.0, 0.01, "at once")
	step_factory(3)
	assert_almost_eq(v.get_bullet_velocity(0).length(), before * 3.0, 0.01, "and in every tick")
	assert_almost_eq(v.get_bullet_velocity(1).length(), before, 0.01, "only the bullets named")
	v.all_bullets_scale_speed(1e38, true, true, 0, 0)
	expect_error_sequence(["all_bullets_scale_speed: the scaled speed of bullet 0 (and any later one) would overflow, keeping its old values."])
	step_factory(2)
	assert_true(v.get_bullet_transform(0).is_finite(), "finite")
	v.all_bullets_scale_speed(0.0)
	step_factory(2)
	assert_eq(v.get_bullet_velocity(1), Vector2.ZERO, "0 stops them")


## Parts that each fit a float add up to more than one: the reported velocity
## stops at the largest number and keeps its direction (it was infinite; a
## chaos soak found it).
func test_huge_parts_never_add_up_to_an_infinite_velocity(order: int = use_parameters([0, 1, 2])) -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 0.0, 30.0))
	v.set_bullet_direction(0, Vector2(0, 1))
	match order:
		0: # the tick adds up what grew
			v.set_bullet_speed_data(0, H.make_speed(300.0, 0.0, 3e38))
			v.bullet_set_gravity(0, Vector2(0, 3e38))
		1: # the inherited part
			v.set_inherited_velocity_offset(Vector2(0, 3e38))
			v.set_bullet_speed(0, 3e38)
		2: # the data of a shot
			v.set_inherited_velocity_offset(Vector2(0, 3e38))
			v.set_bullet_speed_data(0, H.make_speed(3e38, 0.0, 0.0))
	var at := v.get_bullet_transform(0).origin
	for tick in 120:
		assert_true(v.get_bullet_velocity(0).is_finite(), "tick %d: %s" % [tick, v.get_bullet_velocity(0)])
		factory.debug_advance_time(DT)
		assert_true(v.get_bullet_transform(0).is_finite(), "tick %d: %s" % [tick, v.get_bullet_transform(0)])
		if is_failing():
			return
	assert_gt(v.get_bullet_velocity(0).y, 3e38, "still as fast as a number can say")
	assert_gt(v.get_bullet_transform(0).origin.y, at.y, "and on its way")
	for write: Callable in [v.set_bullet_direction.bind(0, Vector2(0.1, 1)), v.bullet_turn.bind(0, 0.2), v.all_bullets_turn.bind(0.1), v.set_inherited_velocity_offset.bind(Vector2(3e38, 3e38)), v.bullet_set_gravity.bind(0, Vector2(3e38, 0))]:
		write.call()
		assert_true(v.get_bullet_velocity(0).is_finite(), "%s: %s" % [write.get_method(), v.get_bullet_velocity(0)])
	expect_no_errors()
