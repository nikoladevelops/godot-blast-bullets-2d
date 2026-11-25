extends BlastTest
## Spin + pattern scale fold into ONE matrix about the generator origin: a
## spun volley is a rigid rotation of the plain one, mirrored generators stay
## mirrored, sheared customs keep their shear, transforms_scale scales bases
## without un-mirroring, spin off leaves the layout exact.
##
## Spin-path perf: a 10k-bullet collect with advancing spin must stay far
## below frame budget. Spin is one folded matrix per volley (not per-bullet
## trig), so the collect cost is the generator's alone. Bound is generous
## on purpose (debug headless jitters): it catches pathological regressions
## (per-bullet extension round-trips, trig storms), not 10% drift.

func _line_spawner() -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_LINE, 3)
	sp.helper_line_direction = Vector2(1, 0)
	sp.helper_line_spacing = 40.0
	return sp


func _spin_to(sp: BulletSpawner2D, target_deg: float) -> float:
	sp.reset_spin_angle()
	sp.spin_enabled = true
	sp.spin_speed_deg_per_sec = 720.0
	for i in 200:
		await idle(1)
		if absf(sp.get_spin_angle_deg()) >= target_deg:
			break
	sp.spin_enabled = false
	return sp.get_spin_angle_deg()


func _rot(deg: float) -> Transform2D:
	var r := deg_to_rad(deg)
	return Transform2D(Vector2(cos(r), sin(r)), Vector2(-sin(r), cos(r)), Vector2.ZERO)


func test_spin_is_rigid_rotation() -> void:
	var sp := _line_spawner()
	sp.reset_spin_angle()
	var plain = sp.collect_spawn_transforms()
	var ang: float = await _spin_to(sp, 40.0)
	assert_gt(ang, 5.0, "spin advanced")
	var spun = sp.collect_spawn_transforms()
	assert_eq(spun.size(), plain.size(), "same slot count")
	for i in plain.size():
		var a: Transform2D = plain[i]
		var b: Transform2D = spun[i]
		assert_almost_eq(b.get_origin(), a.get_origin().rotated(deg_to_rad(ang)), Vector2(0.5, 0.5), "slot %d origin rotated" % i)
		assert_almost_eq(angle_difference(b.get_rotation(), a.get_rotation() + deg_to_rad(ang)), 0.0, 0.01, "slot %d facing rotated" % i)


func test_mirrored_generator_stays_mirrored_under_spin() -> void:
	var sp := _line_spawner()
	var marker: Node2D = add(Node2D.new())
	marker.scale = Vector2(-1, 1)
	sp.set_transforms_generator(marker)
	sp.reset_spin_angle()
	var mplain = sp.collect_spawn_transforms()
	var mang: float = await _spin_to(sp, 40.0)
	var mspun = sp.collect_spawn_transforms()
	assert_eq(mplain.size(), 3)
	assert_eq(mspun.size(), 3)
	var rot := _rot(mang)
	for i in mplain.size():
		var a: Transform2D = mplain[i]
		var b: Transform2D = mspun[i]
		assert_lt(a.determinant(), 0.0, "plain slot %d mirrored" % i)
		assert_lt(b.determinant(), 0.0, "spun slot %d still mirrored" % i)
		var expect: Transform2D = rot * a
		assert_almost_eq(b.x, expect.x, Vector2(0.05, 0.05), "slot %d basis x" % i)
		assert_almost_eq(b.y, expect.y, Vector2(0.05, 0.05), "slot %d basis y" % i)
		assert_almost_eq(b.get_origin(), expect.get_origin(), Vector2(0.5, 0.5), "slot %d origin" % i)


func test_shear_preserved_under_spin() -> void:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM, 2)
	var shear := Transform2D(Vector2(1, 0.5), Vector2(0, 1), Vector2(60, 0))
	sp.set_helper_custom_transforms([shear, Transform2D(0.0, Vector2(-60, 0))])
	sp.reset_spin_angle()
	var cplain = sp.collect_spawn_transforms()
	var cang: float = await _spin_to(sp, 40.0)
	var cspun = sp.collect_spawn_transforms()
	assert_eq(cspun.size(), 2)
	var expect: Transform2D = _rot(cang) * (cplain[0] as Transform2D)
	assert_almost_eq((cspun[0] as Transform2D).x, expect.x, Vector2(0.01, 0.01), "shear basis x exact")
	assert_almost_eq((cspun[0] as Transform2D).y, expect.y, Vector2(0.01, 0.01), "shear basis y exact")


