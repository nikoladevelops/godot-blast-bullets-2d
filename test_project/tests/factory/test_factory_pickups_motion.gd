extends BlastTest
## How a pickup moves: the built-in burst and magnet, the bullet's own motion
## kept as it was, or the developer's BulletSpeedData2D / BulletCurvesData2D
## (CUSTOM), with optional BulletRotationData2D in every mode; the pull delay;
## per-pickup random scale and rotation; mode edits reaching the next
## conversion only.

const P := preload("res://tests/common/pickup_test_helpers.gd")

var collected: Array = []


func _on_collected(target: Variant, position: Vector2, volley: BulletVolley2D, index: int, value: Variant) -> void:
	collected.append({ "target": target, "position": position, "volley": volley, "index": index, "value": value })


func before_each() -> void:
	await super()
	collected.clear()
	factory.pickup_collected.connect(_on_collected)


func _target(pos: Vector2) -> Node2D:
	var n := Node2D.new()
	n.position = pos
	add(n)
	return n


## A volley of `n` bullets at the origin moving +x with explicit speed data.
func _moving(n: int, speed: float, max_speed: float, accel: float) -> BulletVolley2D:
	var data := H.make_volley_data(n, speed, 60.0)
	for s in data.all_bullet_speed_data:
		s.max_speed = max_speed
		s.acceleration = accel
	var arr: Array = []
	for i in n:
		arr.append(Transform2D(0.0, Vector2(i, 0)))
	data.transforms = arr
	return factory.spawn_volley(data)


func _wait(n: int, frames := 400) -> int:
	var f := 0
	while collected.size() < n and f < frames:
		await idle(1)
		f += 1
	return f


# --- the three modes -------------------------------------------------------------------------------------

func test_mode_ids_are_stable_and_validated() -> void:
	assert_eq(BulletPickupData2D.MOTION_BURST_AND_MAGNET, 0, "serialized id")
	assert_eq(BulletPickupData2D.MOTION_KEEP_BULLET_MOTION, 1, "serialized id")
	assert_eq(BulletPickupData2D.MOTION_CUSTOM, 2, "serialized id")
	var p := BulletPickupData2D.new()
	assert_eq(p.motion_mode, 0, "the built-in coin physics by default")
	p.motion_mode = 3 as BulletPickupData2D.MotionMode
	expect_error_sequence(["BulletPickupData2D: motion_mode must be 0 (Burst And Magnet), 1 (Keep Bullet Motion) or 2 (Custom), keeping the old value."])
	p.motion_mode = (-1) as BulletPickupData2D.MotionMode
	expect_error_sequence(["BulletPickupData2D: motion_mode must be 0 (Burst And Magnet), 1 (Keep Bullet Motion) or 2 (Custom), keeping the old value."])
	assert_eq(p.motion_mode, 0, "kept")


func test_burst_and_magnet_decays_then_accelerates() -> void:
	_moving(1, 400.0, 400.0, 0.0)
	var coin := P.coin()
	coin.initial_velocity_scale = 1.0
	coin.drag = 6.0
	coin.magnet_delay_sec = 0.5
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 4000)))[0]
	var s0 := pv.get_bullet_velocity(0).length()
	await idle(20)
	assert_lt(pv.get_bullet_velocity(0).length(), s0 * 0.7, "drag eats the burst")
	await idle(60)
	assert_gt(pv.get_bullet_velocity(0).y, 100.0, "the magnet pulls it towards the target")


func test_keep_bullet_motion_keeps_the_speed_the_bullets_had() -> void:
	_moving(2, 120.0, 260.0, 80.0)
	await idle(1) # the bullets have accelerated a little already
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_KEEP_BULLET_MOTION
	coin.initial_velocity_scale = 0.01 # ignored in this mode
	coin.drag = 50.0 # ignored too
	coin.magnet_delay_sec = 5.0
	var before := factory.get_active_bullet_count()
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 9000)))[0]
	assert_eq(before, 2, "two bullets")
	var s0 := pv.get_bullet_velocity(0).length()
	assert_gt(s0, 120.0, "the pickup starts at the speed the bullet had reached, not 1%")
	await idle(30)
	assert_gt(pv.get_bullet_velocity(0).length(), s0, "it keeps accelerating like the bullet did")
	await idle(120)
	assert_almost_eq(pv.get_bullet_velocity(0).length(), 260.0, 1.0, "and tops out at the bullet's own top speed")


