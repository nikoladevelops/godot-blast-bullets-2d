extends BlastTest
## BulletSpawner2D.modifiers (BulletModifiers2D): upgrades worked into every
## shot. Contracts: each one changes exactly its part of the shot, several
## stack (scales multiply, extras add), nothing the user owns is written
## (spawner knobs, spawn data, its shape and speed), a removed modifier gives
## the plain gun back, bullets in flight keep what they were fired with, the
## preview draws the modified pattern, and split children inherit the rest.

const WALLS := 16
const EPS := 0.01


func _mod(values: Dictionary) -> BulletModifiers2D:
	var m := BulletModifiers2D.new()
	for key: String in values:
		assert_true(key in m, key)
		m.set(key, values[key])
	return m


func _gun(n := 4, source: int = BulletSpawner2D.PATTERN_FROM_HELPER_RING, speed := 100.0) -> BulletSpawner2D:
	return make_spawner(H.make_volley_data(n, speed, 2.0), source, n)


func _shot(sp: BulletSpawner2D) -> BulletVolley2D:
	var fired: Array = []
	var remember := func(v: BulletVolley2D, _n: int) -> void: fired.append(v)
	sp.volley_fired.connect(remember)
	assert_true(sp.shoot_once(), "fires")
	sp.volley_fired.disconnect(remember)
	return fired.back()


## The angles between neighbors, in degrees.
func _angles(v: BulletVolley2D) -> Array:
	var out: Array = []
	for i in range(1, v.get_amount_bullets()):
		out.append(snappedf(rad_to_deg(v.get_bullet_transform(i - 1).get_rotation()), 0.01) - snappedf(rad_to_deg(v.get_bullet_transform(i).get_rotation()), 0.01))
	return out.map(func(a: float) -> float: return snappedf(absf(a), 0.01))


## Everything of the user's that a shot could have written.
func _user_state(sp: BulletSpawner2D) -> Array:
	var d := sp.spawn_data
	return [sp.helper_bullets_amount, sp.helper_fan_spread, sp.helper_aimed_spread, sp.shoot_interval_sec, d.max_life_time, d.all_bullet_life_times, d.bullet_max_collision_count, d.bounce_mask, d.bounce_max_count, d.collision_mask, d.shared_bullets_custom_data, d.texture_size, d.all_bullet_speed_data[0].speed]


func test_defaults_change_nothing() -> void:
	var sp := _gun()
	var plain := _shot(sp)
	sp.modifiers = [BulletModifiers2D.new(), null]
	var modified := _shot(sp)
	for i in 4:
		assert_eq(modified.get_bullet_transform(i), plain.get_bullet_transform(i), "same pose")
		assert_eq(modified.get_bullet_velocity(i), plain.get_bullet_velocity(i), "same speed")
	assert_false(sp.debug_get_pattern_cache_info()["template_valid"], "no copy of the spawn data is made")
	assert_eq(sp.modifiers.size(), 2, "reads back")
	assert_true(Array(sp.get_setup_warnings()).has("modifiers[1] is empty."), "an empty slot is named")


func test_bullets_and_spread() -> void:
	var sp := _gun(3, BulletSpawner2D.PATTERN_FROM_HELPER_FAN)
	sp.helper_fan_spread = deg_to_rad(20.0)
	var before := _user_state(sp)
	assert_eq(_angles(_shot(sp)), [10.0, 10.0], "the plain fan")
	var more := _mod({ extra_bullets = 2 })
	sp.modifiers = [more]
	assert_eq(_angles(_shot(sp)), [5.0, 5.0, 5.0, 5.0], "five bullets in the same fan")
	more.min_bullet_angle_degrees = 8.0
	assert_eq(_angles(_shot(sp)), [8.0, 8.0, 8.0, 8.0], "the fan opens to keep them apart")
	more.min_bullet_angle_degrees = 2.0
	more.spread_scale = 2.0
	assert_eq(_angles(_shot(sp)), [10.0, 10.0, 10.0, 10.0], "a wider fan stays as wide as asked")
	more.bullets_scale = 2.0
	assert_eq(_shot(sp).get_amount_bullets(), 8, "3 x 2 + 2")
	more.extra_bullets = -100
	assert_eq(_shot(sp).get_amount_bullets(), 1, "one is always left")
	sp.modifiers = []
	assert_eq(_angles(_shot(sp)), [10.0, 10.0], "the plain gun again")
	assert_eq(_user_state(sp), before, "no setting was written")


