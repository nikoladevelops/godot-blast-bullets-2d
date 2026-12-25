extends BlastTest
## Pickups without bullets: BulletFactory2D.spawn_pickups drops coins straight
## at the given transforms (a chest, a dead enemy). They are exactly the
## pickups a conversion of bullets with those poses and that velocity gives
## (same seed, same coins); every target kind works; bad input spawns nothing
## with one exact error; an empty list is no error; more than the pattern limit
## makes several volleys; bullets_converted stays silent (nothing was
## converted) while volley_spawned announces each volley; the deferred twin
## is safe inside a sweep and keeps its own copy of the list.

const FN := "BulletFactory2D.spawn_pickups"

var collected: Array = []


func before_each() -> void:
	await super()
	collected.clear()
	factory.pickup_collected.connect(func(target: Variant, _at: Vector2, volley: BulletVolley2D, index: int, value: Variant) -> void:
		collected.append([target, volley, index, value]))


func after_each() -> void:
	# The pattern limit is process-wide: never leak a test's value.
	BulletPatterns2D.set_max_bullets_per_pattern(20000)
	AttachmentHookProbe2D.clear_hook()
	await super()


func _coin(mode := BulletPickupData2D.MOTION_BURST_AND_MAGNET) -> BulletPickupData2D:
	var p := BulletPickupData2D.new()
	p.motion_mode = mode
	p.magnet_delay_sec = 0.1
	p.magnet_acceleration = 3000.0
	p.magnet_max_speed = 1500.0
	p.collect_radius = 20.0
	p.lifetime_sec = 20.0
	p.value = 5
	return p


func _at(points: Array) -> Array[Transform2D]:
	var out: Array[Transform2D] = []
	for p in points:
		out.append(Transform2D(0.0, p))
	return out


## An attachment that calls `act` every time from one of its callbacks
## ("spawn", "enable", "disable"). A script file, never one built here: Godot
## 4.5 to 4.7 abort at exit when such a script still holds a static lambda.
func _acting_scene(callback: String, act: Callable) -> PackedScene:
	AttachmentHookProbe2D.hook = act
	AttachmentHookProbe2D.hook_on = [callback]
	AttachmentHookProbe2D.hook_repeat = true
	var node := AttachmentHookProbe2D.new()
	var scene := PackedScene.new()
	assert_eq(scene.pack(node), OK, "the attachment packs")
	node.free()
	return scene


func _target(pos: Vector2, group := "") -> Node2D:
	var n := Node2D.new()
	n.position = pos
	if group != "":
		n.add_to_group(group)
	add(n)
	return n


func _poses(v: BulletVolley2D) -> Array:
	var out: Array = []
	for i in v.get_amount_bullets():
		out.append([v.get_bullet_transform(i), v.get_bullet_velocity(i)])
	return out


func test_bound_surface() -> void:
	for m in ["spawn_pickups", "spawn_pickups_deferred"]:
		assert_true(factory.has_method(m), "factory has " + m)


func test_they_appear_where_asked_and_are_collected_once_each() -> void:
	var player := _target(Vector2(300, 0))
	watch_signals(factory)
	var out: Array = factory.spawn_pickups(_coin(), _at([Vector2(0, 0), Vector2(40, 10), Vector2(-30, 5)]), player)
	assert_eq(out.size(), 1, "one volley for the call")
	var v: BulletVolley2D = out[0]
	assert_true(v.is_pickup_volley(), "of pickups")
	assert_eq(v.get_active_bullet_indexes(), PackedInt32Array([0, 1, 2]), "all three")
	assert_eq(v.get_bullet_transform(1).origin, Vector2(40, 10), "at the given place")
	await idle(1)
	assert_signal_emit_count(factory, "volley_spawned", 1, "announced like every volley, before its first move")
	for i in 240:
		await idle(1)
		if collected.size() == 3:
			break
	await idle(30)
	assert_eq(collected.size(), 3, "collected once each")
	for row in collected:
		assert_eq([row[0], row[1], row[3]], [player, v, 5], "by the player, with its value")
	assert_signal_emit_count(factory, "bullets_converted", 0, "nothing was converted")