func test_keep_mode_still_gets_pulled_to_the_target() -> void:
	_moving(1, 200.0, 200.0, 0.0)
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_KEEP_BULLET_MOTION
	coin.magnet_delay_sec = 0.05
	coin.magnet_smoothing = 0.0
	var target := _target(Vector2(0, 300))
	factory.convert_all_bullets_to_pickups(coin, target)
	var frames := await _wait(1)
	assert_eq(collected.size(), 1, "steered from +x round to the target above and collected it (%d frames)" % frames)


func test_custom_mode_uses_the_developers_speed_data() -> void:
	_moving(2, 33.0, 33.0, 0.0)
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_CUSTOM
	coin.speed_data = H.make_speed(500.0, 500.0, 0.0)
	coin.magnet_delay_sec = 0.0
	var target := _target(Vector2(500, 0))
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, target)[0]
	assert_almost_eq(pv.get_bullet_velocity(0).length(), 500.0, 0.5, "the authored speed, not the bullet's")
	var frames := await _wait(2)
	assert_eq(collected.size(), 2, "collected after about a second (%d frames)" % frames)
	assert_lt(frames, 90, "at 500 px/s over ~500 px")


func test_custom_mode_speed_data_may_accelerate() -> void:
	_moving(1, 10.0, 10.0, 0.0)
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_CUSTOM
	coin.speed_data = H.make_speed(50.0, 800.0, 400.0)
	coin.magnet_delay_sec = 0.0
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(9000, 0)))[0]
	var s0 := pv.get_bullet_velocity(0).length()
	await idle(30)
	assert_gt(pv.get_bullet_velocity(0).length(), s0 + 100.0, "accelerates as authored")
	await idle(120)
	assert_almost_eq(pv.get_bullet_velocity(0).length(), 800.0, 1.0, "up to the authored top speed")


func test_custom_mode_without_data_stands_still_and_expires_cleanly() -> void:
	_moving(1, 100.0, 100.0, 0.0)
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_CUSTOM
	coin.lifetime_sec = 0.5
	coin.fade_out_sec = 0.0
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(300, 0)))[0]
	var at := pv.get_bullet_transform(0).origin
	await idle(20)
	assert_eq(pv.get_bullet_transform(0).origin, at, "no speed data means no speed: it stays")
	await idle(30)
	assert_eq(factory.get_active_bullet_count(), 0, "and expires by its lifetime")
	assert_eq(collected.size(), 0, "never collected")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "clean")


func test_custom_mode_with_a_speed_curve() -> void:
	_moving(1, 5.0, 5.0, 0.0)
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_CUSTOM
	var curves := BulletCurvesData2D.new()
	curves.movement_speed_curve = H.make_flat_curve(240.0) # x = normalized pickup lifetime
	coin.curves_data = curves
	coin.magnet_delay_sec = 0.0
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(9000, 0)))[0]
	await idle(5)
	assert_almost_eq(pv.get_bullet_velocity(0).length(), 240.0, 0.5, "the curve drives the speed")


