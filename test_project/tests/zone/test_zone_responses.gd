extends BlastTest
## BulletZone2D: which bullets it answers and what Clear, Pickups, Let Through,
## pulse(), capacity and ends_lasers do (Reflect: test_zone_reflect).


func _still(points: Array, mask_layer := 4) -> BulletVolley2D:
	var data := H.make_flight_data(H.transforms_at(points), 0.0)
	data.collision_shape = H.make_circle_shape(6.0)
	data.set_collision_mask_from_array([mask_layer])
	return factory.spawn_volley(data)


func _pickup() -> BulletPickupData2D:
	var p := BulletPickupData2D.new()
	p.magnet_delay_sec = 0.05
	p.magnet_acceleration = 4000.0
	p.magnet_max_speed = 1500.0
	p.collect_radius = 20.0
	p.lifetime_sec = 20.0
	return p


# ---- Clear -----------------------------------------------------------------


func test_clear_takes_what_touches_and_tells_the_factory() -> void:
	var zone := make_zone(Vector2.ZERO, 50.0)
	watch_signals(factory)
	watch_signals(zone)
	var v := _still([Vector2(0, 0), Vector2(55, 0), Vector2(57, 0), Vector2(200, 0)])
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [2, 3], "the edge of a bullet counts, a gap does not")
	assert_signal_emit_count(factory, "bullets_cleared", 1)
	var args: Array = get_signal_parameters(factory, "bullets_cleared")
	assert_eq([Array(args[0]), args[1], args[2]], [[Vector2(0, 0), Vector2(55, 0)], v, [0, 1]])
	assert_signal_emitted_with_parameters(zone, "bullets_entered", [v, PackedInt32Array([0, 1]), PackedVector2Array([Vector2(0, 0), Vector2(55, 0)])])
	assert_eq(zone.get_taken_count(), 2)
	step_factory(5)
	assert_signal_emit_count(zone, "bullets_entered", 1)
	assert_signal_emit_count(zone, "bullets_exited", 0, "cleared bullets never leave")


func test_count_bullet_size_off_measures_centers() -> void:
	make_zone(Vector2.ZERO, 50.0).count_bullet_size = false
	var v := _still([Vector2(49, 0), Vector2(51, 0)])
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [1])


func test_the_mask_picks_whose_bullets() -> void:
	var zone := make_zone(Vector2.ZERO, 50.0)
	zone.can_hit_mask = 1 << 0 # only what can hit layer 1
	var players := _still([Vector2.ZERO], 4)
	var foes := _still([Vector2.ZERO], 1)
	step_factory()
	assert_eq([players.get_active_bullet_count(), foes.get_active_bullet_count()], [1, 0])


func test_a_cleared_bullet_splits_and_sounds_like_any_clear() -> void:
	make_zone(Vector2.ZERO, 50.0)
	factory.debug_set_bullet_event_log_enabled(true)
	var v := _still([Vector2.ZERO, Vector2(300, 0)])
	v.set_effect_layers([H.make_effect_layer(EffectLayerData2D.EFFECT_ON_CLEAR)])
	step_factory()
	var causes: Array = factory.debug_get_bullet_event_log().filter(func(e: Dictionary) -> bool: return e.has("cause")).map(func(e: Dictionary) -> String: return e.cause)
	assert_true("clear" in causes, str(causes))
	assert_eq(effect_shard_draws().size(), 1, "its On Clear effect plays")


func test_overlapping_zones_share_the_work_in_tree_order() -> void:
	var first := make_zone(Vector2.ZERO, 50.0)
	var second := make_zone(Vector2(20, 0), 50.0)
	_still([Vector2(10, 0), Vector2(65, 0)])
	step_factory()
	assert_eq([first.get_taken_count(), second.get_taken_count()], [1, 1])


