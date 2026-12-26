extends BlastTest
## BulletFormation2D, bullets leaving their slots and coming back: every aim
## and order, one at a time or all at once, automatic launches, each way to
## return and its limits, reserved slots, recall, and what a launched bullet
## is (an ordinary bullet again: speed, homing, hits, its own lifetime).

const DT := 1.0 / 60.0


func _phases(v: BulletVolley2D) -> Array:
	return range(v.get_amount_bullets()).map(func(i: int) -> int: return v.bullet_get_formation_phase(i))


func _launched(v: BulletVolley2D) -> Array:
	return range(v.get_amount_bullets()).filter(func(i: int) -> bool: return v.bullet_get_formation_phase(i) == BulletFormation2D.PHASE_LAUNCHED)


## Bullet i of the volley in slot i, at rest.
func _seated(f: BulletFormation2D, n: int, speed := 200.0) -> BulletVolley2D:
	f.orbit_speed_degrees = 0.0
	return seat_volley(f, n, H.make_volley_data(n, speed, 30.0))


func test_every_aim() -> void:
	var f := make_formation(4)
	f.rotation = 0.4
	var v := _seated(f, 4)
	var target := make_graze_target(f.position + Vector2(500, 90), &"foes")
	for aim: int in [BulletFormation2D.LAUNCH_OUTWARD, BulletFormation2D.LAUNCH_FORWARD, BulletFormation2D.LAUNCH_AT_TARGET, BulletFormation2D.LAUNCH_KEEP]:
		f.launch_aim = aim
		f.launch_target_group = &"foes"
		var from := origins(v)
		var headings: Array = range(4).map(func(i: int) -> Vector2: return v.get_bullet_direction(i))
		assert_eq(f.launch(), 4)
		for i in 4:
			var expected: Vector2 = {
				BulletFormation2D.LAUNCH_OUTWARD: (from[i] - f.position).normalized(),
				BulletFormation2D.LAUNCH_FORWARD: Vector2.from_angle(0.4),
				BulletFormation2D.LAUNCH_AT_TARGET: from[i].direction_to(target.position),
				BulletFormation2D.LAUNCH_KEEP: headings[i],
			}[aim]
			assert_almost_eq(v.get_bullet_velocity(i), expected * 200.0, Vector2(0.05, 0.05), "aim %d bullet %d" % [aim, i])
		step_factory(6)
		for i in 4:
			assert_almost_eq((origins(v)[i] - from[i]).length(), 20.0, 0.05, "it flies at its own speed")
			assert_lt(absf(angle_difference(v.get_bullet_transform(i).get_rotation(), v.get_bullet_velocity(i).angle())), 0.001, "and looks where it flies")
		f.recall()
		step_factory(60)
		assert_eq(f.get_seated_count(), 4)


func test_travel_aim_flings_along_the_orbit() -> void:
	var f := make_formation(1, Vector2.ZERO)
	f.launch_aim = BulletFormation2D.LAUNCH_TRAVEL
	var v := seat_volley(f, 1)
	step_factory(10)
	var out: Vector2 = origins(v)[0].normalized()
	f.launch()
	assert_lt(absf(v.get_bullet_velocity(0).angle_to(out.rotated(PI / 2))), 0.02)


func test_a_point_or_a_node_overrides_the_aim() -> void:
	var f := make_formation(2)
	var v := _seated(f, 2)
	assert_true(f.launch_slot(1, Vector2(300, 1000)))
	assert_almost_eq(v.get_bullet_velocity(1).normalized(), origins(v)[1].direction_to(Vector2(300, 1000)), Vector2(0.001, 0.001))
	var node := make_graze_target(Vector2(-400, 200))
	assert_eq(f.launch(1, node), 1)
	assert_almost_eq(v.get_bullet_velocity(0).normalized(), origins(v)[0].direction_to(node.position), Vector2(0.001, 0.001))