func test_the_pull_delay_applies_in_every_mode() -> void:
	for mode in [BulletPickupData2D.MOTION_BURST_AND_MAGNET, BulletPickupData2D.MOTION_KEEP_BULLET_MOTION, BulletPickupData2D.MOTION_CUSTOM]:
		_moving(1, 100.0, 100.0, 0.0)
		var coin := P.coin()
		coin.motion_mode = mode
		coin.speed_data = H.make_speed(100.0, 100.0, 0.0)
		coin.magnet_delay_sec = 0.5
		coin.initial_velocity_scale = 1.0
		coin.drag = 0.0
		var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 5000)))[0]
		await idle(15)
		assert_almost_eq(pv.get_bullet_velocity(0).y, 0.0, 0.01, "mode %d: before the delay it flies straight" % mode)
		await idle(40)
		assert_gt(pv.get_bullet_velocity(0).y, 1.0, "mode %d: after the delay it turns to the target" % mode)
		pv.clear_all_bullets()
		await idle(1)


func test_rotation_data_spins_the_pickup_in_every_mode() -> void:
	for mode in [BulletPickupData2D.MOTION_BURST_AND_MAGNET, BulletPickupData2D.MOTION_KEEP_BULLET_MOTION]:
		_moving(1, 50.0, 50.0, 0.0)
		var coin := P.coin()
		coin.motion_mode = mode
		coin.rotation_data = H.make_rotation(3.0, 100.0, 0.0)
		coin.magnet_delay_sec = 5.0
		var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 5000)))[0]
		var r0 := pv.get_bullet_transform(0).get_rotation()
		await idle(20)
		var turned := absf(wrapf(pv.get_bullet_transform(0).get_rotation() - r0, -PI, PI))
		assert_gt(turned, 0.5, "mode %d: the rotation data spins it" % mode)
		pv.clear_all_bullets()
		await idle(1)


func test_a_spinning_pickup_is_still_pulled_to_the_target_and_collected() -> void:
	_moving(1, 100.0, 100.0, 0.0)
	var coin := P.coin()
	coin.rotation_data = H.make_rotation(6.0, 100.0, 0.0)
	factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 300)))
	var frames := await _wait(1)
	assert_eq(collected.size(), 1, "spin and pull combine (%d frames)" % frames)


# --- randomization ---------------------------------------------------------------------------------------------

func test_random_scale_and_rotation_stay_in_range_and_pairs_never_reject() -> void:
	var pts: Array = []
	for i in 200:
		pts.append(Vector2(i, 0))
	P.still(factory, pts)
	var coin := P.coin()
	coin.scale_random_min = 3.0 # above the current max of 1.0: accepted
	assert_eq(coin.scale_random_min, 3.0, "no pair rejection")
	coin.scale_random_max = 1.0
	coin.rotation_random_min_degrees = 40.0
	coin.rotation_random_max_degrees = -40.0
	coin.magnet_delay_sec = 5.0
	var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 5000)))[0]
	var lo := INF
	var hi := -INF
	var rlo := INF
	var rhi := -INF
	for i in 200:
		var t := pv.get_bullet_transform(i)
		lo = minf(lo, t.x.length())
		hi = maxf(hi, t.x.length())
		var deg := rad_to_deg(wrapf(t.get_rotation(), -PI, PI))
		rlo = minf(rlo, deg)
		rhi = maxf(rhi, deg)
	assert_gte(lo, 1.0 - 0.001, "scale never below the smaller end")
	assert_lte(hi, 3.0 + 0.001, "never above the larger end")
	assert_gt(hi - lo, 0.5, "and varies")
	assert_gte(rlo, -40.0 - 0.1, "rotation low end")
	assert_lte(rhi, 40.0 + 0.1, "rotation high end")
	assert_gt(rhi - rlo, 20.0, "rotation varies")


func test_randomization_off_draws_nothing_from_the_global_rng() -> void:
	P.still(factory, [Vector2.ZERO, Vector2(5, 0)])
	seed(11)
	var expected := randf()
	seed(11)
	factory.convert_all_bullets_to_pickups(P.coin(), _target(Vector2(0, 5000)))
	assert_eq(randf(), expected, "no scale, rotation or scatter rolls were drawn")


