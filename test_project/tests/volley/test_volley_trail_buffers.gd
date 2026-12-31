extends BlastTest
## What the trail shards hand to Godot (their MultiMesh buffers) is what the
## volley says its trails are: a trail is in the shard of its frame at its
## transform and tint, every other place is empty. After ticks, and after each
## thing that changes one trail between two ticks.

var v: BulletVolley2D


func _spawn(random_start: bool, ramp: bool) -> void:
	factory.debug_seed_cosmetic_rng(1)
	var layer := H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 3)
	layer.random_start_frame = random_start
	layer.offset = Vector2(-6, 2)
	if ramp:
		layer.spin_degrees_per_sec = 90.0
		layer.fade_in_sec = 1.0
		layer.color_ramp = Gradient.new()
	var d := H.make_volley_data(6, 90.0, 60.0)
	d.effect_layers = [layer]
	v = factory.spawn_volley(d)


func _assert_given(what: String) -> void:
	var bake: Dictionary = v.debug_get_effect_layers_info()["trail_bakes"][0]
	var rides := {}
	for row: Dictionary in bake["live_trails"]:
		rides[row["bullet"]] = row
	var wrong: Array[String] = []
	var draws: Array = bake["shard_draws"]
	for s in draws.size():
		var buffer: PackedFloat32Array = draws[s]["multimesh"].buffer
		if buffer.is_empty() and not draws[s]["visible"]:
			continue # nobody rode it yet
		for i in v.get_amount_bullets():
			var at := i * 12
			var given := Transform2D(Vector2(buffer[at], buffer[at + 4]), Vector2(buffer[at + 1], buffer[at + 5]), Vector2(buffer[at + 3], buffer[at + 7]))
			if not rides.has(i) or int(rides[i]["shard"]) != s:
				if given != Transform2D(Vector2.ZERO, Vector2.ZERO, Vector2.ZERO):
					wrong.append("bullet %d still in shard %d" % [i, s])
				continue
			if given != v.debug_get_trail_transform(0, i):
				wrong.append("bullet %d at %s" % [i, given])
			var tint := Color(buffer[at + 8], buffer[at + 9], buffer[at + 10], buffer[at + 11])
			var wanted: Color = rides[i]["tint"]
			if get_viewport().use_hdr_2d: # instance colors are blended as they are
				wanted = wanted.srgb_to_linear()
			if not tint.is_equal_approx(wanted):
				wrong.append("bullet %d tinted %s" % [i, tint])
	assert_eq(wrong, [] as Array[String], what)


func test_every_change_of_a_trail_reaches_godot(random_start: bool = use_parameters([false, true])) -> void:
	_spawn(random_start, true)
	for tick in 20:
		await physics(1)
		_assert_given("tick %d" % tick)
	v.disable_bullet(1)
	await idle(1)
	_assert_given("a bullet gone")
	v.enable_bullet(1)
	await idle(1)
	_assert_given("a bullet back")
	factory.process_mode = Node.PROCESS_MODE_DISABLED # no tick uploads for it
	v.bullet_set_trail_enabled(0, 2, false)
	await idle(1)
	_assert_given("a trail off")
	v.bullet_set_trail_enabled(0, 2, true)
	await idle(1)
	_assert_given("a trail on")
	factory.process_mode = Node.PROCESS_MODE_INHERIT
	v.rotation = 0.5
	await physics(2)
	_assert_given("a turned volley")


func test_a_teleport_in_a_paused_game_takes_the_trail_along() -> void:
	_spawn(false, false)
	await physics(3)
	factory.process_mode = Node.PROCESS_MODE_DISABLED
	v.teleport_bullet(3, Vector2(500, 400))
	await idle(2)
	_assert_given("teleported")
	assert_almost_eq(v.debug_get_trail_transform(0, 3).origin, Vector2(494, 402), Vector2(0.01, 0.01), "it stands at the new place")


func test_a_pooled_volley_starts_with_empty_white_shards() -> void:
	_spawn(false, true)
	await physics(8)
	var data := H.make_volley_data(6, 90.0, 60.0)
	data.effect_layers = v.effect_layers
	for i in 6:
		v.disable_bullet(i)
	await physics(2)
	assert_eq(factory.debug_get_bullets_pool_amount(), 1, "pooled")
	v = factory.spawn_volley(data)
	await physics(2)
	_assert_given("the second life")


func test_leaving_the_y_sorting_draws_the_trails_of_now() -> void:
	var world := Node2D.new()
	world.y_sort_enabled = true
	add(world)
	_spawn(false, true)
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_bullets = true
	await physics(12)
	factory.process_mode = Node.PROCESS_MODE_DISABLED # no tick uploads for it
	factory.y_sort_bullets = false
	await idle(2)
	_assert_given("drawn by the volley again")
