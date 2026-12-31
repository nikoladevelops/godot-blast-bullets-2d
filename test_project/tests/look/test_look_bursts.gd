extends BlastTest
## Bursts (LookBurst2D): thrown once per event, at the bullet, along its
## flight, with their sound; by hand with play_burst; what they and a gone
## bullet's afterglow leave in the air ages on the bullets' clock and goes.


func _shards(count := 5) -> LookParticles2D:
	var p := LookParticles2D.new()
	p.count = count
	p.life_sec = 0.5
	return p


func _burst(triggers := 0) -> LookBurst2D:
	var b := LookBurst2D.new()
	b.triggers = triggers
	b.layers = [_shards()]
	return b


func _look(bursts: Array) -> BulletLook2D:
	var look := BulletLook2D.new()
	look.layers = [LookBody2D.new()]
	look.bursts = bursts
	return look


func _data(look: BulletLook2D, n := 1, speed := 300.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, speed, 30.0)
	d.look = look
	d.monitorable = true # static walls report to no other area
	return d


func _ghosts() -> int:
	return factory.debug_get_look_stats().get("ghosts", 0)


## The first thing in the air, as the shader reads it.
func _first_ghost() -> Dictionary:
	var row: Dictionary = factory.debug_get_look_stats()["drawn"][0]
	var buf: PackedFloat32Array = (row["multimesh"] as MultiMesh).buffer
	return {"x": Vector2(buf[0], buf[4]), "y": Vector2(buf[1], buf[5]), "origin": Vector2(buf[3], buf[7]), "birth": buf[2], "color": Color(buf[8], buf[9], buf[10], buf[11]), "wake": Vector2(buf[12], buf[13])}


func _bit(trigger: int) -> int:
	return 1 << trigger


func _happen(trigger: int, look: BulletLook2D) -> void:
	var d := _data(look)
	match trigger:
		EffectLayerData2D.EFFECT_ON_SPAWN:
			factory.spawn_volley(d)
		EffectLayerData2D.EFFECT_ON_HIT, EffectLayerData2D.EFFECT_ON_DESTROY, EffectLayerData2D.EFFECT_ON_ANY_HIT:
			d.bullet_max_collision_count = 2 if trigger == EffectLayerData2D.EFFECT_ON_HIT else 1
			make_wall(Vector2(60, 0), Vector2(20, 400), 8)
			handle_events(factory)
			factory.spawn_volley(d)
			await physics(20)
		EffectLayerData2D.EFFECT_ON_BOUNCE:
			make_wall(Vector2(60, 0), Vector2(20, 400), 8)
			d.bounce_mask = 8
			d.bounce_max_count = 1
			handle_events(factory)
			factory.spawn_volley(d)
			await physics(20)
		EffectLayerData2D.EFFECT_ON_LIFETIME_OVER:
			d.max_life_time = 0.05
			factory.spawn_volley(d)
			step_factory(5)
		EffectLayerData2D.EFFECT_ON_CLEAR:
			factory.spawn_volley(d).clear_all_bullets()
		EffectLayerData2D.EFFECT_ON_DESPAWN:
			factory.despawn_bounds_enabled = true
			factory.despawn_bounds_rect = Rect2(-50, -50, 100, 100)
			factory.spawn_volley(d)
			step_factory(20)
		EffectLayerData2D.EFFECT_ON_SPLIT:
			var split := BulletSplitData2D.new()
			var stage := BulletSplitStage2D.new()
			stage.child_data = H.make_volley_data(1) # without a look of its own
			split.stages = [stage]
			var v := factory.spawn_volley(d)
			v.split_set_data(split, d)
			v.split_bullet(0)
	await idle(1)