func test_random_rolls_follow_the_global_seed() -> void:
	var coin := P.coin()
	coin.scale_random_min = 0.5
	coin.scale_random_max = 2.0
	coin.magnet_delay_sec = 5.0
	var runs: Array = []
	for r in 2:
		P.still(factory, [Vector2.ZERO, Vector2(5, 0), Vector2(10, 0)])
		seed(4)
		var pv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 5000)))[0]
		runs.append([pv.get_bullet_transform(0).x.length(), pv.get_bullet_transform(1).x.length(), pv.get_bullet_transform(2).x.length()])
		pv.clear_all_bullets()
		await idle(1)
	assert_eq(runs[0], runs[1], "seed(4) reproduces the rolls")


# --- edits -------------------------------------------------------------------------------------------------------

func test_a_mode_edit_reaches_the_next_conversion_not_the_flying_pickups() -> void:
	_moving(1, 100.0, 100.0, 0.0)
	var coin := P.coin()
	coin.motion_mode = BulletPickupData2D.MOTION_KEEP_BULLET_MOTION
	coin.magnet_delay_sec = 5.0
	var first: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 5000)))[0]
	coin.motion_mode = BulletPickupData2D.MOTION_BURST_AND_MAGNET
	coin.drag = 20.0
	_moving(1, 100.0, 100.0, 0.0)
	var second: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 5000)))[0]
	await idle(30)
	assert_almost_eq(first.get_bullet_velocity(0).length(), 100.0, 0.5, "the pickup made before the edit keeps flying at the kept speed")
	assert_lt(second.get_bullet_velocity(0).length(), 60.0, "the one made after the edit drags")


## A top speed of 0 means "no cap" everywhere: the magnet's
## magnet_max_speed, and a Keep Bullet Motion pickup made from a bullet with
## an unlimited top speed (it used to be capped at the speed it had).
func test_a_zero_top_speed_never_caps_a_pickup() -> void:
	_moving(1, 100.0, 0.0, 600.0)
	var keep := P.coin()
	keep.motion_mode = BulletPickupData2D.MOTION_KEEP_BULLET_MOTION
	keep.magnet_delay_sec = 5.0
	var kv: BulletVolley2D = factory.convert_all_bullets_to_pickups(keep, _target(Vector2(0, 90000)))[0]
	var k0 := kv.get_bullet_velocity(0).length()
	await idle(60)
	assert_gt(kv.get_bullet_velocity(0).length(), k0 + 400.0, "keep mode: the unlimited bullet keeps accelerating")
	_moving(1, 100.0, 100.0, 0.0)
	var coin := P.coin()
	coin.initial_velocity_scale = 1.0
	coin.drag = 0.0
	coin.magnet_delay_sec = 0.0
	coin.magnet_acceleration = 2000.0
	coin.magnet_max_speed = 0.0
	var mv: BulletVolley2D = factory.convert_all_bullets_to_pickups(coin, _target(Vector2(0, 900000)))[0]
	await idle(60)
	assert_gt(mv.get_bullet_velocity(0).length(), 1000.0, "magnet_max_speed 0: the pull has no top speed")


# --- magnet_radius, drift_velocity, keep_upright ------------------------------------------------------

## A bonus that waits: no burst, no delay.
func _waiting(radius: float) -> BulletPickupData2D:
	var bonus := P.coin()
	bonus.magnet_delay_sec = 0.0
	bonus.magnet_radius = radius
	return bonus


func _spawn_at(bonus: BulletPickupData2D, points: Array, target: Variant, velocity := Vector2.ZERO) -> BulletVolley2D:
	var transforms: Array[Transform2D] = []
	for point: Vector2 in points:
		transforms.append(Transform2D(0.0, point))
	return factory.spawn_pickups(bonus, transforms, target, velocity)[0]