## The oracle: a conversion of bullets with the same poses and velocity.
func test_they_are_the_pickups_a_conversion_gives(mode: int = use_parameters([BulletPickupData2D.MOTION_BURST_AND_MAGNET, BulletPickupData2D.MOTION_KEEP_BULLET_MOTION, BulletPickupData2D.MOTION_CUSTOM])) -> void:
	var coin := _coin(mode)
	coin.scatter_speed_min = 50.0
	coin.scatter_speed_max = 200.0
	coin.scale_multiplier = 1.5
	coin.scale_random_min = 0.8
	coin.scale_random_max = 1.3
	coin.rotation_random_min_degrees = -40.0
	coin.rotation_random_max_degrees = 90.0
	var target := _target(Vector2(900, 200))
	var places := _at([Vector2(0, 0), Vector2(60, 0), Vector2(120, 30)])
	var data := H.make_volley_data(3, 80.0, 60.0)
	data.transforms = places
	data.all_bullet_speed_data = [H.make_speed(80.0, 0.0)] # no top speed, like a pickup nobody shot
	var bullets: BulletVolley2D = factory.spawn_volley(data)
	var velocity := bullets.get_bullet_velocity(0)
	assert_gt(velocity.length(), 70.0, "the bullets fly")
	seed(7)
	var converted: Array = factory.convert_all_bullets_to_pickups(coin, target)
	seed(7)
	var spawned: Array = factory.spawn_pickups(coin, places, target, velocity)
	assert_eq(_poses(spawned[0]), _poses(converted[0]), "the same coins at first")
	await idle(20)
	assert_eq(_poses(spawned[0]), _poses(converted[0]), "and 20 ticks later")


func test_without_a_velocity_they_only_scatter() -> void:
	var still: Array = factory.spawn_pickups(_coin(), _at([Vector2(5, 5)]), Vector2(5000, 0))
	assert_eq(still[0].get_bullet_velocity(0), Vector2.ZERO, "no velocity, no scatter: it lies there")
	var coin := _coin()
	coin.scatter_speed_min = 100.0
	coin.scatter_speed_max = 100.0
	var burst: Array = factory.spawn_pickups(coin, _at([Vector2(5, 5)]), Vector2(5000, 0))
	assert_almost_eq(burst[0].get_bullet_velocity(0).length(), 100.0, 0.01, "the scatter alone")


func test_every_kind_of_target() -> void:
	var near := _target(Vector2(0, 200), "players")
	var far := _target(Vector2(1000, 200), "players")
	for target in [near, Vector2(0, 200), "players", &"players"]:
		collected.clear()
		factory.spawn_pickups(_coin(), _at([Vector2(0, 0), Vector2(1000, 0)] if target is String or target is StringName else [Vector2(0, 0)]), target)
		var want := 2 if target is String or target is StringName else 1
		for i in 240:
			await idle(1)
			if collected.size() >= want:
				break
		assert_eq(collected.size(), want, "%s collects" % [target])
	assert_true(collected.any(func(row: Array) -> bool: return row[0] == far), "each one flies to the nearest member")
	var out: Array = factory.spawn_pickups(_coin(), _at([Vector2(0, 0)]), null)
	assert_eq(out[0].bullet_homing_check_targets_amount(0) + out[0].shared_homing_deque_get_targets_amount() if out[0].has_method("shared_homing_deque_get_targets_amount") else 1, 1, "null is the mouse")


func test_an_empty_list_spawns_nothing_without_an_error() -> void:
	assert_eq(factory.spawn_pickups(_coin(), _at([]), Vector2.ZERO), [], "nothing")
	expect_no_errors("a dead enemy without coins is no mistake")


func test_bad_input_spawns_nothing_with_one_error() -> void:
	var one := _at([Vector2.ZERO])
	var outside := Node2D.new()
	var cases := [
		[[null, one, Vector2.ZERO], FN + ": pickup must be a BulletPickupData2D, nothing spawned."],
		[[_coin(), one, Vector2(NAN, 0)], FN + ": target position must be finite, nothing spawned."],
		[[_coin(), one, 7], FN + ": target must be a Node2D, a Vector2, a group name or null (the mouse), nothing spawned."],
		[[_coin(), one, "nobody"], FN + ": group \"nobody\" has no usable Node2D member, nothing spawned."],
		[[_coin(), one, outside], FN + ": target node is not inside the scene tree, nothing spawned."],
		[[_coin(), one, Vector2.ZERO, Vector2(INF, 0)], FN + ": velocity must be finite, nothing spawned."],
		[[_coin(), _at([Vector2.ZERO, Vector2(NAN, 1)]), Vector2.ZERO], FN + ": transforms[1] cannot be spawned (it must be finite and not flattened to zero size), nothing spawned."],
		[[_coin(), [Transform2D(Vector2.ZERO, Vector2.ZERO, Vector2.ZERO)] as Array[Transform2D], Vector2.ZERO], FN + ": transforms[0] cannot be spawned (it must be finite and not flattened to zero size), nothing spawned."],
	]
	for case in cases:
		assert_eq(factory.callv("spawn_pickups", case[0]), [], "nothing: %s" % case[1])
		expect_error(case[1])
	outside.free()
	assert_eq(factory.get_active_bullet_count(), 0, "not one bullet")


