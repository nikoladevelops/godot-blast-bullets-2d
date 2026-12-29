extends BlastTest
## What a look leaves behind stays where the bullet left it: tails, smoke and
## sparks lie on the way it really flew (LookPaths2D), however it turned since.
## `debug_get_look_path_place` answers like the shader; the picture itself is
## checked in a window by tools/showcase/trail_pixels.gd.

const DT := 1.0 / 60.0


func _smoke(life := 0.8) -> BulletLook2D:
	var puffs := LookParticles2D.new()
	puffs.life_sec = life
	var look := BulletLook2D.new()
	look.layers = [puffs]
	return look


func _data(look: BulletLook2D, n := 1, speed := 300.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, speed, 30.0)
	d.texture_size = Vector2(16, 16)
	d.look = look
	return d


func _paths() -> int:
	return factory.debug_get_look_stats()["paths"]


## Flies `v` for `ticks` and compares what the shader would read with where
## bullet `i` was: px it is off at worst, over everything still in the air.
func _worst_miss(v: BulletVolley2D, i: int, ticks: int, window: float, each_tick := Callable(), own_time := 1.0) -> float:
	var way: Array[Vector2] = [v.get_bullet_transform(i).origin]
	var worst := 0.0
	for tick in ticks:
		if each_tick.is_valid():
			each_tick.call(tick)
		step_factory(1)
		way.append(v.get_bullet_transform(i).origin)
		for ago in mini(int(window / DT), way.size() - 1):
			var read := v.debug_get_look_path_place(i, ago * DT * own_time)
			worst = maxf(worst, read.distance_to(way[way.size() - 1 - ago]))
	return worst


func test_smoke_stays_on_the_way_a_homing_bullet_flew() -> void:
	var d := _data(_smoke())
	d.homing_smoothing = 6.0
	d.homing_take_control_of_texture_rotation = true
	var v := factory.spawn_volley(d)
	var target: Node2D = add(Node2D.new())
	target.position = Vector2(100, -300)
	v.bullet_homing_push_back_node2d_target(0, target)
	var miss := _worst_miss(v, 0, 150, 0.8, func(tick: int) -> void:
		if tick % 30 == 29:
			target.position = Vector2(400, 0).rotated(tick * 1.7))
	assert_lt(miss, 1.0, "px beside the way it flew")


func test_every_way_to_turn_is_remembered(kind: String = use_parameters(["circle", "weave", "bounce", "slow", "fast"])) -> void:
	var d := _data(_smoke(), 1, 900.0 if kind == "fast" else 300.0)
	if kind == "circle":
		d.all_bullet_rotation_data = [H.make_rotation(5.0)]
		d.adjust_direction_based_on_rotation = true
	elif kind == "weave":
		var weave := BulletWobbleData2D.new()
		weave.enabled = true
		weave.amplitude = 40.0
		d.shared_bullet_wobble_data = weave
	var v := factory.spawn_volley(d)
	if kind == "slow":
		v.time_scale = 0.25
	var loose := 1.0
	if kind == "bounce":
		loose = 4.0 # a corner is rounded off by a part of the way between two places
	var turn := func(tick: int) -> void:
		if kind in ["bounce", "fast"] and tick % 23 == 22:
			v.set_bullet_direction(0, Vector2.from_angle(tick * 2.3))
	if kind == "fast":
		loose = 12.0 # the places are 32 px apart
	assert_lt(_worst_miss(v, 0, 120, 0.8, turn, v.time_scale), loose, "px beside the way it flew")


## The shader's clock starts over every 32 seconds, the way does not.
func test_the_way_survives_the_clock() -> void:
	var d := _data(_smoke())
	d.max_life_time = 100.0
	d.all_bullet_rotation_data = [H.make_rotation(3.0)]
	d.adjust_direction_based_on_rotation = true
	var v := factory.spawn_volley(d)
	step_factory(60 * 31)
	assert_lt(_worst_miss(v, 0, 180, 0.8), 1.0, "px beside the way it flew, over the turn of the clock")
	assert_true(v.debug_get_bullet_look_info(0)["is_old"], "the clock did start over")


func test_a_teleport_leaves_the_smoke_where_it_was() -> void:
	var v := factory.spawn_volley(_data(_smoke()))
	step_factory(40)
	var before := v.debug_get_look_path_place(0, 0.3)
	v.teleport_bullet(0, Vector2(900, 700))
	assert_eq(v.debug_get_look_path_place(0, 0.0), Vector2(900, 700), "the bullet is there")
	assert_almost_eq(v.debug_get_look_path_place(0, 0.3), before, Vector2(0.5, 0.5), "its smoke is not")
	step_factory(12)
	assert_almost_eq(v.debug_get_look_path_place(0, 0.5), before, Vector2(0.5, 0.5), "nor later")
	for ago in 30: # nothing lies on a line between the two places
		var place := v.debug_get_look_path_place(0, ago * DT)
		assert_true(place.distance_to(before) < 200.0 or place.distance_to(Vector2(900, 700)) < 100.0, "%s, %d ticks ago" % [place, ago])


