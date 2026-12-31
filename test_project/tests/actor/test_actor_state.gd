extends BlastTest
## Positions are in world pixels. Paths are relative to the state.
## own process: long


func _moving(mode: ActorState2D.Move) -> BulletActor2D:
	var actor := BulletActor2D.new()
	actor.target_group = &"prey"
	actor.speed = 60
	actor.seed = 1234
	actor.turn_speed_degrees = 0
	var s := ActorState2D.new()
	s.name = "Moving"
	s.move = mode
	actor.add_child(s)
	var stop := ActorState2D.new()
	stop.name = "Stop"
	actor.add_child(stop)
	add(actor)
	return actor


func _prey(at: Vector2) -> Node2D:
	var foe := Node2D.new()
	foe.position = at
	foe.add_to_group(&"prey")
	add(foe)
	return foe


func test_chase_face_and_lose_the_target() -> void:
	var foe := _prey(Vector2(0, 100))
	var a := _moving(ActorState2D.MOVE_CHASE)
	a.get_child(0).ends_on_target_lost = true
	await idle(5)
	assert_eq(a.position, Vector2(0, 5))
	assert_almost_eq(a.rotation, PI / 2, 0.0001)
	foe.free()
	await idle(1)
	assert_eq(a.position, Vector2(0, 5))
	assert_eq(a.get_state(), &"Stop")


func test_dash_locks_before_windup_then_teleports_home() -> void:
	var foe := _prey(Vector2(100, 0))
	var a := _moving(ActorState2D.MOVE_DASH)
	a.get_child(0).windup_sec = 0.05
	a.get_child(0).distance = 10
	a.get_child(1).move = ActorState2D.MOVE_RETURN
	a.get_child(1).teleport = true
	await idle(2)
	foe.position = Vector2(0, 100)
	assert_eq(a.position, Vector2.ZERO)
	await idle(11)
	assert_eq(a.position, Vector2(10, 0))
	assert_eq(a.get_state(), &"Stop")
	await idle(1)
	assert_eq(a.position, Vector2.ZERO)


func test_orbit_and_keep_distance() -> void:
	var foe := _prey(Vector2(100, 0))
	var a := _moving(ActorState2D.MOVE_ORBIT)
	a.get_child(0).radius = 100
	var b := _moving(ActorState2D.MOVE_KEEP_DISTANCE)
	b.get_child(0).min_distance = 110
	await idle(8)
	assert_almost_eq(a.position.distance_to(foe.position), 100.0, 0.001)
	assert_lt(a.position.y, -7.9)
	assert_eq(b.position, Vector2(-8, 0))
	await idle(10)
	assert_lt(b.position.y, -7.9)
	assert_almost_eq(b.position.distance_to(foe.position), 110.0, 0.001)


func test_path_starts_nearby_and_survives_removal(mode = use_parameters([0, 1, 2])) -> void:
	var a := _moving(ActorState2D.MOVE_PATH)
	var path := Path2D.new()
	path.curve = Curve2D.new()
	path.curve.add_point(Vector2(-20, 0))
	path.curve.add_point(Vector2(10, 0))
	add(path)
	var state := a.get_child(0) as ActorState2D
	state.path_mode = mode
	state.path = state.get_path_to(path)
	await idle(3)
	assert_almost_eq(a.position.x, 3.0, 0.01)
	await idle(10)
	assert_almost_eq(a.position.x, [-17.0, 7.0, 10.0][mode], 0.01)
	assert_eq(a.get_state(), &"Stop" if mode == 2 else &"Moving")
	path.free()
	var last := a.position
	await idle(4)
	assert_eq(a.position, last)


func test_seeded_wander_repeats() -> void:
	var a := _moving(ActorState2D.MOVE_WANDER)
	var b := _moving(ActorState2D.MOVE_WANDER)
	for n in [a, b]:
		n.get_child(0).radius = 6
		n.get_child(0).pause_sec = 0.05
	for i in 12:
		await idle(5)
		assert_eq(a.position, b.position)
		assert_lte(a.position.length(), 6.001)
	assert_ne(a.position, Vector2.ZERO)