## One bullet and an upgrade is the start of every spread gun.
func test_a_single_shot_gun_becomes_a_spread_gun() -> void:
	var player: Node2D = add(Node2D.new())
	player.position = Vector2(500, 0)
	for source: int in [BulletSpawner2D.PATTERN_FROM_HELPER_FAN, BulletSpawner2D.PATTERN_FROM_HELPER_AIMED]:
		var sp := _gun(1, source)
		sp.helper_fan_spread = 0.0
		sp.helper_aimed_spread = 0.0
		sp.helper_aimed_target = sp.get_path_to(player)
		sp.modifiers = [_mod({ extra_bullets = 2, min_bullet_angle_degrees = 6.0 })]
		var v := _shot(sp)
		assert_eq(_angles(v), [6.0, 6.0], "three bullets, 6 degrees apart")
		assert_almost_eq(v.get_bullet_transform(1).get_rotation(), 0.0, 0.001, "the middle one flies straight on")
	var around := _gun(1, BulletSpawner2D.PATTERN_FROM_HELPER_FAN)
	around.modifiers = [_mod({ extra_bullets = 3, min_bullet_angle_degrees = 360.0 })]
	assert_eq(_angles(_shot(around)).slice(1), [90.0, 90.0], "never past an even circle")


func test_size_scales_the_bullet_and_its_hitbox() -> void:
	make_wall(Vector2(100, 0))
	var sp := _gun(1, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 0.0)
	sp.helper_ring_radius = 80.0
	sp.spawn_data.collision_shape = H.make_circle_shape(6.0)
	sp.spawn_data.set_collision_mask_from_array([3])
	sp.spawn_data.monitorable = true
	watch_signals(sp)
	handle_events(sp)
	var plain := _shot(sp)
	await physics(4)
	assert_signal_not_emitted(sp, "body_entered", "a plain bullet misses the wall")
	plain.clear_all_bullets()
	sp.modifiers = [_mod({ size_scale = 2.0 }), _mod({ size_scale = 1.5 })]
	var big := _shot(sp)
	assert_almost_eq(big.get_bullet_transform(0).get_scale().x, 3.0 * sp.collect_spawn_transforms()[0].get_scale().x, EPS, "2 x 1.5")
	for i in 10:
		await physics()
		if get_signal_emit_count(sp, "body_entered") > 0:
			break
	assert_signal_emit_count(sp, "body_entered", 1, "three times the reach touches it")


func test_speed_life_and_custom_data() -> void:
	var sp := _gun(2)
	sp.spawn_data.shared_bullets_custom_data = Resource.new()
	var plain := _shot(sp)
	var damage := Resource.new()
	var own: Dictionary = { speed_scale = 1.5, life_time_scale = 2.0, custom_data = damage }
	var before := _user_state(sp)
	sp.modifiers = [_mod({ custom_data = Resource.new() }), _mod(own)]
	var v := _shot(sp)
	assert_almost_eq(v.get_bullet_velocity(0).length(), 150.0, EPS, "speed")
	assert_almost_eq(v.get_bullet_speed_data(0).max_speed, plain.get_bullet_speed_data(0).max_speed * 1.5, EPS, "top speed")
	assert_almost_eq(v.get_life_time_left(), 4.0, EPS, "life time")
	assert_eq(v.get_shared_bullets_custom_data(), damage, "the last custom data wins")
	assert_almost_eq(plain.get_bullet_velocity(0).length(), 100.0, EPS, "a bullet in flight keeps its speed")
	assert_almost_eq(plain.get_life_time_left(), 2.0, EPS, "and its life time")
	sp.spawn_data.all_bullet_life_times = PackedFloat64Array([1.0, 0.5])
	v = _shot(sp)
	assert_almost_eq(v.get_bullet_life_time_left(0), 2.0, EPS, "own life times scale too")
	assert_almost_eq(v.get_bullet_life_time_left(1), 1.0, EPS, "each")
	sp.spawn_data.all_bullet_life_times = PackedFloat64Array()
	assert_eq(_user_state(sp), before, "the user's data is never written")