## The books: one path per bullet of a look that leaves something behind.
func test_paths_are_given_back() -> void:
	var look := _smoke()
	look.afterglow = true
	var v := factory.spawn_volley(_data(look, 30))
	assert_eq(_paths(), 30, "one each")
	step_factory(5)
	for i in 10:
		v.disable_bullet(i)
	assert_eq(_paths(), 30, "ten went over to what is still in the air")
	step_factory(120)
	assert_eq(_paths(), 20, "and came back with the last puff")
	v.enable_bullet(3)
	assert_eq(_paths(), 21, "a woken one has a new one")
	v.set_look(null)
	assert_eq(_paths(), 0, "undressed")
	v.set_look(look)
	assert_eq(_paths(), 21, "dressed again, only those that fly")
	look.afterglow = false
	step_factory(1) # edits are heard by the next sweep
	factory.clear_active_bullets()
	step_factory(2)
	assert_eq(_paths(), 0, "all gone")
	for round_ in 20:
		factory.spawn_volley(_data(look, 40))
		step_factory(3)
		factory.clear_active_bullets()
	assert_eq(_paths(), 0, "every shot, every time")
	assert_true(factory.debug_assert_no_dangling().get("ok"), "books")


## Nothing is noted for a look that leaves nothing behind.
func test_a_look_without_a_wake_has_no_paths() -> void:
	var look := BulletLook2D.new()
	look.layers = [LookBody2D.new(), LookSatellites2D.new()]
	factory.spawn_volley(_data(look, 10))
	var sparks := LookParticles2D.new()
	sparks.follow = 1.0
	var riding := BulletLook2D.new()
	riding.layers = [sparks]
	factory.spawn_volley(_data(riding, 10))
	step_factory(3)
	assert_eq(_paths(), 0, "bodies, moons and sparks that fly along")


## Edited in flight, smoke that lasts longer needs other notes: they begin anew.
func test_live_edits_keep_the_books() -> void:
	var look := _smoke(0.5)
	look.afterglow = true
	var v := factory.spawn_volley(_data(look, 12))
	step_factory(20)
	for i in 4:
		v.disable_bullet(i)
	(look.layers[0] as LookParticles2D).life_sec = 3.0
	step_factory(2)
	assert_eq(_paths(), 8, "those in flight")
	assert_lt(_worst_miss(v, 7, 60, 0.9), 1.0, "and they are right again")
	(look.layers[0] as LookParticles2D).follow = 1.0
	step_factory(2)
	assert_eq(_paths(), 0, "nothing left to note")
	factory.clear_active_bullets()
	step_factory(2)
	assert_true(factory.debug_assert_no_dangling().get("ok"), "books")


## Between an edit that voids the notes and the next tick a bullet may jump, wake
## or go, and the look may change: nobody may keep, or give back, an old note.
func test_an_edit_and_whatever_comes_right_after_it(act: String = use_parameters(["wake", "jump", "leave", "undress", "other look", "turn", "draw"])) -> void:
	var look := _smoke(0.5)
	look.afterglow = true
	var other := _smoke(0.7)
	other.afterglow = true
	factory.spawn_volley(_data(other, 3))
	var data := _data(look, 12)
	var v := factory.spawn_volley(data)
	v.is_auto_pooling_enabled = false
	step_factory(10)
	v.disable_bullet(11)
	for life in [2.0, 1.0]:
		(look.layers[0] as LookParticles2D).life_sec = life
		look.layers = look.layers
		factory.spawn_volley(data) # hears the edit: the notes begin anew under the bullets in flight
		match act:
			"wake":
				v.enable_bullet(11)
			"jump":
				v.teleport_bullet(3, Vector2(500, 500))
			"leave":
				v.disable_bullet(4)
			"undress":
				v.set_look(null)
			"other look":
				v.set_look(other)
			"turn":
				v.bullet_turn(2, 1.0)
			"draw":
				v.set_bullet_scale(2, Vector2(2, 2))
		assert_eq(factory.debug_assert_no_dangling().get("error"), "", "%s: right after it" % act)
		step_factory(5)
		assert_eq(factory.debug_assert_no_dangling().get("error"), "", "%s: books" % act)
	factory.clear_active_bullets()
	step_factory(200)
	assert_eq(_paths(), 0, "every note is given back")


## More bullets than one picture of the notes holds: it grows, nobody loses a
## way.
func test_the_notes_grow_with_the_crowd() -> void:
	var look := _smoke()
	var first := factory.spawn_volley(_data(look, 5))
	step_factory(20)
	var before := first.debug_get_look_path_place(2, 0.2)
	for i in 6:
		factory.spawn_volley(_data(look, 300))
	assert_eq(_paths(), 1805, "all of them")
	assert_almost_eq(first.debug_get_look_path_place(2, 0.2), before, Vector2(0.01, 0.01), "the first ones kept theirs")