func test_transforms_scale_keeps_mirroring_and_shear() -> void:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	var marker: Node2D = add(Node2D.new())
	marker.scale = Vector2(-1, 1)
	sp.set_transforms_generator(marker)
	sp.transforms_scale = 1.0
	var plain = sp.collect_spawn_transforms()
	sp.transforms_scale = 2.0
	var scaled = sp.collect_spawn_transforms()
	assert_eq(scaled.size(), 4)
	for i in plain.size():
		var a: Transform2D = plain[i]
		var b: Transform2D = scaled[i]
		assert_lt(b.determinant(), 0.0, "slot %d still mirrored" % i)
		assert_almost_eq(b.x, a.x * 2.0, Vector2(0.01, 0.01), "slot %d basis x doubled" % i)
		assert_almost_eq(b.y, a.y * 2.0, Vector2(0.01, 0.01), "slot %d basis y doubled" % i)
		assert_almost_eq(b.origin, a.origin, Vector2(0.01, 0.01), "slot %d origin untouched" % i)


func test_spin_off_layout_exact() -> void:
	var sp := _line_spawner()
	sp.reset_spin_angle()
	var v = sp.collect_spawn_transforms()
	assert_eq(v.size(), 3)
	assert_almost_eq((v[0] as Transform2D).get_origin(), Vector2(-40, 0), Vector2(0.5, 0.5), "unspun layout exact")


func test_10k_spin_collect_budget() -> void:
	var sp := make_spawner(H.make_volley_data(4), BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL, 10000)
	sp.set_spin_enabled(true)
	sp.set_spin_speed_deg_per_sec(90.0)
	await idle(2)
	var worst := 0
	for i in 5:
		var t0 := Time.get_ticks_usec()
		var tf: Array = sp.collect_spawn_transforms()
		var dt := int(Time.get_ticks_usec() - t0)
		worst = maxi(worst, dt)
		assert_eq(tf.size(), 10000, "10k spiral collects with spin on")
		await idle(1)
	print("BENCH worst 10k spin collect usec=", worst)
	assert_lt(float(worst), time_budget_ms(25.0) * 1000.0, "10k spin collect stays in the millisecond class")


func test_set_spin_angle_turns_the_next_shot_spin_on_or_off() -> void:
	var sp := _line_spawner()
	sp.reset_spin_angle()
	var plain = sp.collect_spawn_transforms()
	sp.set_spin_angle_deg(450.0)
	assert_almost_eq(sp.get_spin_angle_deg(), 90.0, 1e-9, "wrapped to 0..360")
	var turned = sp.collect_spawn_transforms()
	for i in plain.size():
		assert_almost_eq((turned[i] as Transform2D).get_origin(), (plain[i] as Transform2D).get_origin().rotated(PI / 2.0), Vector2(0.01, 0.01), "slot %d turned 90 deg with spin off" % i)
	sp.set_spin_angle_deg(NAN)
	expect_error_sequence(["BulletSpawner2D::set_spin_angle_deg: degrees must be finite, keeping the old angle."])
	sp.spin_mode = BulletSpawner2D.SPIN_OSCILLATE
	sp.set_spin_angle_deg(10.0)
	expect_error_sequence(["BulletSpawner2D::set_spin_angle_deg: in Oscillate mode the angle follows spin_amplitude_deg and spin_frequency_hz; use reset_spin_angle() to restart the swing. Keeping the old angle."])
	assert_almost_eq(sp.get_spin_angle_deg(), 90.0, 1e-9, "kept")


func test_set_spin_angle_poses_the_preview_without_a_rebuild() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_LINE, 3)
	await idle(6)
	var stats: Dictionary = sp.debug_get_preview_stats()
	sp.set_spin_angle_deg(45.0)
	await idle(3)
	assert_eq(int(sp.debug_get_preview_stats()["rebuilds"]), int(stats["rebuilds"]), "posed, not rebuilt")
	var pose: Transform2D = sp.debug_get_preview_layers()[0]["transform"]
	assert_almost_eq(angle_difference(pose.get_rotation(), deg_to_rad(45.0)), 0.0, 0.0001, "the preview layer is posed at the new angle")


## An Oscillate swing never jumps when its frequency changes (the clock was a
## time wrapped by the NEW period: 1 Hz -> 2 Hz moved the angle from -0.6 to
## +0.95 amplitudes in one frame), and a frequency of 0 holds it where it is
## (it snapped to 0).
func test_an_oscillate_frequency_change_keeps_the_angle() -> void:
	var sp := _line_spawner()
	sp.spin_mode = BulletSpawner2D.SPIN_OSCILLATE
	sp.spin_amplitude_deg = 60.0
	sp.spin_frequency_hz = 1.0
	sp.spin_enabled = true
	await idle(40) # 2/3 of a swing: well away from 0
	var before: float = sp.get_spin_angle_deg()
	assert_gt(absf(before), 10.0, "mid swing")
	sp.spin_frequency_hz = 2.0
	await idle(1)
	assert_almost_eq(sp.get_spin_angle_deg(), before, 60.0 * TAU * 2.0 / 60.0 + 0.01, "one frame of the new frequency away, never a jump")
	var held: float = sp.get_spin_angle_deg()
	sp.spin_frequency_hz = 0.0
	await idle(10)
	assert_almost_eq(sp.get_spin_angle_deg(), held, 0.0001, "a frequency of 0 holds the swing where it is")