func test_a_magnet_radius_pulls_only_what_is_near() -> void:
	var player := _target(Vector2(0, 0))
	var pv := _spawn_at(_waiting(150.0), [Vector2(140, 0), Vector2(160, 0), Vector2(0, 900)], player)
	await _wait(1)
	await idle(30)
	assert_eq(collected.size(), 1, "only the one inside the radius")
	assert_eq(pv.get_bullet_transform(1).origin, Vector2(160, 0), "just outside it nothing moves")
	assert_eq(pv.get_bullet_transform(2).origin, Vector2(0, 900), "nor far away")
	player.position = Vector2(0, 800)
	await _wait(2)
	await idle(30)
	assert_eq(collected.size(), 2, "the target walks up to the far one")
	assert_eq(pv.get_bullet_transform(1).origin, Vector2(160, 0), "the other still waits")


func test_a_pulled_pickup_never_lets_go() -> void:
	var player := _target(Vector2(100, 0))
	var bonus := _waiting(120.0)
	bonus.magnet_acceleration = 400.0
	_spawn_at(bonus, [Vector2.ZERO], player)
	await idle(3)
	player.position = Vector2(-500, 2000) # far out of the radius, and not straight ahead
	assert_lt(await _wait(1, 600), 600, "it follows, however far the target runs")


func test_the_delay_holds_a_near_pickup_back() -> void:
	var bonus := _waiting(200.0)
	bonus.magnet_delay_sec = 0.5
	var pv := _spawn_at(bonus, [Vector2(100, 0)], _target(Vector2.ZERO))
	await idle(28)
	assert_eq(pv.get_bullet_transform(0).origin, Vector2(100, 0), "still in its delay")
	assert_lt(await _wait(1, 60), 60, "then it comes")


func test_drag_ends_only_for_the_pulled_ones() -> void:
	var bonus := _waiting(300.0)
	bonus.drag = 5.0
	bonus.initial_velocity_scale = 1.0
	bonus.magnet_acceleration = 600.0
	var pv := _spawn_at(bonus, [Vector2(-280, 0), Vector2(0, 2000)], _target(Vector2.ZERO), Vector2(200, 0))
	await idle(30)
	assert_gt(pv.get_bullet_velocity(0).length(), 350.0, "the pulled one speeds up")
	assert_lt(pv.get_bullet_velocity(1).length(), 30.0, "the waiting one runs out of its burst")


func test_drift_moves_a_waiting_pickup_steadily() -> void:
	var bonus := _waiting(100.0)
	bonus.drift_velocity = Vector2(0, 60)
	var pv := _spawn_at(bonus, [Vector2(500, 0)], _target(Vector2(0, 0)))
	assert_eq(pv.get_bullet_velocity(0), Vector2(0, 60), "reported from the start")
	await idle(61)
	var fallen: Vector2 = pv.get_bullet_transform(0).origin
	assert_almost_eq(fallen.y, 61.0, 0.01, "60 px each second")
	assert_eq(fallen.x, 500.0, "straight down")


func test_a_falling_pickup_still_reaches_its_target() -> void:
	var bonus := _waiting(300.0)
	bonus.drift_velocity = Vector2(0, 250)
	bonus.collect_radius = 6.0
	_spawn_at(bonus, [Vector2(-200, -150), Vector2(180, 90), Vector2(0, 250)], _target(Vector2.ZERO))
	assert_lt(await _wait(3), 400, "the pull aims through the fall, from above, beside and below")


func test_the_other_modes_wait_for_the_target_too() -> void:
	var keep := _waiting(200.0)
	keep.motion_mode = BulletPickupData2D.MOTION_KEEP_BULLET_MOTION
	var player := _target(Vector2(600, 100))
	var pv := _spawn_at(keep, [Vector2.ZERO], player, Vector2(150, 0))
	await idle(60)
	assert_almost_eq(pv.get_bullet_transform(0).origin.x, 150.0, 0.1, "straight on out of reach")
	assert_eq(pv.get_bullet_transform(0).origin.y, 0.0, "no steering yet")
	await _wait(1)
	assert_eq(collected.size(), 1, "it turns to the target as it passes")
	assert_almost_eq(pv.get_bullet_velocity(0).length(), 150.0, 0.1, "with the speed it had")