func test_more_than_the_pattern_limit_makes_several_volleys() -> void:
	BulletPatterns2D.set_max_bullets_per_pattern(4)
	var points: Array = []
	for i in 10:
		points.append(Vector2(i * 30.0, 0))
	var out: Array = factory.spawn_pickups(_coin(), _at(points), Vector2(0, 5000))
	assert_eq(out.map(func(v: BulletVolley2D) -> int: return v.get_amount_bullets()), [4, 4, 2], "in chunks")
	assert_eq(out[2].get_bullet_transform(1).origin, Vector2(270, 0), "in order")


func test_a_pickup_is_a_pickup_for_every_later_call() -> void:
	var pickups: Array = factory.spawn_pickups(_coin(), _at([Vector2.ZERO]), Vector2(0, 5000))
	assert_eq(factory.convert_all_bullets_to_pickups(_coin(), Vector2.ZERO), [], "it is never converted again")
	assert_true(pickups[0].is_bullet_status_enabled(0), "and stays")


## Spawning from a handler of the sweep is fine (like spawn_volley); the
## deferred twin queues it and keeps the places it was given.
func test_from_a_handler(deferred: bool = use_parameters([false, true])) -> void:
	var places := _at([Vector2(400, 0), Vector2(430, 0)])
	var data := H.make_volley_data(1, 0.0, 0.1)
	data.is_life_time_over_signal_enabled = true
	var direct: Array = []
	factory.life_time_over.connect(func(_volley: BulletVolley2D, _indexes: Variant) -> void:
		if deferred:
			factory.spawn_pickups_deferred(_coin(), places, Vector2(5000, 0))
		else:
			direct.append_array(factory.spawn_pickups(_coin(), places, Vector2(5000, 0)))
		places.clear())
	factory.spawn_volley(data)
	await idle(20)
	assert_eq(direct.size(), 0 if deferred else 1, "the direct call returns its volley")
	assert_eq(factory.get_active_bullet_count(), 2, "both pickups")
	expect_no_errors()


## While bullets are being taken out the factory is busy: the direct call is
## refused with one exact error and spawns nothing, the deferred one waits.
func test_a_busy_factory_refuses_the_direct_call(deferred: bool = use_parameters([false, true])) -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 0.0, 60.0))
	var got: Array = []
	var scene := _acting_scene("disable", func() -> void:
		if deferred:
			factory.spawn_pickups_deferred(_coin(), _at([Vector2(400, 0)]), Vector2(5000, 0))
		else:
			got.append(factory.spawn_pickups(_coin(), _at([Vector2(400, 0)]), Vector2(5000, 0))))
	v.bullet_set_attachment(0, scene, Vector2.ZERO, true)
	factory.convert_all_bullets_to_pickups(_coin(), Vector2(5000, 0))
	if deferred:
		expect_no_errors()
		await idle(2)
		assert_eq(factory.get_active_bullet_count(), 2, "the converted one and the queued one")
	else:
		expect_error(FN + ": BulletFactory2D is busy (a sweep is running). Spawn after it, e.g. from the next frame (spawn_pickups_deferred queues it), nothing spawned.")
		assert_eq(got, [[]], "refused")
		assert_eq(factory.get_active_bullet_count(), 1, "only the converted one")


func test_the_deferred_twin_checks_when_it_runs() -> void:
	factory.spawn_pickups_deferred(null, _at([Vector2.ZERO]), Vector2.ZERO)
	expect_no_errors("not yet")
	await idle(2)
	expect_error(FN + ": pickup must be a BulletPickupData2D, nothing spawned.")


## The spawns run user code (attachments): one that frees the factory between
## two volleys of a call is survived, and nothing more is spawned into it.
func test_an_attachment_that_frees_the_factory_is_survived() -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(2)
	var spawned: Array = [0]
	var coin := _coin()
	coin.attachment = _acting_scene("spawn", func() -> void:
		spawned[0] += 1
		BulletFactory2D.debug_free_like_release(f))
	BulletPatterns2D.set_max_bullets_per_pattern(1)
	f.spawn_pickups(coin, _at([Vector2.ZERO, Vector2(50, 0), Vector2(100, 0)]), Vector2(0, 5000))
	assert_true(freed_or_going(f), "gone")
	assert_eq(spawned, [1], "after the first volley nothing more was spawned into it")
	await idle(2)