func test_each_event_throws_its_burst_once(trigger: int = use_parameters([1, 2, 3, 4, 5, 6, 7, 8, 9])) -> void:
	var others := 0x3FE & ~_bit(trigger)
	if trigger in [EffectLayerData2D.EFFECT_ON_HIT, EffectLayerData2D.EFFECT_ON_DESTROY]:
		others &= ~_bit(EffectLayerData2D.EFFECT_ON_ANY_HIT)
	var look := _look([_burst(_bit(trigger))])
	look.afterglow = false
	await _happen(trigger, look)
	assert_eq(_ghosts(), 1, "thrown exactly once")
	assert_true(others != 0, "sanity")
	step_factory(60)
	assert_eq(_ghosts(), 0, "and over after its half second")
	expect_no_errors()


func test_a_burst_flies_the_way_the_bullet_flew() -> void:
	var burst := _burst(_bit(EffectLayerData2D.EFFECT_ON_CLEAR))
	burst.scale = 2.0
	var look := _look([burst])
	look.afterglow = false
	var d := _data(look)
	d.transforms = [Transform2D(PI / 2, Vector2(40, 30))]
	d.texture_size = Vector2(30, 10)
	d.self_modulate = Color(0.5, 1.0, 1.0)
	var v := factory.spawn_volley(d)
	v.clear_all_bullets()
	step_factory(1)
	var ghost := _first_ghost()
	assert_almost_eq(ghost.origin, Vector2(40, 30), Vector2(0.01, 0.01), "where it ended")
	assert_almost_eq(ghost.x, Vector2(0, 60), Vector2(0.01, 0.01), "along its flight, twice its length")
	assert_almost_eq(ghost.y, Vector2(-20, 0), Vector2(0.01, 0.01), "and width")
	assert_almost_eq(ghost.wake, Vector2(0, 300), Vector2(0.1, 0.1), "with its speed")
	assert_eq(ghost.color, Color(0.5, 1.0, 1.0).srgb_to_linear(), "in its tint")
	burst.direction = LookBurst2D.DIRECTION_BACK
	step_factory(60)
	factory.spawn_volley(d).clear_all_bullets()
	step_factory(1)
	assert_almost_eq(_first_ghost().x, Vector2(0, -60), Vector2(0.01, 0.01), "or back")


## The square of an absurd speed is no float any more, and what the shader is told
## ends at 60000 px/s: neither may turn what it throws.
func test_a_burst_of_an_absurdly_fast_bullet_still_flies_its_way() -> void:
	var way := Vector2(3, 4) / 5.0
	for speed: float in [2e5, 1e25, 1e37]:
		factory.reset()
		var d := _data(_look([_burst(_bit(EffectLayerData2D.EFFECT_ON_SPAWN))]), 1, speed)
		d.all_bullet_speed_data[0].max_speed = 0.0 # no limit
		d.transforms = [Transform2D(way.angle(), Vector2.ZERO)]
		factory.spawn_volley(d)
		step_factory(1)
		var ghost := _first_ghost()
		assert_almost_eq((ghost.wake as Vector2) / 60000.0, way, Vector2(0.002, 0.002), "%s px/s: its flight" % speed)
		assert_almost_eq((ghost.x as Vector2).normalized(), way, Vector2(0.002, 0.002), "%s px/s: its axis" % speed)
	factory.reset()
	assert_true(factory.play_burst(_burst(), Vector2.ZERO, 0.0, Vector2(32, 32), way * 1e30), "by hand")
	step_factory(1)
	assert_almost_eq((_first_ghost().wake as Vector2) / 60000.0, way, Vector2(0.002, 0.002), "by hand: its flight")


func test_bursts_on_the_way() -> void:
	var burst := _burst()
	burst.every_sec = 0.1
	var look := _look([burst])
	look.afterglow = false
	factory.spawn_volley(_data(look, 4))
	watch_signals(factory)
	var thrown := 0
	var before := 0
	for i in 120: # two seconds; each burst lives for half a second
		step_factory(1)
		var now := _ghosts()
		thrown += maxi(now - before, 0)
		before = now
	assert_gt(_ghosts(), 4 * 4 - 1, "a trail of them is always in the air")
	burst.every_sec = 0.0
	step_factory(60)
	assert_eq(_ghosts(), 0, "switched off in flight")