func test_pickups_and_pooled_bullets_are_none_of_its_business() -> void:
	var v := _still([Vector2.ZERO])
	factory.convert_all_bullets_to_pickups(_pickup(), make_graze_target(Vector2(5000, 0)))
	assert_eq(v.get_active_bullet_count(), 0)
	var zone := make_zone(Vector2.ZERO, 3000.0)
	step_factory(10)
	assert_eq(zone.get_taken_count(), 0)
	assert_eq(zone.count_bullets(), 0)


# ---- Capacity --------------------------------------------------------------


func test_capacity_lets_the_rest_through_and_refill_brings_it_back() -> void:
	var zone := make_zone(Vector2.ZERO, 50.0)
	zone.capacity = 3
	zone.speed_scale = 0.5
	watch_signals(zone)
	var v := _still([Vector2(0, 0), Vector2(5, 0), Vector2(10, 0), Vector2(15, 0), Vector2(20, 0)])
	step_factory()
	assert_eq(v.get_active_bullet_count(), 2)
	assert_eq([zone.get_taken_count(), zone.is_used_up()], [3, true])
	assert_signal_emit_count(zone, "used_up", 1)
	v.all_bullets_set_speed(60.0)
	step_factory(10)
	assert_eq(v.get_active_bullet_count(), 2, "nothing more")
	assert_almost_eq(v.get_bullet_transform(3).origin.x, 25.0, 1e-2, "and its field is gone with it")
	zone.refill()
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0)
	assert_signal_emit_count(zone, "used_up", 1, "two of three")


func test_a_shield_with_capacity_reflects_exactly_that_many() -> void:
	var zone := make_zone(Vector2.ZERO, 50.0, BulletZone2D.RESPONSE_REFLECT)
	zone.capacity = 2
	var data := H.make_flight_data(H.transforms_at([Vector2(-80, 0), Vector2(-80, 5), Vector2(-80, 10), Vector2(-80, 15)]), 600.0)
	var v: BulletVolley2D = factory.spawn_volley(data)
	step_factory(30)
	var back := range(4).filter(func(i: int) -> bool: return v.get_bullet_velocity(i).x < 0.0)
	assert_eq(back.size(), 2)
	assert_eq(zone.get_taken_count(), 2)


# ---- Let Through -----------------------------------------------------------


func test_let_through_reports_the_visit_and_touches_nothing() -> void:
	var zone := make_zone(Vector2(200, 0), 50.0, BulletZone2D.RESPONSE_LET_THROUGH)
	watch_signals(zone)
	var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data([Transform2D(0.0, Vector2.ZERO)], 600.0))
	var twin: BulletVolley2D = factory.spawn_volley(H.make_flight_data([Transform2D(0.0, Vector2(0, 5000))], 600.0))
	step_factory(60)
	assert_eq(v.get_bullet_transform(0).origin.x, twin.get_bullet_transform(0).origin.x)
	assert_signal_emit_count(zone, "bullets_entered", 1)
	assert_signal_emit_count(zone, "bullets_exited", 1)
	assert_eq(get_signal_parameters(zone, "bullets_exited"), [v, PackedInt32Array([0])])
	assert_eq(zone.get_taken_count(), 0, "it takes nothing")


func test_a_bullet_that_dies_in_the_zone_never_exits() -> void:
	var zone := make_zone(Vector2.ZERO, 50.0, BulletZone2D.RESPONSE_LET_THROUGH)
	watch_signals(zone)
	var v := _still([Vector2.ZERO, Vector2(10, 0)])
	step_factory()
	v.clear_bullet(0)
	step_factory()
	v.enable_bullet(0)
	step_factory()
	assert_signal_emit_count(zone, "bullets_exited", 0)
	assert_signal_emit_count(zone, "bullets_entered", 2, "woken, it is a new bullet")
	assert_eq(get_signal_parameters(zone, "bullets_entered", 1)[1], PackedInt32Array([0]))


# ---- Pickups ---------------------------------------------------------------