## The same seed walks the same way on every platform. C++ leaves the order of two rolls in one
## expression to the compiler: Clang (macOS, Android, web) went somewhere else than GCC (Linux).
func test_a_seeded_wander_rolls_the_distance_before_the_direction() -> void:
	var a := _moving(ActorState2D.MOVE_WANDER)
	a.seed = 567
	var start := a.position
	await physics(4)
	var rng := RandomNumberGenerator.new()
	rng.seed = 567
	rng.randf() # how far
	var way := Vector2.from_angle(rng.randf() * TAU)
	assert_almost_eq((a.position - start).normalized(), way, Vector2(0.001, 0.001), "the second roll is the direction")


func test_configuration_and_refusals() -> void:
	var a := _moving(ActorState2D.MOVE_PATH)
	var s := a.get_child(0) as ActorState2D
	s.next = ActorState2D.NEXT_NAMED
	s.next_state = &"Unknown"
	assert_eq(s.get_setup_warnings().size(), 2)
	a.target_group = &""
	s.move = ActorState2D.MOVE_DASH
	assert_eq(s.get_setup_warnings().size(), 2)
	s.below_health = 1.5
	expect_error("ActorState2D: below_health must be between 0 and 1, keeping the old value.")
	assert_eq(s.below_health, 1.0)
	a.speed = INF
	expect_error("BulletActor2D: speed must be a finite number >= 0, keeping the old value.")
	assert_eq(a.speed, 60.0)


func test_navigation_routes_around_a_wall_and_retries_after_map_sync(crowded = use_parameters([false, true])) -> void:
	# On a busy computer the background worker still answers with the region
	# of the run before, long after it was freed: this map waits for its own.
	NavigationServer2D.map_set_use_async_iterations(get_tree().root.world_2d.navigation_map, false)
	await physics(2)
	var prey := _prey(Vector2(100, 0))
	var a := _moving(ActorState2D.MOVE_NAVIGATE)
	if crowded:
		a.set("separation_radius", 15.0)
		_crowd_member(Vector2(-1, 0))
	a.speed = 180
	var state := a.get_child(0) as ActorState2D
	state.repath_sec = 0.1
	state.navigation_layers = 2
	state.arrive_distance = 1.0
	await idle(10)
	assert_eq(a.position, Vector2.ZERO)
	var region := NavigationRegion2D.new()
	# Simulation ticks can outrun the background navigation worker under load.
	# Synchronize this fixture and prove the world map is ready before timing it.
	var map := a.get_world_2d().navigation_map
	NavigationServer2D.region_set_use_async_iterations(region.get_rid(), false)
	var poly := NavigationPolygon.new()
	poly.vertices = PackedVector2Array([
		Vector2(-10,-10), Vector2(30,-10), Vector2(30,40), Vector2(30,60),
		Vector2(-10,60), Vector2(70,40), Vector2(70,60), Vector2(70,-10),
		Vector2(110,-10), Vector2(110,60), Vector2(140,-10), Vector2(160,-10),
		Vector2(160,10), Vector2(140,10)])
	for indices in [[0,1,2,3,4], [2,5,6,3], [7,8,9,6,5], [10,11,12,13]]:
		poly.add_polygon(PackedInt32Array(indices))
	region.navigation_polygon = poly
	region.navigation_layers = 2
	prey.position.x = 150
	add(region)
	var path := PackedVector2Array()
	var deadline := Time.get_ticks_msec() + 5000
	while path.is_empty() and Time.get_ticks_msec() < deadline:
		await idle(1)
		if NavigationServer2D.map_get_iteration_id(map) > 0:
			path = NavigationServer2D.map_get_path(map, Vector2.ZERO, Vector2(100, 0), true, 2)
	assert_gt(NavigationServer2D.map_get_iteration_id(map), 0)
	assert_gte(path.size(), 4, "a complete route around the wall")
	await idle(15)
	assert_eq(a.position, Vector2.ZERO)
	prey.position.x = 100
	var went_around := false
	for i in 90:
		await idle(1)
		if a.position.x > 30 and a.position.x < 70:
			went_around = true
			assert_gte(a.position.y, 39.99)
		if a.get_state() == &"Stop":
			break
	assert_true(went_around, "route %s, final position %s" % [path, a.position])
	assert_lte(a.position.distance_to(prey.position), 1.0)
	assert_eq(a.get_state(), &"Stop")