func test_each_group_member_pulls_its_own() -> void:
	var left := _target(Vector2(-500, 0))
	var right := _target(Vector2(500, 0))
	left.add_to_group("collectors")
	right.add_to_group("collectors")
	var pv := _spawn_at(_waiting(100.0), [Vector2(-420, 0), Vector2(300, 0)], "collectors")
	await _wait(1)
	await idle(20)
	assert_eq(collected.size(), 1, "one is near its member")
	assert_eq(collected[0].target, left, "and flies to it")
	assert_eq(pv.get_bullet_transform(1).origin, Vector2(300, 0), "the other waits for its own")


func test_a_script_widens_the_magnet_of_flying_pickups() -> void:
	var pv := _spawn_at(_waiting(50.0), [Vector2(900, 0), Vector2(0, 700)], _target(Vector2.ZERO))
	await idle(20)
	assert_eq(collected.size(), 0, "out of reach")
	pv.homing_lose_range_px = 0.0
	await _wait(2)
	assert_eq(collected.size(), 2, "now everything comes")


## Also when it goes right before the tick that would have pulled it (the 13th).
func test_a_waiting_pickup_whose_target_is_gone_drifts_on() -> void:
	for ticks: int in [3, 10, 11, 12]:
		var player := _target(Vector2(100, 0))
		var bonus := _waiting(200.0)
		bonus.magnet_delay_sec = 0.19
		bonus.drift_velocity = Vector2(0, 30)
		var pv := _spawn_at(bonus, [Vector2.ZERO], player)
		await idle(ticks)
		player.free()
		await idle(60 - ticks)
		var at := pv.get_bullet_transform(0).origin
		assert_almost_eq(at.y, 30.0, 0.01, "gone after %d ticks: it falls on" % ticks)
		assert_eq(at.x, 0.0, "gone after %d ticks: and is pulled nowhere" % ticks)


func test_upright_art_never_turns() -> void:
	for is_upright: bool in [true, false]:
		collected.clear()
		var bonus := _waiting(0.0)
		bonus.keep_upright = is_upright
		bonus.magnet_acceleration = 300.0
		var pv := _spawn_at(bonus, [Vector2.ZERO], _target(Vector2(-300, 300)))
		await idle(10)
		var turned: float = pv.get_bullet_transform(0).get_rotation()
		assert_eq(is_zero_approx(turned), is_upright, "keep_upright %s: turned by %.2f" % [is_upright, turned])
		assert_lt(await _wait(1), 400, "it reaches its target either way")


func test_a_magnet_leaves_nothing_behind_in_the_pool() -> void:
	var bonus := _waiting(80.0)
	bonus.drift_velocity = Vector2(0, 90)
	var pv := _spawn_at(bonus, [Vector2.ZERO], _target(Vector2(0, 5000)))
	var id := pv.get_instance_id()
	factory.clear_active_bullets()
	await idle(2)
	var plain := P.still(factory, [Vector2.ZERO], 100.0)
	assert_eq(plain.get_instance_id(), id, "the same volley again")
	await idle(60)
	assert_eq(plain.get_bullet_velocity(0), Vector2(100, 0), "no fall, no drag, no pull")
	assert_eq(plain.homing_lose_range_px, 0.0, "no range")


func test_new_motion_settings_reject_broken_values() -> void:
	var bonus := _waiting(80.0)
	bonus.magnet_radius = -1.0
	bonus.magnet_radius = NAN
	expect_error_sequence(["BulletPickupData2D: magnet_radius must be finite and >= 0, keeping the old value.", "BulletPickupData2D: magnet_radius must be finite and >= 0, keeping the old value."])
	bonus.drift_velocity = Vector2(INF, 0)
	expect_error_sequence(["BulletPickupData2D: drift_velocity must be finite, keeping the old value."])
	assert_eq([bonus.magnet_radius, bonus.drift_velocity], [80.0, Vector2.ZERO], "kept")
