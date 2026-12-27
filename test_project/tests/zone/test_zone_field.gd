extends BlastTest
## BulletZone2D's Field group: speed_scale, pull, swirl and wind on the bullets
## inside, together with every other thing that moves a bullet.

const DT := 1.0 / 60.0


func _bubble(radius := 5000.0) -> BulletZone2D:
	return make_zone(Vector2.ZERO, radius, BulletZone2D.RESPONSE_LET_THROUGH)


func _fire(poses: Array, speed := 300.0) -> BulletVolley2D:
	return factory.spawn_volley(H.make_flight_data(poses, speed))


func test_speed_scale_slows_the_way_not_the_speed() -> void:
	_bubble(100.0).speed_scale = 0.25
	var v := _fire([Transform2D(0.0, Vector2(-50, 0)), Transform2D(0.0, Vector2(-50, 500))])
	step_factory(10)
	assert_almost_eq(v.get_bullet_transform(0).origin.x, -50.0 + 300.0 * 0.25 * DT * 10, 1e-3)
	assert_almost_eq(v.get_bullet_transform(1).origin.x, 0.0, 1e-3, "outside: full speed")
	assert_eq(v.get_bullet_speed(0), 300.0, "the speed is what it was")
	step_factory(200)
	assert_almost_eq(v.get_bullet_velocity(0).x, 300.0, 1e-3)
	var x: float = v.get_bullet_transform(0).origin.x
	step_factory()
	assert_almost_eq(v.get_bullet_transform(0).origin.x - x, 5.0, 1e-3, "out of it: full speed again")


func test_speed_scale_zero_holds_and_letting_go_releases() -> void:
	var zone := _bubble()
	zone.speed_scale = 0.0
	var v := _fire([Transform2D(0.7, Vector2.ZERO)])
	v.set_gravity(Vector2(0, 500))
	step_factory(30)
	assert_eq(v.get_bullet_transform(0).origin, Vector2.ZERO, "falling included")
	zone.enabled = false
	step_factory()
	assert_gt(v.get_bullet_transform(0).origin.length(), 1.0)


func test_two_fields_multiply_and_add() -> void:
	_bubble().speed_scale = 0.5
	_bubble().speed_scale = 0.5
	var v := _fire([Transform2D(0.0, Vector2.ZERO)])
	step_factory(4)
	assert_almost_eq(v.get_bullet_transform(0).origin.x, 5.0, 1e-3)


func test_pull_draws_in_and_a_negative_one_pushes_away() -> void:
	var zone := _bubble()
	zone.pull = 600.0
	var v := _fire([Transform2D(PI / 2, Vector2(-200, 0))], 100.0)
	step_factory()
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(10, 100), Vector2.ONE * 1e-2, "10 px/s toward the center after one step")
	assert_almost_eq(v.get_bullet_transform(0).get_rotation(), Vector2(10, 100).angle(), 1e-3, "the sprite turns along")
	zone.pull = -600.0
	step_factory()
	assert_almost_eq(v.get_bullet_velocity(0).x, 0.0, 0.05)


func test_a_black_hole_keeps_a_bullet_in_orbit() -> void:
	# v^2 / r = pull: a circle.
	_bubble().pull = 200.0 * 200.0 / 150.0
	var v := _fire([Transform2D(PI / 2, Vector2(150, 0))], 200.0)
	for i in 300:
		step_factory()
		assert_between(v.get_bullet_transform(0).origin.length(), 144.0, 156.0, "tick %d" % i)


func test_swirl_turns_clockwise_on_screen() -> void:
	_bubble().swirl = 600.0
	var v := _fire([Transform2D(0.0, Vector2(100, 0))], 0.0)
	step_factory(5)
	assert_gt(v.get_bullet_velocity(0).y, 0.0, "right of the center: down (y grows downward)")


func test_wind_blows_along_the_zones_own_axes() -> void:
	var zone := _bubble()
	zone.wind = Vector2(300, 0)
	zone.rotation = PI / 2
	var v := _fire([Transform2D(0.0, Vector2.ZERO)], 0.0)
	step_factory(10)
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(0, 50), Vector2.ONE * 0.05)


## A fan, a freezing breath: what a cone does stays in the cone.
func test_a_cone_blows_only_in_front_of_it() -> void:
	var zone := make_zone(Vector2.ZERO, 200.0, BulletZone2D.RESPONSE_LET_THROUGH)
	zone.arc_degrees = 60.0
	zone.rotation = PI / 2 # down
	zone.wind = Vector2(600, 0) # along the cone
	var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data(H.transforms_at([Vector2(0, 100), Vector2(90, 100), Vector2(0, -100), Vector2(100, 0)]), 0.0))
	step_factory(10)
	var pushed := range(4).map(func(i: int) -> bool: return v.get_bullet_velocity(i).y > 50.0)
	assert_eq(pushed, [true, false, false, false])


func test_max_speed_still_rules() -> void:
	_bubble().wind = Vector2(9000, 0)
	var data := H.make_flight_data([Transform2D(0.0, Vector2.ZERO)], 100.0)
	data.all_bullet_speed_data[0].max_speed = 250.0
	var v: BulletVolley2D = factory.spawn_volley(data)
	step_factory(30)
	assert_almost_eq(v.get_bullet_speed(0), 250.0, 1e-3)


func test_a_bullet_flying_backwards_stays_backwards() -> void:
	_bubble().wind = Vector2(0, 600)
	var v := _fire([Transform2D(0.0, Vector2.ZERO)], 300.0)
	v.all_bullets_set_speed(-300.0)
	step_factory()
	assert_lt(v.get_bullet_speed(0), 0.0)
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(-300, 10), Vector2.ONE * 0.05)


func test_held_and_locked_bullets_are_not_carried_off() -> void:
	var f := make_formation(3, Vector2.ZERO)
	var v := seat_volley(f, 3)
	_bubble().wind = Vector2(5000, 0)
	step_factory(20)
	for i in 3:
		assert_almost_eq(v.get_bullet_transform(i).origin, f.get_slot_transform(v.bullet_get_formation_slot(i)).origin, Vector2.ONE * 0.01)


func test_the_mask_and_pickups_are_respected() -> void:
	var zone := _bubble()
	zone.wind = Vector2(5000, 0)
	zone.can_hit_mask = 1
	var v := _fire([Transform2D(0.0, Vector2.ZERO)], 0.0)
	step_factory(5)
	assert_eq(v.get_bullet_velocity(0), Vector2.ZERO)


func test_extreme_fields_never_break_a_bullet() -> void:
	for value: float in [1e30, 3e38, -3e38]:
		var zone := _bubble()
		zone.pull = value
		zone.swirl = value
		zone.wind = Vector2(value, -value)
		zone.speed_scale = absf(value)
		var v := _fire([Transform2D(0.3, Vector2(10, 0)), Transform2D(0.0, Vector2.ZERO)])
		step_factory(20)
		assert_eq(broken_bullets(v), [], "field %s" % value)
		zone.free()


func test_a_zone_without_an_answer_or_a_field_leaves_every_bit() -> void:
	var plain := _fire([Transform2D(0.3, Vector2.ZERO)])
	step_factory(50)
	var where := plain.get_bullet_transform(0)
	_bubble()
	var v := _fire([Transform2D(0.3, Vector2.ZERO)])
	step_factory(50)
	assert_eq(v.get_bullet_transform(0), where)