func test_a_dash_waits_for_its_target() -> void:
	var a := BulletActor2D.new()
	a.speed = 600.0
	a.target_group = &"late"
	var dash := ActorState2D.new()
	dash.move = ActorState2D.MOVE_DASH
	dash.distance = 100.0
	dash.windup_sec = 0.1
	dash.max_times = 1
	a.add_child(dash)
	add(a)
	await idle(30)
	var foe := Node2D.new()
	foe.position = Vector2(300, 0)
	foe.add_to_group(&"late")
	add(foe)
	a.search_interval_sec = 0.0
	await idle(4)
	assert_eq(a.position, Vector2.ZERO, "the windup counts from the moment it has a target")
	foe.position = Vector2(0, 300)
	await idle(20)
	assert_almost_eq(a.position, Vector2(100, 0), Vector2(0.01, 0.01), "where the target was when it was locked")
	var b := BulletActor2D.new()
	b.target_group = &"nobody"
	var short := ActorState2D.new()
	short.name = "Short"
	short.move = ActorState2D.MOVE_DASH
	short.duration_sec = 0.1
	short.max_times = 1
	b.add_child(short)
	add(b)
	await idle(3)
	assert_eq(b.get_state(), &"Short")
	await idle(6)
	assert_eq(b.get_state(), &"", "its duration ends it without a target")


## Whatever is left of a step at a corner and of a tick at the end of a state
## or a pause goes on into the next one: the tick rate changes nothing.
func test_the_rest_of_a_tick_is_never_lost() -> void:
	var walked := {}
	var changes := {}
	var before := Engine.physics_ticks_per_second
	for hz: int in [30, 60, 240]:
		Engine.physics_ticks_per_second = hz
		var walkers := []
		for move in [ActorState2D.MOVE_PATROL, ActorState2D.MOVE_WANDER]:
			var a := BulletActor2D.new()
			a.speed = 100.0
			a.seed = 5
			var state := ActorState2D.new()
			state.move = move
			state.points = PackedVector2Array([Vector2.ZERO, Vector2(10.5, 0), Vector2(10.5, 10.5), Vector2(0, 10.5)])
			state.radius = 40.0
			state.pause_sec = 0.11
			a.add_child(state)
			add_child(a)
			walkers.append(a)
		var c := BulletActor2D.new()
		var count := [0]
		for i in 2:
			var state := ActorState2D.new()
			state.duration_sec = 0.11
			c.add_child(state)
		add_child(c)
		c.state_changed.connect(func(_from, _to): count[0] += 1)
		for i in int(hz * 4.35):
			await get_tree().physics_frame
			for k in walkers.size():
				if is_equal_approx(walkers[k].get_state_time(), 4.0):
					walked[[hz, k]] = walkers[k].position
		changes[hz] = count[0]
		for a in walkers + [c]:
			a.free()
	Engine.physics_ticks_per_second = before
	# After 4 s: 400 px along a square of 42 px, 22 px into its tenth round.
	for hz in [30, 60, 240]:
		assert_almost_eq(walked[[hz, 0]], Vector2(9.5, 10.5), Vector2(0.05, 0.05), "patrol at %d ticks" % hz)
		assert_almost_eq(walked[[hz, 1]], walked[[240, 1]], Vector2(0.05, 0.05), "wander at %d ticks" % hz)
		assert_eq(changes[hz], 40, "0.11 s states at %d ticks" % hz)