func test_the_dice_of_a_burst() -> void:
	var burst := _burst(_bit(EffectLayerData2D.EFFECT_ON_SPAWN))
	burst.chance = 0.0
	var look := _look([burst])
	factory.spawn_volley(_data(look, 50))
	assert_eq(_ghosts(), 0, "never")
	burst.chance = 0.5
	factory.debug_seed_cosmetic_rng(7)
	factory.spawn_volley(_data(look, 400))
	assert_between(_ghosts(), 140, 260, "half of them")


func test_a_burst_brings_its_sound() -> void:
	make_listener(Vector2.ZERO)
	var burst := _burst(_bit(EffectLayerData2D.EFFECT_ON_CLEAR))
	burst.sound = H.make_sound(BulletSoundData2D.SOUND_ON_CLEAR)
	factory.debug_set_sound_offer_log_enabled(true)
	factory.spawn_volley(_data(_look([burst]), 2)).clear_all_bullets()
	assert_eq(factory.debug_get_sound_offer_log().size(), 2, "one offer per burst")
	burst.sound.enabled = false
	factory.spawn_volley(_data(_look([burst]), 2)).clear_all_bullets()
	assert_eq(factory.debug_get_sound_offer_log().size(), 2, "a sound switched off is silent")


func test_what_a_bullet_left_in_the_air_outlives_it() -> void:
	var look := _look([])
	look.layers = [LookBody2D.new(), _shards()]
	var v := factory.spawn_volley(_data(look, 3))
	step_factory(10)
	v.clear_bullet(0)
	step_factory(1)
	assert_eq(_ghosts(), 1, "its particles")
	v.clear_all_bullets()
	assert_eq(_ghosts(), 3, "everybody's")
	step_factory(60)
	assert_eq(_ghosts(), 0, "for as long as they live")
	look.afterglow = false
	factory.spawn_volley(_data(look, 3)).clear_all_bullets()
	assert_eq(_ghosts(), 0, "switched off")
	look.afterglow = true
	look.layers = [LookBody2D.new()]
	factory.spawn_volley(_data(look, 3)).clear_all_bullets()
	assert_eq(_ghosts(), 0, "a body alone leaves nothing")


func test_a_frozen_world_freezes_what_is_in_the_air() -> void:
	factory.play_burst(_burst(), Vector2(5, 5))
	step_factory(5)
	factory.time_scale = 0.0
	step_factory(600)
	assert_eq(_ghosts(), 1, "held")
	factory.time_scale = 1.0
	step_factory(40)
	assert_eq(_ghosts(), 0, "and over in time")


func test_bursts_by_hand() -> void:
	var bursts: Array = []
	for i in 12: # each new one once moved the list under the pointer to it
		bursts.append(_burst())
		assert_true(factory.play_burst(bursts[i], Vector2(i, 2)), "thrown")
	assert_true(factory.play_burst(LookBurst2D.new(), Vector2.ZERO), "an empty one is no crash")
	step_factory(1)
	assert_eq(_ghosts(), 12, "twelve kinds in the air")
	assert_true(factory.play_burst(bursts[0], Vector2(70, 80), PI / 2, Vector2(20, 10), Vector2(9, 0), Color.RED), "all of it")
	bursts[1].chance = 0.0
	assert_false(factory.play_burst(bursts[1], Vector2.ZERO), "the dice said no")
	expect_no_errors()
	for bad in [[null, Vector2.ZERO], [bursts[0], Vector2(NAN, 0)], [bursts[0], Vector2.ZERO, INF], [bursts[0], Vector2.ZERO, 0.0, Vector2(0, 5)], [bursts[0], Vector2.ZERO, 0.0, Vector2(5, 5), Vector2(0, NAN)], [bursts[0], Vector2.ZERO, 0.0, Vector2(5, 5), Vector2.ZERO, Color(NAN, 0, 0)], [bursts[0], Vector2.ZERO, 0.0, Vector2(5, 5), Vector2.ZERO, Color.WHITE, 9999]]:
		assert_false(factory.callv("play_burst", bad), "refused: %s" % [bad])
	expect_error_sequence([
		"BulletFactory2D.play_burst: burst is null, nothing plays.",
		"BulletFactory2D.play_burst: position, rotation, velocity and color must be finite, nothing plays.",
		"BulletFactory2D.play_burst: position, rotation, velocity and color must be finite, nothing plays.",
		"BulletFactory2D.play_burst: size must be finite and > 0, nothing plays.",
		"BulletFactory2D.play_burst: position, rotation, velocity and color must be finite, nothing plays.",
		"BulletFactory2D.play_burst: position, rotation, velocity and color must be finite, nothing plays.",
		"BulletFactory2D.play_burst: z_index must be between -4096 and 4096, nothing plays.",
	])