func test_a_target_launch_waits_for_a_target() -> void:
	var f := make_formation(2)
	f.launch_aim = BulletFormation2D.LAUNCH_AT_TARGET
	f.launch_target_group = &"foes"
	var v := _seated(f, 2)
	assert_eq(f.launch(), 0, "nobody to aim at")
	assert_eq(f.get_seated_count(), 2)
	f.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
	f.auto_launch_interval_sec = 0.1
	f.auto_launch_count = 0
	step_factory(60)
	assert_eq(f.get_seated_count(), 2, "the automatic one waits too")
	make_graze_target(Vector2(900, 200), &"foes")
	step_factory()
	assert_eq(_launched(v).size(), 2, "and goes the moment somebody is there")


func test_a_formation_never_aims_at_what_carries_it() -> void:
	var boss := Node2D.new()
	boss.add_to_group(&"foes")
	add(boss)
	var f := BulletFormation2D.new()
	f.slot_count = 1
	f.radius = 50.0
	f.add_to_group(&"foes")
	f.launch_aim = BulletFormation2D.LAUNCH_AT_TARGET
	f.launch_target_group = &"foes"
	boss.add_child(f)
	_seated(f, 1)
	assert_eq(f.launch(), 0)
	make_graze_target(Vector2(0, 700), &"foes")
	assert_eq(f.launch(), 1)


func test_launch_orders() -> void:
	var f := make_formation(4)
	f.when_full = BulletFormation2D.FULL_FLY_ON
	var v := _seated(f, 4)
	assert_eq(f.launch(2), 2)
	assert_eq(_launched(v), [0, 1], "Slot: the first slots")
	f.recall()
	step_factory(60)
	f.launch_order = BulletFormation2D.ORDER_NEAREST
	f.launch(1, f.position + Vector2(0, -300)) # slot 3 is the one above
	assert_eq(_launched(v), [3], "Nearest: the slot closest to the point")
	f.launch(1)
	assert_eq(_launched(v), [0, 3], "without a point: the slot furthest ahead")
	f.recall()
	step_factory(60)
	v.leave_formation(2)
	f.join(v, 2)
	step_factory(60)
	f.launch_order = BulletFormation2D.ORDER_OLDEST
	f.launch(3)
	assert_eq(_phases(v)[2], BulletFormation2D.PHASE_SEATED, "Oldest: whoever sat down last stays")


func test_one_at_a_time() -> void:
	var f := make_formation(5)
	f.launch_interval_sec = 0.1
	var v := _seated(f, 5)
	assert_eq(f.launch(4), 4, "four will go")
	assert_eq(_launched(v), [0], "the first at once")
	var seen := []
	for i in 24:
		step_factory()
		seen.append(_launched(v).size())
	assert_eq(seen.find(2), 5, "the second after 0.1 s")
	assert_eq(seen.find(3), 11)
	assert_eq(seen.find(4), 17)
	assert_eq(seen.back(), 4, "and no more than asked")


func test_a_recall_ends_a_staggered_launch() -> void:
	var f := make_formation(4)
	f.launch_interval_sec = 0.1
	var v := _seated(f, 4)
	f.launch()
	step_factory(7)
	assert_eq(_launched(v).size(), 2)
	assert_eq(f.recall(), 2)
	step_factory(120)
	assert_eq(f.get_seated_count(), 4, "everyone is back and nobody else left")


func test_min_hold_keeps_fresh_bullets_in() -> void:
	var f := make_formation(2)
	f.launch_min_hold_sec = 0.5
	_seated(f, 1)
	step_factory(20)
	assert_eq(f.launch(), 0)
	step_factory(11)
	assert_eq(f.launch(), 1)


func test_auto_launch_on_an_interval() -> void:
	var f := make_formation(4)
	var v := _seated(f, 4)
	f.auto_launch_interval_sec = 0.5
	f.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
	step_factory(29)
	assert_eq(_launched(v).size(), 0)
	step_factory(2)
	assert_eq(_launched(v).size(), 1, "one every half second")
	step_factory(90)
	assert_eq(_launched(v).size(), 4)