func test_moves_say_what_they_lack() -> void:
	var a := BulletActor2D.new()
	var states := {}
	for move in ["CHASE", "KEEP_DISTANCE", "ORBIT", "DASH", "NAVIGATE", "PATROL", "STAY", "WANDER", "RETURN"]:
		var state := ActorState2D.new()
		state.move = ClassDB.class_get_integer_constant("ActorState2D", "MOVE_" + move)
		a.add_child(state)
		states[move] = state
	add(a)
	var names := {"CHASE": "Chase", "KEEP_DISTANCE": "Keep Distance", "ORBIT": "Orbit", "DASH": "Dash", "NAVIGATE": "Navigate"}
	for move in names:
		var shown: String = names[move]
		assert_eq(states[move].get_setup_warnings(), PackedStringArray(["Choose a target group or path on the actor before using %s." % shown]))
	assert_eq(states["PATROL"].get_setup_warnings(), PackedStringArray(["Add points for this movement."]))
	for move in ["STAY", "WANDER", "RETURN"]:
		assert_eq(states[move].get_setup_warnings(), PackedStringArray(), move)
	a.target_group = &"x"
	states["PATROL"].points = PackedVector2Array([Vector2.ZERO])
	for move in states:
		assert_eq(states[move].get_setup_warnings(), PackedStringArray(), move)


func _crowd_member(at: Vector2, mode := ActorState2D.MOVE_STAY) -> BulletActor2D:
	var actor := _moving(mode)
	actor.position = at
	actor.set("separation_radius", 15.0)
	actor.set("separation_strength", 600.0)
	return actor


func test_coincident_crowd_separates_deterministically_and_settles() -> void:
	var previous: Array[Vector2] = []
	for run in 2:
		var actors: Array[BulletActor2D] = []
		for i in 8:
			actors.append(_crowd_member(Vector2.ZERO))
		await idle(120)
		var positions: Array[Vector2] = []
		for a in actors:
			for at in positions:
				assert_gt(a.position.distance_to(at), 29.9)
			positions.append(a.position)
		if run:
			assert_eq(positions, previous)
		previous = positions
		await idle(15)
		for i in actors.size():
			assert_eq(actors[i].position, positions[i], "no trembling")
			actors[i].queue_free()
		await idle(1)


func test_chasers_settle_with_a_gap_and_frozen_neighbors_stay_put() -> void:
	_prey(Vector2.ZERO)
	var left := _crowd_member(Vector2(-40, 0), ActorState2D.MOVE_CHASE)
	var right := _crowd_member(Vector2(40, 0), ActorState2D.MOVE_CHASE)
	await idle(90)
	assert_gt(right.position.x - left.position.x, 25.0)
	var settled := left.position
	await idle(10)
	assert_eq(left.position, settled)
	left.set("time_scale", 0.0)
	right.position = left.position
	await idle(2)
	assert_eq(left.position, settled)
	assert_gt(right.position.distance_to(settled), 1.0)


func test_zero_radius_or_strength_disables_separation() -> void:
	var a := _crowd_member(Vector2.ZERO)
	var b := _crowd_member(Vector2.ZERO)
	a.set("separation_radius", 0.0)
	await idle(2)
	assert_eq([a.position, b.position], [Vector2.ZERO, Vector2.ZERO])
	a.set("separation_radius", 15.0)
	b.set("separation_strength", 0.0)
	await idle(2)
	assert_eq([a.position, b.position], [Vector2.ZERO, Vector2.ZERO])
	b.set("separation_strength", 600.0)
	await idle(1)
	assert_gt(a.position.distance_to(b.position), 0.0)


func test_crowd_push_stops_at_a_wall_in_the_actor_mask() -> void:
	var wall := StaticBody2D.new()
	wall.collision_layer = 16
	wall.position = Vector2(24, 0)
	var shape := CollisionShape2D.new()
	var rect := RectangleShape2D.new()
	rect.size = Vector2(2, 200)
	shape.shape = rect
	wall.add_child(shape)
	add(wall)
	var a := _crowd_member(Vector2.ZERO)
	a.collision_mask = 16
	var b := _crowd_member(Vector2(-2, 0))
	b.time_scale = 0.0
	await idle(20)
	assert_gt(a.position.x, 0.0)
	assert_lte(a.position.x, 8.01, "right edge stays left of the wall")


func test_separation_rejects_bad_distances_and_rates() -> void:
	var a := _crowd_member(Vector2.ZERO)
	for prop in ["separation_radius", "separation_strength"]:
		var old = a.get(prop)
		for bad in [NAN, INF, -INF, -0.5]:
			a.set(prop, bad)
			assert_eq(a.get(prop), old)
		expect_errors_containing("BulletActor2D: %s must be a finite number >= 0, keeping the old value." % prop, 4)