func test_a_thousand_bursts_share_few_draw_calls() -> void:
	var burst := _burst()
	for i in 1000:
		factory.play_burst(burst, Vector2(i, 0))
	step_factory(1)
	assert_eq(_ghosts(), 1000, "all of them")
	assert_lt(factory.debug_get_look_stats()["ghost_blocks"], 8, "in a few blocks")
	step_factory(60)
	for i in 1000:
		factory.play_burst(burst, Vector2(i, 0))
	step_factory(1)
	assert_eq(_ghosts(), 1000, "again")
	assert_lt(factory.debug_get_look_stats()["ghost_blocks"], 8, "in the same blocks")


func test_a_freed_effects_container_comes_back_with_the_next_look() -> void:
	factory.play_burst(_burst(), Vector2.ZERO)
	step_factory(1)
	for child in factory.get_children():
		child.free()
	factory.play_burst(_burst(), Vector2.ZERO)
	step_factory(2)
	assert_eq(_ghosts(), 2, "what was in the air ages on unseen, the new one is drawn in a new container")
	step_factory(60)
	assert_eq(_ghosts(), 0, "over")
	var look := _look([_burst(_bit(EffectLayerData2D.EFFECT_ON_CLEAR))])
	factory.spawn_volley(_data(look)).clear_all_bullets()
	step_factory(1)
	assert_eq(_ghosts(), 1, "and back")
	expect_no_errors()


func test_the_clock_of_a_long_session_starts_over_without_a_jump() -> void:
	step_factory(1)
	factory.play_burst(_burst(), Vector2.ZERO) # the clock starts with the first look
	for i in 8200:
		factory.debug_advance_time(0.5)
	factory.play_burst(_burst(), Vector2.ZERO)
	step_factory(20)
	assert_eq(_ghosts(), 1, "still in the air")
	assert_lt(factory.debug_get_look_stats()["now_sec"], 4097.0, "on a clock a float can hold")
	step_factory(20)
	assert_eq(_ghosts(), 0, "and over in time")


func test_timed_bursts_keep_their_interval_across_shader_clock_wraps(period: int = use_parameters([1, 35])) -> void:
	# One second per tick. The half-second bursts never overlap, so we can
	# count every throw without assuming when the random first one falls.
	factory.time_scale = 60.0
	factory.debug_seed_cosmetic_rng(7)
	var burst := _burst()
	burst.every_sec = period
	var look := _look([burst])
	look.afterglow = false
	var data := _data(look, 1, 0.0)
	data.max_life_time = 110.0
	factory.spawn_volley(data)
	var thrown := 0
	for i in 105: # three turns of the 32-second clock, three full 35-second periods
		await idle(1)
		if _ghosts() > 0: # a live block also holds earlier throws
			thrown += 1
	assert_eq(thrown, 105 / period, "one burst per interval, including across 32 seconds")
