extends BlastTest
## BulletEscort2D, how escorts hunt: they break away from their leader for the
## nearest node of hunt_group, circle it or dive at it, go on to the next one,
## come back, and tell it (escort_broke_away, escort_returned).

const DT := 1.0 / 60.0

var log_of: Array = []


func before_each() -> void:
	await super()
	log_of = []
	factory.escort_broke_away.connect(func(_v: BulletVolley2D, i: int, target: Node2D) -> void: log_of.append(["away", i, target.name if target != null else &""]))
	factory.escort_returned.connect(func(_v: BulletVolley2D, i: int) -> void: log_of.append(["back", i]))
	factory.escort_leader_lost.connect(func(_v: BulletVolley2D, i: int) -> void: log_of.append(["lost", i]))


func _foe(at: Vector2, foe_name := "Foe") -> Node2D:
	var foe := make_graze_target(at, &"prey")
	foe.name = foe_name
	return foe


func _hunter() -> BulletEscort2D:
	var e := BulletEscort2D.new()
	e.turn_with_leader = false
	e.hunt_group = &"prey"
	e.hunt_search_sec = 0.0
	e.smooth_sec = 0.0
	e.travel_speed = 1200.0
	return e


func test_an_escort_circles_the_first_enemy_it_comes_near_and_comes_back() -> void:
	var lead := quick_volley(1, 200.0, 60.0)
	var foe := _foe(Vector2(300, 90))
	var e := _hunter()
	e.hunt_range = 140.0
	e.hunt_radius = 50.0
	var v := escort_ring(lead, 3, 40.0, null, e)
	for tick in 200:
		if range(3).all(func(i: int) -> bool: return v.bullet_get_escort_phase(i) == BulletEscort2D.PHASE_HUNTING):
			break
		var near := range(3).map(func(i: int) -> float: return v.get_bullet_transform(i).origin.distance_to(foe.position))
		step_factory()
		for i in 3:
			if near[i] > 150.0:
				assert_ne(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_HUNTING, "too far away yet")
	step_factory(30)
	for i in 3:
		assert_eq(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_HUNTING)
		assert_eq(v.bullet_get_leader(i), 0, "it still has its leader")
	for tick in 60:
		foe.position += Vector2(1, 2)
		step_factory()
		for i in 3:
			assert_almost_eq(v.get_bullet_transform(i).origin.distance_to(foe.position), 50.0, 0.01, "exactly around a foe that runs")
	assert_eq(min_pair_distance(origins(v)) > 80.0, true, "spread as they stood around their leader")
	assert_eq(log_of.map(func(entry: Array) -> String: return entry[0]), ["away", "away", "away"])
	foe.free()
	step_factory(120)
	for i in 3:
		assert_eq(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_RIDING)
		assert_almost_eq(v.get_bullet_transform(i).origin.distance_to(lead.get_bullet_transform(0).origin), 40.0, 0.01)
	assert_eq(log_of.slice(3).map(func(entry: Array) -> String: return entry[0]), ["back", "back", "back"], "once each, in place")


func test_the_next_target_comes_before_the_way_back() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	var first := _foe(Vector2(100, 0), "First")
	var second := _foe(Vector2(200, 0), "Second")
	var e := _hunter()
	e.hunt_range = 120.0
	e.hunt_radius = 20.0
	var v := escort_ring(lead, 1, 10.0, null, e)
	step_factory(30)
	assert_eq(log_of, [["away", 0, &"First"]])
	first.free()
	step_factory(30)
	assert_eq(log_of, [["away", 0, &"First"], ["away", 0, &"Second"]])
	assert_almost_eq(v.get_bullet_transform(0).origin.distance_to(second.position), 20.0, 0.01)
	e.max_hunts = 2
	second.free()
	_foe(Vector2(200, 40), "Third")
	step_factory(60)
	assert_eq(log_of.slice(2), [["back", 0]], "two hunts were all it had")