func test_pickups_fly_to_the_zone_or_its_collector() -> void:
	var zone := make_zone(Vector2(100, 0), 50.0, BulletZone2D.RESPONSE_PICKUPS)
	zone.pickup = _pickup()
	watch_signals(factory)
	var v := _still([Vector2(100, 0), Vector2(120, 0), Vector2(400, 0)])
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [2])
	assert_signal_emit_count(factory, "bullets_converted", 1)
	assert_eq(zone.get_taken_count(), 2)
	for i in 200:
		step_factory()
		if get_signal_emit_count(factory, "pickup_collected") >= 2:
			break
	assert_signal_emit_count(factory, "pickup_collected", 2)
	assert_eq(get_signal_parameters(factory, "pickup_collected")[0], zone, "an empty collector_path is the zone itself")
	var hero := make_graze_target(Vector2(700, 0))
	zone.collector_path = zone.get_path_to(hero)
	_still([Vector2(100, 0)])
	for i in 200:
		step_factory()
		if get_signal_emit_count(factory, "pickup_collected") >= 3:
			break
	assert_eq(get_signal_parameters(factory, "pickup_collected")[0], hero)


func test_pickups_without_pickup_data_say_so_once() -> void:
	make_zone(Vector2.ZERO, 50.0, BulletZone2D.RESPONSE_PICKUPS)
	var v := _still([Vector2.ZERO])
	step_factory(5)
	expect_error_sequence(["BulletZone2D: response is Pickups but pickup is empty, bullets fly through."])
	assert_eq(v.get_active_bullet_count(), 1)


# ---- pulse, count_bullets, contains_point ----------------------------------


func test_pulse_answers_everyone_once_even_while_off() -> void:
	var zone := make_zone(Vector2.ZERO, 50.0)
	zone.enabled = false
	var v := _still([Vector2(0, 0), Vector2(30, 0), Vector2(300, 0)])
	step_factory(3)
	assert_eq(zone.count_bullets(), 2)
	assert_eq(v.get_active_bullet_count(), 3, "off, it does nothing on its own")
	assert_eq(zone.pulse(), 2)
	assert_eq(v.get_active_bullet_count(), 1)
	assert_eq(zone.pulse(), 0)
	zone.capacity = 2
	_still([Vector2(0, 0)])
	assert_eq(zone.pulse(), 0, "used up")


func test_a_parry_pulse_turns_what_is_around() -> void:
	var zone := make_zone(Vector2.ZERO, 80.0, BulletZone2D.RESPONSE_REFLECT)
	zone.enabled = false
	zone.reflect_mode = BulletZone2D.REFLECT_OUTWARD
	var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data([Transform2D(0.0, Vector2(-60, 0)), Transform2D(PI, Vector2(40, 30))], 200.0))
	assert_eq(zone.pulse(), 2)
	assert_almost_eq(v.get_bullet_direction(0), Vector2.LEFT, Vector2.ONE * 1e-4)
	assert_almost_eq(v.get_bullet_direction(1), Vector2(0.8, 0.6), Vector2.ONE * 1e-4)
	assert_eq(origins(v), [Vector2(-60, 0), Vector2(40, 30)], "a pulse moves nothing")


func test_a_pulse_inside_the_shield_step_never_answers_twice() -> void:
	var zone := make_zone(Vector2.ZERO, 80.0, BulletZone2D.RESPONSE_REFLECT)
	var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data([Transform2D(0.0, Vector2(-100, 0))], 600.0))
	step_factory(3)
	assert_lt(v.get_bullet_velocity(0).x, 0.0, "reflected")
	var heading := v.get_bullet_velocity(0)
	zone.pulse()
	assert_eq(v.get_bullet_velocity(0), heading, "a mirror never turns one on its way out")
	step_factory(20)
	assert_eq(v.get_bullet_velocity(0), heading)


func test_pulse_out_of_the_tree_refuses() -> void:
	var zone := BulletZone2D.new()
	assert_eq(zone.pulse(), 0)
	expect_error_sequence(["BulletZone2D.pulse: the zone is not in the scene tree, nothing answered."])
	assert_eq(zone.count_bullets(), 0)
	zone.free()