func test_extra_hits_pierce() -> void:
	var sp := _gun(1, BulletSpawner2D.PATTERN_FROM_SELF)
	sp.spawn_data.collision_mask = 4
	for k in 4:
		make_area(Vector2(60 + 60 * k, 0))
	handle_events(sp)
	watch_signals(sp)
	sp.modifiers = [_mod({ extra_hits = 1 }), _mod({ extra_hits = 1 })]
	_shot(sp)
	await idle(150)
	assert_signal_emit_count(sp, "area_entered", 3, "1 + 2 hits, then it is spent")
	sp.spawn_data.bullet_max_collision_count = 0
	assert_eq(_shot(sp).get_bullet_max_collision_count(), 0, "endless stays endless")
	sp.spawn_data.bullet_max_collision_count = 2
	sp.modifiers = [_mod({ extra_hits = -50 })]
	assert_eq(_shot(sp).get_bullet_max_collision_count(), 1, "one hit is always left")
	sp.modifiers = [_mod({ extra_hits = 2147483647 }), _mod({ extra_hits = 2147483647 })]
	assert_eq(_shot(sp).get_bullet_max_collision_count(), 2147483647, "and the sum never wraps around")


func test_extra_bounces() -> void:
	var sp := _gun(1, BulletSpawner2D.PATTERN_FROM_SELF)
	sp.spawn_data.monitorable = true
	var mask: int = sp.spawn_data.collision_mask
	sp.modifiers = [_mod({ extra_bounces = 2, bounce_mask = WALLS })]
	var v := _shot(sp)
	assert_eq([v.get_bounce_mask(), v.get_bounce_max_count(), v.get_collision_mask()], [WALLS, 2, mask | WALLS], "two bounces off the walls")
	sp.spawn_data.collision_mask |= 2
	sp.spawn_data.bounce_mask = 2
	sp.spawn_data.bounce_max_count = 3
	v = _shot(sp)
	assert_eq([v.get_bounce_mask(), v.get_bounce_max_count()], [WALLS | 2, 5], "on top of its own")
	sp.spawn_data.bounce_max_count = 0
	assert_eq(_shot(sp).get_bounce_max_count(), 0, "endless stays endless")
	sp.modifiers = [_mod({ bounce_mask = WALLS })]
	assert_eq(_shot(sp).get_bounce_mask(), 2, "a mask alone adds no bounces")
	factory.set_time_scale_for_mask(WALLS, 0.5)
	assert_eq(sp.get_process_time_scale(), 1.0, "nothing of it hits walls")
	sp.modifiers = [_mod({ extra_bounces = 1, bounce_mask = WALLS })]
	assert_eq(sp.get_process_time_scale(), 0.5, "now it does")


func test_a_real_bounce_off_a_wall() -> void:
	make_wall(Vector2(120, 0), Vector2(20, 400), WALLS)
	var sp := _gun(1, BulletSpawner2D.PATTERN_FROM_SELF, 300.0)
	sp.spawn_data.monitorable = true
	handle_events(sp)
	sp.modifiers = [_mod({ extra_bounces = 1, bounce_mask = WALLS })]
	var v := _shot(sp)
	await idle(60)
	assert_eq(v.get_active_bullet_count(), 1, "alive")
	assert_lt(v.get_bullet_velocity(0).x, 0.0, "it came back")


func test_fire_rate() -> void:
	var sp := _gun(1)
	sp.process_callback = BulletSpawner2D.PROCESS_PHYSICS
	sp.shoot_interval_sec = 0.5
	watch_signals(sp)
	sp.modifiers = [_mod({ fire_rate_scale = 5.0 })]
	sp.set_shooting_enabled(true)
	for i in 120:
		await physics()
	assert_between(get_signal_emit_count(sp, "volley_fired"), 19, 21, "ten shots a second instead of two")
	sp.set_shooting_enabled(false)
	# An upgrade in the middle of a long wait counts at once.
	sp.modifiers = []
	sp.shoot_interval_sec = 60.0
	sp.set_shooting_enabled(true)
	for i in 5:
		await physics()
	var before: int = get_signal_emit_count(sp, "volley_fired")
	sp.modifiers = [_mod({ fire_rate_scale = 600.0 })]
	for i in 10:
		await physics()
	assert_gt(get_signal_emit_count(sp, "volley_fired"), before, "the long wait is cut")
	assert_eq(sp.shoot_interval_sec, 60.0, "the setting stays")


func test_burst_steps_speed_up_too() -> void:
	var sp := _gun(1)
	sp.process_callback = BulletSpawner2D.PROCESS_PHYSICS
	sp.burst_enabled = true
	sp.burst_count = 3
	sp.burst_interval_sec = 0.5
	watch_signals(sp)
	sp.modifiers = [_mod({ fire_rate_scale = 10.0 })]
	sp.begin_burst()
	for i in 12:
		await physics()
	assert_signal_emit_count(sp, "burst_finished", 1, "three shots 0.05 s apart")