func test_auto_launch_when_full_fires_the_whole_ring() -> void:
	var f := make_formation(3)
	f.auto_launch = BulletFormation2D.AUTO_LAUNCH_WHEN_FULL
	f.auto_launch_interval_sec = 0.2
	f.auto_launch_count = 0
	watch_signals(f)
	var v := quick_volley(2)
	f.join(v)
	step_factory(200)
	assert_eq(_launched(v).size(), 0, "two of three: it waits")
	var w := quick_volley(1)
	f.join(w)
	step_factory(120)
	assert_eq(_launched(v).size() + _launched(w).size(), 3, "full: everyone goes")
	assert_signal_emit_count(f, "formation_filled", 1)
	assert_signal_emit_count(f, "formation_emptied", 1)
	assert_signal_emit_count(f, "bullet_launched", 3)


func test_returning_after_a_time_a_distance_or_a_hit() -> void:
	for how: String in ["return_after_sec", "return_after_distance"]:
		var f := make_formation(1)
		f.radius = 0.0
		f.set(how, 0.5 if how == "return_after_sec" else 100.0) # both: 30 ticks at 200 px/s
		var v := _seated(f, 1)
		watch_signals(f)
		f.launch()
		step_factory(29)
		assert_eq(_phases(v), [BulletFormation2D.PHASE_LAUNCHED], how)
		step_factory(2)
		assert_eq(_phases(v), [BulletFormation2D.PHASE_RETURNING], how)
		step_factory(20)
		assert_eq(_phases(v), [BulletFormation2D.PHASE_SEATED], how)
		assert_eq(get_signal_parameters(f, "bullet_seated"), [v, 0, 0, true], "seated again, as a returning one")
		f.release_all()
		v.clear_all_bullets()


func test_a_bullet_that_hit_something_comes_back() -> void:
	var f := make_formation(1, Vector2(0, 0))
	f.radius = 0.0
	f.return_on_hit = true
	f.launch_aim = BulletFormation2D.LAUNCH_FORWARD
	var data := H.make_volley_data(1, 300.0, 30.0)
	data.bullet_max_collision_count = 0 # hits never end it: a boomerang
	var v := seat_volley(f, 1, data)
	var foe := make_area(Vector2(150, 0), Vector2(20, 60), 8)
	handle_events(factory)
	watch_signals(factory)
	await idle(3)
	for throw in 3:
		assert_eq(f.launch(), 1)
		for i in 120:
			await physics()
			if _phases(v) == [BulletFormation2D.PHASE_SEATED]:
				break
		assert_eq(_phases(v), [BulletFormation2D.PHASE_SEATED], "throw %d came home" % throw)
		assert_eq(int(get_signal_emit_count(factory, "area_entered")), throw + 1, "one hit per throw")
	assert_not_null(foe)


func test_a_bounced_bullet_comes_back() -> void:
	var f := make_formation(1, Vector2(0, 0))
	f.radius = 0.0
	f.return_on_hit = true
	f.launch_aim = BulletFormation2D.LAUNCH_FORWARD
	var data := H.make_volley_data(1, 300.0, 30.0)
	data.monitorable = true
	data.bounce_mask = 4
	data.bullet_max_collision_count = 0
	data.set_collision_mask_from_array([3])
	var v := seat_volley(f, 1, data)
	make_wall(Vector2(150, 0))
	handle_events(factory)
	await idle(3)
	f.launch()
	var came_back := false
	for i in 120:
		await physics()
		came_back = came_back or _phases(v) == [BulletFormation2D.PHASE_RETURNING]
		if came_back and _phases(v) == [BulletFormation2D.PHASE_SEATED]:
			break
	assert_eq(_phases(v), [BulletFormation2D.PHASE_SEATED])
	assert_true(came_back)