func test_contains_point_knows_every_shape() -> void:
	var zone := make_zone(Vector2(100, 0), 50.0)
	assert_eq([zone.contains_point(Vector2(149, 0)), zone.contains_point(Vector2(151, 0))], [true, false])
	zone.inner_radius = 20.0
	assert_eq([zone.contains_point(Vector2(100, 0)), zone.contains_point(Vector2(125, 0))], [false, true])
	zone.shape = BulletZone2D.SHAPE_RECTANGLE
	zone.size = Vector2(200, 20)
	zone.rotation = PI / 2
	assert_eq([zone.contains_point(Vector2(100, 90)), zone.contains_point(Vector2(190, 0))], [true, false])
	zone.scale = Vector2(0.5, 1)
	assert_false(zone.contains_point(Vector2(100, 90)), "scaled with the node")
	assert_false(zone.contains_point(Vector2(NAN, 0)))
	expect_error_sequence(["BulletZone2D.contains_point: position must be finite."])


# ---- Lasers ----------------------------------------------------------------


func test_ends_lasers_ends_every_beam_it_touches() -> void:
	var zone := make_zone(Vector2(200, 0), 30.0)
	var laser: LaserVolley2D = factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.1, 400.0), [Transform2D(0.0, Vector2.ZERO)])
	var other: LaserVolley2D = factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.1, 400.0), [Transform2D(0.0, Vector2(0, 300))])
	step_factory(3)
	assert_eq(laser.get_phase(), LaserVolley2D.PHASE_ACTIVE, "only when asked")
	zone.ends_lasers = true
	step_factory(2)
	assert_eq([laser.get_phase(), other.get_phase()], [LaserVolley2D.PHASE_FADING, LaserVolley2D.PHASE_ACTIVE])
	assert_eq(zone.get_taken_count(), 1)
	# A small fast one never skips a beam.
	zone.radius = 2.0
	zone.position = Vector2(200, 200)
	zone.reset_sweep()
	step_factory()
	zone.position.y = 420.0
	step_factory(2)
	assert_eq(other.get_phase(), LaserVolley2D.PHASE_FADING)


func test_an_arc_ends_only_the_lasers_that_cross_it() -> void:
	var zone := make_zone(Vector2(200, 0), 60.0)
	zone.ends_lasers = true
	zone.inner_radius = 50.0
	zone.arc_degrees = 90.0 # open to the left, where these come from
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	d.width = 4.0
	var stops_inside := factory.spawn_laser(d, [Transform2D()] as Array[Transform2D])
	d = d.duplicate()
	d.length = 400.0
	var crosses := factory.spawn_laser(d, [Transform2D()] as Array[Transform2D])
	step_factory(2)
	assert_eq([stops_inside.is_hitting(), crosses.is_hitting()], [true, false])


func test_ends_lasers_goes_by_the_mask_and_the_capacity() -> void:
	var zone := make_zone(Vector2.ZERO, 30.0)
	zone.ends_lasers = true
	zone.can_hit_mask = 1 << 30
	var laser: LaserVolley2D = factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.1), [Transform2D.IDENTITY])
	step_factory(3)
	assert_eq(laser.get_phase(), LaserVolley2D.PHASE_ACTIVE)
	zone.can_hit_mask = 0
	zone.capacity = 1
	var second: LaserVolley2D = factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.1), [Transform2D.IDENTITY])
	step_factory(3)
	assert_eq([laser.get_phase(), second.get_phase()].count(LaserVolley2D.PHASE_ACTIVE), 1)
	assert_true(zone.is_used_up())


# ---- Under real physics ----------------------------------------------------


func test_a_wall_behind_a_clearing_zone_is_never_hit() -> void:
	make_zone(Vector2(200, 0), 40.0)
	make_area(Vector2(200, 0), Vector2(20, 20), 8)
	watch_signals(factory)
	factory.spawn_volley(H.make_flight_data([Transform2D(0.0, Vector2.ZERO)], 900.0))
	await idle(40)
	assert_signal_emit_count(factory, "area_entered", 0)
	assert_signal_emit_count(factory, "bullets_cleared", 1)