## Power-ups come and go: edited, switched off, appended in place.
func test_every_way_to_change_the_list_reaches_the_next_shot() -> void:
	var sp := _gun(4)
	var more := _mod({ extra_bullets = 4 })
	sp.modifiers = [more]
	assert_eq(_shot(sp).get_amount_bullets(), 8, "on")
	more.enabled = false
	assert_eq(_shot(sp).get_amount_bullets(), 4, "off")
	more.enabled = true
	more.extra_bullets = 1
	assert_eq(_shot(sp).get_amount_bullets(), 5, "edited")
	sp.modifiers.append(more)
	assert_eq(_shot(sp).get_amount_bullets(), 6, "the same one twice stacks")
	sp.modifiers.clear()
	assert_eq(_shot(sp).get_amount_bullets(), 4, "gone")
	sp.modifiers.append(_mod({ life_time_scale = 3.0 }))
	assert_almost_eq(_shot(sp).get_life_time_left(), 6.0, EPS, "the copy of the spawn data follows")
	sp.modifiers[0].life_time_scale = 2.0 # never seen by a setter: appended in place
	assert_almost_eq(_shot(sp).get_life_time_left(), 4.0, EPS, "also an edit of an entry appended in place")
	sp.spawn_data.max_life_time = 5.0
	assert_almost_eq(_shot(sp).get_life_time_left(), 10.0, EPS, "and an edit of the spawn data")
	sp.spawn_data = H.make_volley_data(4, 100.0, 7.0)
	assert_almost_eq(_shot(sp).get_life_time_left(), 14.0, EPS, "and other spawn data")


func test_split_children_inherit_hits_life_and_size() -> void:
	var stage := BulletSplitStage2D.new()
	stage.count = 3
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	var sp := _gun(1, BulletSpawner2D.PATTERN_FROM_SELF, 50.0)
	sp.split_enabled = true
	sp.split_data = chain
	var damage := Resource.new()
	sp.modifiers = [_mod({ extra_hits = 4, life_time_scale = 0.1, size_scale = 2.0, speed_scale = 2.0, custom_data = damage })]
	var children: Array = []
	var lives: Array = []
	sp.bullet_split.connect(func(_at: Vector2, _cause: int, volley: BulletVolley2D, _depth: int) -> void:
		children.append(volley)
		lives.append(volley.get_life_time_left()))
	var parent := _shot(sp)
	var size: float = parent.get_bullet_transform(0).get_scale().x
	await idle(16)
	assert_eq(children.size(), 1, "burst at the end of its short life")
	var child: BulletVolley2D = children[0]
	assert_eq(child.get_bullet_max_collision_count(), 5, "they pierce like the parent")
	assert_almost_eq(lives[0], 0.2, EPS, "live as long")
	assert_almost_eq(child.get_bullet_transform(0).get_scale().x, size, EPS, "are as big")
	assert_almost_eq(child.get_bullet_velocity(0).length(), 100.0, EPS, "as fast")
	assert_eq(child.get_shared_bullets_custom_data(), damage, "and carry its data")


## Dots sit on the bullets a shot would fire, and there are as many.
func _preview_agrees(sp: BulletSpawner2D, bullets: int, what: String) -> void:
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	var shot: Array[Transform2D] = sp.collect_spawn_transforms()
	assert_eq(dots.size(), bullets, what + ": dots")
	assert_eq(shot.size(), bullets, what + ": bullets")
	for i in mini(dots.size(), shot.size()):
		assert_almost_eq(dots[i], shot[i].origin, Vector2(EPS, EPS), what + ": on the bullet")


func test_the_preview_draws_the_modified_pattern() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(6)
	_preview_agrees(sp, 4, "plain")
	var more := _mod({ extra_bullets = 3 })
	sp.modifiers = [more]
	await idle(2)
	_preview_agrees(sp, 7, "upgraded")
	more.extra_bullets = 5
	await idle(2)
	_preview_agrees(sp, 9, "edited")
	sp.modifiers.clear()
	assert_true(sp.shoot_once(), "a shot finds the list cleared in place")
	await idle(2)
	_preview_agrees(sp, 4, "plain again")


## The guide around the dots opens with them.
func test_the_preview_cone_opens_with_the_fan() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_FAN, 2)
	sp.helper_fan_spread = deg_to_rad(10.0)
	sp.modifiers = [_mod({ spread_scale = 6.0 })]
	await idle(6)
	var widest := 0.0
	for p in sp.debug_get_preview_track_points():
		if p.is_finite() and p.length() > 1.0:
			widest = maxf(widest, absf(rad_to_deg(p.angle())))
	assert_almost_eq(widest, 30.0, 0.1, "half of 60 degrees to each side")


