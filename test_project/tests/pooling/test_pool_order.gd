extends BlastTest
## Volleys and lasers act in the order they were FIRED, whichever node the
## pool handed out for them. Otherwise the same level plays differently on a
## warm pool: another bullet gets the last free slot of a formation or is the
## last one a zone has room for, and handlers hear of them in another order.
##
## Every test runs on a pool that hands its nodes out the other way around
## than they were made. Shot k is one resting bullet at x = k (meta "shot").

const SHOTS := 4


func before_each() -> void:
	await super()
	for v in _fire(SHOTS + 2):
		v.clear_all_bullets()
	assert_eq(factory.debug_get_bullets_pool_amount(), SHOTS + 2, "all of them wait in the pool")
	factory.debug_reset_pool_stats()


func _data(k: int, lifetime := 30.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(1, 0.0, lifetime)
	d.transforms = [Transform2D(0.0, Vector2(k, 0))]
	d.is_life_time_over_signal_enabled = true
	return d


func _fire(shots: int, lifetime := 30.0) -> Array:
	var out: Array = []
	for k in shots:
		var v: BulletVolley2D = factory.spawn_volley(_data(k, lifetime))
		v.set_meta("shot", k)
		out.append(v)
	return out


func _names(shots: Array) -> Array:
	return shots.map(func(s): return s.get_meta("shot"))


func test_every_listing_names_the_first_fired_first() -> void:
	var shots := _fire(SHOTS + 1)
	assert_eq(int(factory.debug_get_pool_hit_stats()["hits"]), SHOTS + 1, "from the pool")
	shots[1].disable_bullet(0) # who follows a gap never jumps the queue
	shots[3].set_is_auto_pooling_enabled(false)
	shots[3].disable_bullet(0) # parked: still in its life, at its place
	assert_eq(_names(factory.get_active_volleys()), [0, 2, 4], "get_active_volleys")
	assert_eq(_names(factory.get_active_volleys(true)), [0, 2, 3, 4], "with the parked ones")
	assert_eq(_names(factory.get_volleys_owned_by(null, true)), [0, 2, 3, 4], "get_volleys_owned_by")
	shots[3].enable_bullet(0)
	var want := [0, 2, 3, 4]
	assert_eq(_names(Array(factory.debug_get_live_volley_ids(0)).map(func(id): return instance_from_id(id))), want, "live ids")
	assert_eq(_names(factory.get_bullets_in_circle(Vector2.ZERO, 10.0).map(func(e): return e["volley"])), want, "get_bullets_in_circle")
	assert_eq(_names(factory.get_bullets_in_rect(Rect2(-5, -5, 20, 10)).map(func(e): return e["volley"])), want, "get_bullets_in_rect")
	assert_eq(Array(factory.get_bullet_positions_in_circle(Vector2.ZERO, 10.0)), want.map(func(k): return Vector2(k, 0)), "get_bullet_positions_in_circle")
	assert_eq(factory.get_nearest_bullet(Vector2(2.5, 0), 10.0)["volley"].get_meta("shot"), 2, "of two equally near ones the first fired")


func test_handlers_hear_of_the_first_fired_first() -> void:
	var heard: Array = []
	var timers: Array = []
	factory.life_time_over.connect(func(v, _bullets) -> void: heard.append(v.get_meta("shot")))
	var shots := _fire(SHOTS + 2, 0.05)
	for v in shots:
		v.attach_time_based_function(0.02, func() -> void: timers.append(v.get_meta("shot")))
	shots[1].clear_all_bullets()
	step_factory(5)
	assert_eq(timers, [0, 2, 3, 4, 5], "timers")
	assert_eq(heard, [0, 2, 3, 4, 5], "life_time_over")


func test_clears_go_through_the_first_fired_first() -> void:
	var cleared: Array = []
	factory.bullets_cleared.connect(func(positions, _volley, _bullets) -> void: cleared.append(int(positions[0].x)))
	_fire(SHOTS)
	factory.clear_bullets_in_circle(Vector2.ZERO, 10.0)
	assert_eq(cleared, [0, 1, 2, 3], "clear_bullets_in_circle")
	cleared.clear()
	for v in _fire(SHOTS): # and around again
		v.clear_all_bullets()
	cleared.clear()
	_fire(SHOTS)
	factory.clear_active_bullets()
	assert_eq(cleared, [0, 1, 2, 3], "clear_active_bullets")


func test_a_zone_with_little_room_takes_the_first_fired() -> void:
	var cleared: Array = []
	factory.bullets_cleared.connect(func(positions, _volley, _bullets) -> void: cleared.append(int(positions[0].x)))
	_fire(SHOTS)
	var zone := BulletZone2D.new()
	zone.shape = BulletZone2D.SHAPE_CIRCLE
	zone.radius = 30.0
	zone.response = BulletZone2D.RESPONSE_CLEAR
	zone.capacity = 2
	add(zone)
	step_factory(2)
	assert_eq(cleared, [0, 1], "it had room for two")


func test_a_formation_with_little_room_seats_the_first_fired() -> void:
	var shots := _fire(SHOTS)
	var formation := BulletFormation2D.new()
	formation.slot_count = SHOTS
	add(formation)
	for v in shots:
		formation.join(v)
	step_factory(1)
	assert_eq(shots.map(func(v): return v.bullet_get_formation_slot(0)), [0, 1, 2, 3], "a slot each")
	shots[1].disable_bullet(0)
	formation.slot_count = 2 # two lose their slot, and one is free
	step_factory(1)
	assert_eq([shots[2].bullet_get_formation_slot(0), shots[3].bullet_get_formation_slot(0)], [1, -1], "the last one flies on")


func test_pickups_are_made_of_the_first_fired_first() -> void:
	var made: Array = []
	factory.bullets_converted.connect(func(_count, volleys) -> void:
		for v in volleys:
			for i in v.get_amount_bullets():
				made.append(int(v.get_bullet_transform(i).origin.x)))
	_fire(SHOTS)
	var pickup := BulletPickupData2D.new()
	pickup.scatter_speed_min = 0.0
	pickup.scatter_speed_max = 0.0
	factory.convert_all_bullets_to_pickups(pickup, add(Node2D.new()))
	assert_eq(made, [0, 1, 2, 3], "in the order they were fired")


func test_lasers_act_in_the_order_of_their_shots() -> void:
	var d := H.make_laser(0.0, 0.0, 0.05, 0.0, 100.0)
	var fire := func() -> Array:
		var out: Array = []
		for k in SHOTS:
			var poses: Array[Transform2D] = [Transform2D(0.0, Vector2(k, 0))]
			var l: LaserVolley2D = factory.spawn_laser(d, poses)
			l.set_meta("shot", k)
			out.append(l)
		return out
	fire.call()
	step_factory(10)
	assert_eq(factory.debug_get_laser_pool_amount(), SHOTS, "all of them wait in the pool")
	var finished: Array = []
	factory.laser_finished.connect(func(l) -> void: finished.append(l.get_meta("shot")))
	fire.call()
	var want := [0, 1, 2, 3]
	assert_eq(_names(factory.get_active_lasers()), want, "get_active_lasers")
	assert_eq(_names(factory.get_lasers_owned_by(null)), want, "get_lasers_owned_by")
	step_factory(10)
	assert_eq(finished, want, "laser_finished")
	var shots: Array = fire.call()
	var zone := BulletZone2D.new()
	zone.shape = BulletZone2D.SHAPE_CIRCLE
	zone.radius = 30.0
	zone.response = BulletZone2D.RESPONSE_CLEAR
	zone.ends_lasers = true
	zone.capacity = 2
	add(zone)
	step_factory(1)
	assert_eq(shots.map(func(l): return l.is_hitting()), [false, false, true, true], "a zone with room for two")


## A shot fired from inside another one (an attachment that shoots as it comes
## in) is the younger of the two: with a new node, which the factory takes in
## only once it stands, as with one of the pool.
func test_a_shot_fired_inside_another_one_comes_after_it() -> void:
	var gun := AttachmentHookProbe2D.new()
	var scene := PackedScene.new()
	assert_eq(scene.pack(gun), OK, "the gun packs")
	gun.free()
	var outer := _data(0)
	outer.shared_bullet_attachment = scene
	AttachmentHookProbe2D.hook_on = ["spawn", "enable"]
	for pool in ["new", "warm"]:
		if pool == "new":
			factory.free_bullets_pool(null)
		AttachmentHookProbe2D.hook = func() -> void: factory.spawn_volley(_data(1))
		factory.spawn_volley(outer)
		var shots := factory.get_active_volleys()
		assert_eq(shots.map(func(v): return int(v.get_bullet_transform(0).origin.x)), [0, 1], pool)
		factory.clear_active_bullets()
	AttachmentHookProbe2D.clear_hook()


## A handler that clears the lasers while one of the pool comes in finds that
## one too; what it fires itself is the younger laser.
func test_a_laser_is_among_the_living_as_soon_as_it_appears() -> void:
	var d := H.make_laser(0.0, 0.0, 5.0, 0.0, 100.0)
	var poses: Array[Transform2D] = [Transform2D()]
	var laser: LaserVolley2D = factory.spawn_laser(d, poses)
	factory.clear_active_lasers()
	step_factory(2)
	assert_eq(factory.debug_get_laser_pool_amount(), 1, "it waits in the pool")
	var other: Array = []
	laser.visibility_changed.connect(func() -> void:
		if laser.visible and other.is_empty():
			factory.clear_active_lasers()
			other.append(factory.spawn_laser(d, poses))
			assert_eq(factory.get_active_lasers(), [laser, other[0]], "the one that came in first"))
	assert_eq(factory.spawn_laser(d, poses), laser, "from the pool")
	assert_eq(other.size(), 1, "the handler ran")
	step_factory(2)
	assert_eq(factory.get_active_lasers(), other, "cleared; the other one flies on")