func test_hunt_for_sec_and_the_leash_end_a_hunt() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	var foe := _foe(Vector2(100, 0))
	var e := _hunter()
	e.hunt_range = 120.0
	e.hunt_radius = 20.0
	e.hunt_for_sec = 0.5
	e.max_hunts = 1
	var v := escort_ring(lead, 1, 10.0, null, e)
	step_factory(30)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_HUNTING)
	step_factory(30)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_RIDING, "half a second")
	e.hunt_for_sec = 0.0
	e.max_hunts = 0
	e.leash_range = 150.0
	step_factory(20)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_HUNTING)
	foe.position = Vector2(149, 0)
	step_factory(20)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_HUNTING)
	foe.position = Vector2(151, 0)
	step_factory(30)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_RIDING, "too far from the leader, and it stays home")
	assert_eq(log_of.size(), 4)


func test_dive_flies_at_the_target_as_an_ordinary_bullet() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	_foe(Vector2(100, 80))
	var e := _hunter()
	e.hunt_style = BulletEscort2D.HUNT_DIVE
	var v := escort_ring(lead, 1, 10.0, H.make_volley_data(1, 300.0, 30.0), e)
	var from := v.get_bullet_transform(0).origin
	step_factory()
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_NONE)
	assert_almost_eq(v.get_bullet_velocity(0), (Vector2(100, 80) - from).normalized() * 300.0, Vector2(0.1, 0.1))
	assert_eq(log_of, [["away", 0, &"Foe"]])
	assert_null(v.get_escort())


func test_a_diving_bullet_that_can_home_follows_its_target() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	var foe := _foe(Vector2(300, 0))
	var e := _hunter()
	e.hunt_range = 400.0
	e.hunt_style = BulletEscort2D.HUNT_DIVE
	var data := H.make_volley_data(1, 300.0, 30.0)
	data.homing_take_control_of_texture_rotation = true
	var v := escort_ring(lead, 1, 10.0, data, e)
	var nearest := INF
	for tick in 90:
		foe.position += Vector2(0, 3)
		step_factory()
		nearest = minf(nearest, v.get_bullet_transform(0).origin.distance_to(foe.position))
	assert_lt(nearest, 8.0)


func test_a_launch_goes_for_the_nearest_target_in_range() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	_foe(Vector2(0, 90))
	var e := _hunter()
	e.max_hunts = 1
	e.hunt_range = 1.0
	e.launch_after_sec = 0.2
	var v := escort_ring(lead, 1, 10.0, H.make_volley_data(1, 300.0, 30.0), e)
	step_factory(5)
	e.hunt_search_sec = 100.0
	e.hunt_range = 100.0
	step_factory(10)
	assert_almost_eq(v.get_bullet_velocity(0).angle(), PI / 2.0, 0.15)
	assert_eq(log_of, [["away", 0, &"Foe"]])


func test_without_coming_back_it_does_what_it_does_without_a_leader() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	var foe := _foe(Vector2(100, 0))
	var e := _hunter()
	e.comes_back = false
	e.when_leader_ends = BulletEscort2D.LEADER_END_STAY
	e.hunt_radius = 20.0
	var v := escort_ring(lead, 1, 10.0, null, e)
	step_factory(20)
	foe.free()
	step_factory(20)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_STAYING)
	assert_almost_eq(v.get_bullet_transform(0).origin.distance_to(Vector2(100, 0)), 10.0, 0.01, "where the foe fell")
	var next := _foe(Vector2(150, 0), "Next")
	step_factory(20)
	assert_almost_eq(v.get_bullet_transform(0).origin.distance_to(next.position), 20.0, 0.01, "still a hunter")


func test_a_hunt_outlives_the_leader() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	var foe := _foe(Vector2(100, 0))
	var e := _hunter()
	e.hunt_radius = 20.0
	var v := escort_ring(lead, 1, 10.0, H.make_volley_data(1, 100.0, 30.0), e)
	step_factory(20)
	lead.disable_bullet(0)
	step_factory(20)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_HUNTING)
	assert_eq(v.bullet_get_leader(0), -1)
	assert_eq(log_of, [["away", 0, &"Foe"], ["lost", 0]])
	foe.free()
	step_factory(2)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_NONE, "then its leader is gone: it flies on")