func test_crowd_cannot_push_a_path_follower_off_its_curve() -> void:
	var a := _crowd_member(Vector2.ZERO, ActorState2D.MOVE_PATH)
	var path := Path2D.new()
	path.curve = Curve2D.new()
	path.curve.add_point(Vector2.ZERO)
	path.curve.add_point(Vector2(100, 0))
	add(path)
	var state := a.get_child(0) as ActorState2D
	state.path = state.get_path_to(path)
	var b := _crowd_member(Vector2(0, -1))
	await idle(5)
	assert_almost_eq(a.position, Vector2(5, 0), Vector2(0.01, 0.01))
	assert_lt(b.position.y, -1.0)


func _horde(gap: float, count: int) -> Array[BulletActor2D]:
	var actors: Array[BulletActor2D] = []
	for i in count:
		var actor := _crowd_member(Vector2(i % 12, i / 12) * gap, ActorState2D.MOVE_CHASE)
		actor.speed = 120
		actor.collision_layer = 0
		actors.append(actor)
	return actors


func _least_gap(actors: Array[BulletActor2D]) -> float:
	var least := INF
	for i in actors.size():
		for j in i:
			least = minf(least, actors[i].position.distance_to(actors[j].position))
	return least


func _mean_x(actors: Array[BulletActor2D]) -> float:
	var total := 0.0
	for actor in actors:
		total += actor.position.x
	return total / actors.size()


func test_marching_crowd_keeps_its_speed_and_spreads_at_every_tick_rate() -> void:
	_prey(Vector2(100000, 0))
	var original := Engine.physics_ticks_per_second
	var spread := {}
	for hz in [30, 60, 120, 240]:
		Engine.physics_ticks_per_second = hz
		await physics()
		for gap in [29, 20, 8]:
			var actors := _horde(gap, 144)
			for sec in 4:
				var before := _mean_x(actors)
				await physics(hz)
				assert_gte(_mean_x(actors) - before, 114.0, "%d Hz, gap %d, second %d" % [hz, gap, sec + 1])
				if gap == 8 and sec == 0:
					spread[hz] = _least_gap(actors)
					assert_gte(spread[hz], 21.0, "%d Hz" % hz)
			for actor in actors:
				actor.free()
	Engine.physics_ticks_per_second = original
	assert_almost_eq(spread[60], spread[120], spread[120] * 0.1)


func test_sixty_chasers_come_to_rest_around_a_stationary_target(hz = use_parameters([30, 60, 120, 240])) -> void:
	var original := Engine.physics_ticks_per_second
	Engine.physics_ticks_per_second = hz
	_prey(Vector2.ZERO)
	await physics()
	var actors := _horde(8, 60)
	await physics(10 * hz)
	var positions := actors.map(func(a): return a.position)
	var drift := 0.0
	for frame in hz:
		await physics()
		for i in actors.size():
			drift = maxf(drift, actors[i].position.distance_to(positions[i]))
	Engine.physics_ticks_per_second = original
	assert_lt(drift, 0.001)
	assert_gte(_least_gap(actors), 21.0)


func test_navigation_repaths_keep_their_staggered_phase() -> void:
	var region := NavigationRegion2D.new()
	NavigationServer2D.region_set_use_async_iterations(region.get_rid(), false)
	var poly := NavigationPolygon.new()
	poly.vertices = PackedVector2Array([Vector2(-200,-20), Vector2(200,-20), Vector2(200,20), Vector2(-200,20)])
	poly.add_polygon(PackedInt32Array([0,1,2,3]))
	region.navigation_polygon = poly
	add(region)
	var map := region.get_world_2d().navigation_map
	var deadline := Time.get_ticks_msec() + 5000
	while Time.get_ticks_msec() < deadline:
		await idle(1)
		if NavigationServer2D.map_get_iteration_id(map) > 0 and not NavigationServer2D.map_get_path(map, Vector2.ZERO, Vector2(100, 0), true).is_empty():
			break
	var prey := _prey(Vector2(100, 0))
	var actor := _moving(ActorState2D.MOVE_NAVIGATE)
	actor.get_child(0).repath_sec = 0.11
	var turns := []
	for i in 60:
		var x := actor.position.x
		await idle(1)
		if (actor.position.x - x) * prey.position.x > 0:
			turns.append(i)
			prey.position.x *= -1
			if turns.size() == 6:
				break
	assert_eq(turns.size(), 6)
	if turns.size() == 6:
		assert_eq(turns[5] - turns[0], 33, "five 0.11 s waits at 60 Hz")