func test_the_amount_respects_the_pattern_limit() -> void:
	BulletPatterns2D.set_max_bullets_per_pattern(50)
	var sp := _gun(10)
	sp.modifiers = [_mod({ bullets_scale = 1e6, extra_bullets = 2147483647 })]
	assert_eq(_shot(sp).get_amount_bullets(), 50, "as many as a pattern may have")


## Stacked past what float32 holds: a scale stops growing, a shot still fires.
func test_absurd_stacks_still_fire_finite_bullets() -> void:
	var sp := _gun(2)
	var huge := _mod({ size_scale = 1e30, speed_scale = 1e30, life_time_scale = 1e30, spread_scale = 1e30, fire_rate_scale = 1e30, bullets_scale = 1e30 })
	var tiny := _mod({ size_scale = 1e-30, speed_scale = 1e-30, life_time_scale = 1e-30, fire_rate_scale = 1e-30 })
	BulletPatterns2D.set_max_bullets_per_pattern(10)
	for list: Array in [[huge, huge, huge], [tiny, tiny, tiny], [huge, tiny]]:
		sp.modifiers = list
		var v := _shot(sp)
		assert_eq(broken_bullets(v), [], "finite")
		await idle(2)
		assert_eq(broken_bullets(v), [], "still finite")


func test_broken_values_are_refused() -> void:
	var m := BulletModifiers2D.new()
	for scale: String in ["bullets_scale", "spread_scale", "fire_rate_scale", "size_scale", "speed_scale", "life_time_scale"]:
		for bad: float in [NAN, INF, 0.0, -1.0, 1e300, 1e-300]:
			m.set(scale, bad)
			expect_error_sequence(["BulletModifiers2D: %s must be finite and > 0, keeping the old value." % scale])
		assert_eq(m.get(scale), 1.0, "kept")
	for bad: float in [NAN, -1.0, 361.0]:
		m.min_bullet_angle_degrees = bad
		expect_error_sequence(["BulletModifiers2D: min_bullet_angle_degrees must be between 0 and 360 (0 = off), keeping the old value."])
	m.extra_bounces = -1
	expect_error_sequence(["BulletModifiers2D: extra_bounces must be >= 0, keeping the old value."])
	for bad: int in [-1, 1 << 32]:
		m.bounce_mask = bad
		expect_error_sequence(["BulletModifiers2D: bounce_mask must be between 0 and 4294967295, keeping the old value."])
	m.custom_data = m
	expect_error_sequence(["BulletModifiers2D: custom_data can't be the modifiers themselves, keeping the old value."])
	var sp := _gun()
	sp.modifiers = [m]
	sp.set_modifiers([Resource.new()])
	expect_error_sequence(["BulletSpawner2D: modifiers entries must be BulletModifiers2D or null, keeping the old value."])
	assert_eq(sp.modifiers.size(), 1, "kept")


func test_removed_custom_data_is_let_go() -> void:
	var sp := _gun(2)
	var damage := Resource.new()
	var held: WeakRef = weakref(damage)
	sp.modifiers = [_mod({ custom_data = damage })]
	_shot(sp).clear_all_bullets()
	damage = null
	sp.modifiers = []
	_shot(sp).clear_all_bullets()
	await idle(2)
	assert_null(held.get_ref(), "nothing keeps it once a plain shot was fired")


func test_a_pooled_volley_forgets_them() -> void:
	var sp := _gun(2)
	var plain := _shot(sp)
	var state := [plain.get_life_time_left(), plain.get_bullet_max_collision_count(), plain.get_bullet_velocity(0), plain.get_bullet_transform(1), plain.get_bounce_mask()]
	plain.clear_all_bullets()
	sp.modifiers = [_mod({ extra_hits = 3, extra_bounces = 2, bounce_mask = WALLS, speed_scale = 3.0, size_scale = 2.0, life_time_scale = 2.0 })]
	_shot(sp).clear_all_bullets()
	sp.modifiers = []
	var again := _shot(sp)
	assert_eq(again, plain, "the same volley from the pool")
	assert_eq([again.get_life_time_left(), again.get_bullet_max_collision_count(), again.get_bullet_velocity(0), again.get_bullet_transform(1), again.get_bounce_mask()], state, "plain again")