func test_recalled_and_sent_off_by_a_script() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	_foe(Vector2(100, 0))
	var e := _hunter()
	e.hunt_radius = 20.0
	var v := escort_ring(lead, 2, 10.0, H.make_volley_data(2, 100.0, 30.0), e)
	step_factory(20)
	e.max_hunts = 1
	assert_true(v.bullet_return_to_leader(0))
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_JOINING)
	step_factory(30)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_RIDING)
	assert_true(v.bullet_break_off(0, Vector2(0, 900)))
	assert_almost_eq(v.get_bullet_velocity(0).angle(), PI / 2.0, 0.05)
	assert_true(v.bullet_break_off(1))
	assert_almost_eq(v.get_bullet_velocity(1).length(), 100.0, 0.01, "outward from what it circled")
	assert_false(v.bullet_break_off(1), "it is nobody's escort any more")
	assert_false(v.bullet_return_to_leader(1))
	assert_null(v.get_escort())


func test_searches_are_spread_over_the_interval() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	var e := _hunter()
	e.hunt_search_sec = 0.5
	e.hunt_range = 1000.0
	var v := escort_ring(lead, 60, 40.0, H.make_volley_data(60, 100.0, 30.0), e)
	step_factory(40)
	_foe(Vector2(300, 0))
	var most := 0
	for tick in 31:
		var before := log_of.size()
		step_factory()
		most = maxi(most, log_of.size() - before)
	assert_eq(log_of.size(), 60, "everyone within the interval")
	assert_lt(most, 5, "never all at once")
	assert_eq(v.bullet_get_escort_phase(59), BulletEscort2D.PHASE_HUNTING)


func test_the_nearest_target_among_many_is_the_nearest_one() -> void:
	seed(7)
	for many in [5, 60]: # below and above the sorted search's threshold
		var foes: Array = []
		for k in many:
			foes.append(_foe(Vector2(randf_range(-900, 900), randf_range(-900, 900)), "F%d_%d" % [many, k]))
		foes[1].position = foes[0].position
		var lead := quick_volley(40, 0.0, 60.0)
		for i in 40:
			lead.teleport_bullet(i, Vector2(randf_range(-900, 900), randf_range(-900, 900)))
		var e := _hunter()
		e.hunt_range = 260.0
		log_of.clear()
		var v := escort_ring(lead, 1, 5.0, H.make_volley_data(40, 100.0, 30.0), e)
		var expected: Array = []
		for i in 40:
			var best: Node2D = null
			for foe: Node2D in foes:
				var away := foe.position.distance_to(v.get_bullet_transform(i).origin)
				if away <= 260.0 and (best == null or away < best.position.distance_to(v.get_bullet_transform(i).origin)):
					best = foe
			if best != null:
				expected.append(["away", i, best.name])
		step_factory()
		log_of.sort_custom(func(a: Array, b: Array) -> bool: return a[1] < b[1])
		assert_eq(log_of, expected, "%d targets" % many)
		factory.clear_active_bullets()
		step_factory()
		for foe: Node2D in foes:
			foe.free()


func test_handlers_may_free_anything() -> void:
	for what in ["target", "leaders", "escorts", "settings", "reset"]:
		var lead := quick_volley(1, 0.0, 60.0)
		var foe := _foe(Vector2(60, 0))
		var e := _hunter()
		var v := escort_ring(lead, 3, 10.0, H.make_volley_data(3, 100.0, 30.0), e)
		var calls := [0]
		var act := func(volley: BulletVolley2D, _i: int, _target: Node2D) -> void:
			calls[0] += 1
			match what:
				"target":
					foe.queue_free()
				"leaders":
					lead.queue_free()
				"escorts":
					volley.queue_free()
				"settings":
					volley.leave_escort()
				"reset":
					factory.reset_deferred()
		factory.escort_broke_away.connect(act)
		await idle(4)
		assert_eq(calls[0], 1 if what == "escorts" else 3, what)
		factory.escort_broke_away.disconnect(act)
		if is_instance_valid(foe):
			foe.free()
		factory.reset()
		await idle(2)


func test_a_spawner_hears_its_escorts_and_the_factory_the_rest() -> void:
	var lead := quick_volley(1, 0.0, 60.0)
	_foe(Vector2(60, 0))
	var sp := make_spawner(H.make_volley_data(2, 100.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.helper_ring_radius = 20.0
	assert_true(sp.shoot_escorts(lead, _hunter()))
	step_factory(2)
	assert_eq(log_of.size(), 2, "nothing connected there: the factory's handler")
	watch_signals(sp)
	log_of.clear()
	assert_true(sp.shoot_escorts(lead, _hunter()))
	step_factory(2)
	assert_signal_emit_count(sp, "escort_broke_away", 2)
	assert_eq(log_of, [])