func test_max_returns_sends_it_off_for_good() -> void:
	var f := make_formation(1)
	f.return_after_sec = 0.1
	f.max_returns = 2
	var v := _seated(f, 1)
	for i in 2:
		f.launch()
		assert_eq(f.get_free_slot_count(), 0, "its slot is kept for it")
		step_factory(40)
		assert_eq(_phases(v), [BulletFormation2D.PHASE_SEATED], "return %d" % i)
	f.launch()
	assert_eq(f.get_free_slot_count(), 1, "the last throw keeps none")
	step_factory(60)
	assert_eq(_phases(v), [BulletFormation2D.PHASE_LAUNCHED], "it never turns back again")


func test_reserved_slots_wait_for_their_bullet() -> void:
	var f := make_formation(2)
	f.return_after_sec = 0.2
	var v := _seated(f, 2)
	f.launch()
	assert_eq(f.join(quick_volley(1)), 0, "both slots are reserved")
	step_factory(60)
	assert_eq([v.bullet_get_formation_slot(0), v.bullet_get_formation_slot(1)], [0, 1], "each came back to its own")
	f.reserve_slots = false
	f.launch()
	var w := quick_volley(1)
	assert_eq(f.join(w), 1, "not reserved: free for anyone")
	step_factory(60)
	assert_eq(f.get_member_count(), 2, "one returned to the free slot, one found none and flew on")


func test_launch_speed_and_launched_life_time() -> void:
	var f := make_formation(2)
	f.launch_speed = 450.0
	f.launched_life_time_sec = 0.5
	handle_events(factory)
	var v := _seated(f, 2)
	f.launch()
	assert_almost_eq(v.get_bullet_velocity(0).length(), 450.0, 0.05)
	step_factory(29)
	assert_eq(v.get_active_bullet_count(), 2)
	step_factory(2)
	assert_eq(v.get_active_bullet_count(), 0, "half a second after the launch")


func test_a_launched_bullet_homes_again() -> void:
	var f := make_formation(1, Vector2.ZERO)
	f.radius = 0.0
	f.orbit_speed_degrees = 0.0
	f.launch_aim = BulletFormation2D.LAUNCH_FORWARD
	var v := seat_volley(f, 1)
	var target := make_graze_target(Vector2(0, 400))
	v.shared_homing_deque_push_back_node2d_target(target)
	v.homing_smoothing = 8.0
	step_factory(30)
	assert_almost_eq(origins(v)[0], Vector2.ZERO, Vector2(0.01, 0.01), "held: homing waits")
	f.launch()
	var closest := INF
	for i in 180:
		step_factory()
		closest = minf(closest, origins(v)[0].distance_to(target.position))
	assert_lt(closest, 20.0, "launched: it finds its target")


func test_held_bullets_hit_and_are_a_shield() -> void:
	var f := make_formation(8, Vector2.ZERO)
	f.radius = 60.0
	handle_events(factory)
	watch_signals(factory)
	var v := seat_volley(f, 8)
	var foe := make_area(Vector2(400, 0), Vector2(20, 20), 8)
	await idle(3)
	for i in 60:
		foe.position.x -= 6.0
		await physics()
	assert_gt(int(get_signal_emit_count(factory, "area_entered")), 0, "the foe ran into the ring")
	assert_lt(v.get_active_bullet_count(), 8, "and spent bullets of it")
	assert_eq(f.get_free_slot_count(), 8 - v.get_active_bullet_count(), "whose slots are free")


func test_a_launch_from_a_moving_spawner_still_goes_where_it_aims() -> void:
	var f := make_formation(1, Vector2.ZERO)
	f.radius = 0.0
	f.orbit_speed_degrees = 0.0
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 300.0, 30.0), Vector2(0, 120))
	f.join(v)
	step_factory(60)
	f.launch(1, Vector2(1000, 0))
	step_factory(30)
	var at: Vector2 = origins(v)[0]
	assert_almost_eq(at.y, 0.0, 0.05, "what it inherited from its spawner is made up for")
	assert_gt(at.x, 100.0)