func test_disabled_and_prescribed_route_actors_act_as_fixed_crowd_neighbors() -> void:
	var live_ref := _crowd_member(Vector2(10, 0), ActorState2D.MOVE_STAY)
	live_ref.separation_radius = 20.0
	live_ref.separation_strength = 120.0
	var frozen := _crowd_member(Vector2(0, 0), ActorState2D.MOVE_STAY)
	frozen.separation_radius = 20.0
	frozen.separation_strength = 120.0
	frozen.time_scale = 0.0

	var live_dis := _crowd_member(Vector2(10, 300), ActorState2D.MOVE_STAY)
	live_dis.separation_radius = 20.0
	live_dis.separation_strength = 120.0
	var disabled := _crowd_member(Vector2(0, 300), ActorState2D.MOVE_STAY)
	disabled.separation_radius = 20.0
	disabled.separation_strength = 120.0
	disabled.process_mode = Node.PROCESS_MODE_DISABLED

	var live_patrol := _crowd_member(Vector2(10, 600), ActorState2D.MOVE_STAY)
	live_patrol.separation_radius = 20.0
	live_patrol.separation_strength = 120.0
	var patrol := _crowd_member(Vector2(0, 600), ActorState2D.MOVE_PATROL)
	patrol.separation_radius = 20.0
	patrol.separation_strength = 120.0
	patrol.speed = 0.0
	(patrol.get_child(0) as ActorState2D).points = PackedVector2Array([Vector2.ZERO, Vector2(0, 200)])

	await idle(15)
	var d_ref := live_ref.position.distance_to(frozen.position)
	assert_almost_eq(live_dis.position.distance_to(disabled.position), d_ref, 0.01, "PROCESS_MODE_DISABLED acts as a fixed neighbor")
	assert_almost_eq(live_patrol.position.distance_to(patrol.position), d_ref, 0.01, "prescribed MOVE_PATROL acts as a fixed neighbor")


func test_crowd_handles_huge_separation_radius_and_mixed_radii_packed_cells() -> void:
	var huge_a := _crowd_member(Vector2(0, 0), ActorState2D.MOVE_STAY)
	var huge_b := _crowd_member(Vector2(10, 0), ActorState2D.MOVE_STAY)
	huge_a.separation_radius = 2.5e38
	huge_b.separation_radius = 2.5e38
	huge_a.separation_strength = 120.0
	huge_b.separation_strength = 120.0
	await idle(10)
	assert_true(huge_a.position.is_finite() and huge_b.position.is_finite(), "huge radius keeps positions finite")
	assert_gt(huge_a.position.distance_to(huge_b.position), 20.0, "huge radius actors still separate")
	huge_a.free()
	huge_b.free()

	for i in 9:
		var giant := _crowd_member(Vector2(10 + i, 10), ActorState2D.MOVE_STAY)
		giant.separation_radius = 500.0
		giant.separation_strength = 120.0
	var small_a := _crowd_member(Vector2(800, 10), ActorState2D.MOVE_STAY)
	var small_b := _crowd_member(Vector2(800, 15), ActorState2D.MOVE_STAY)
	small_a.separation_radius = 10.0
	small_b.separation_radius = 10.0
	small_a.separation_strength = 120.0
	small_b.separation_strength = 120.0
	await idle(5)
	assert_almost_eq(small_a.position.x, 800.0, 0.5, "distant packed giants do not blast small neighbors")
	assert_almost_eq(small_b.position.x, 800.0, 0.5, "distant packed giants do not blast small neighbors")
	assert_gt(small_a.position.distance_to(small_b.position), 14.0, "small neighbors still separate from each other")

