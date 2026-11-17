extends BlastTest
## PatternSpawner2D.apply_settings / restore_settings: a Dictionary of
## property names sets a spawner up in one call (a boss attack, a weapon
## level), refusing unknown names (with a suggestion) and wrong types one by
## one; restore_settings puts back every property apply_settings changed,
## at the value it had before the first change (the scene's own setup).


func test_settings_apply_and_restore_the_scene_values() -> void:
	var sp := make_spawner(H.make_volley_data(4, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	sp.helper_ring_radius = 33.0
	sp.shoot_interval_sec = 0.7
	var applied: int = sp.apply_settings({"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_FAN, "helper_bullets_amount": 7, "helper_fan_spread": 1.2, "shoot_interval_sec": 0.2, "spin_enabled": true})
	assert_eq(applied, 5, "five settings applied")
	assert_eq(sp.pattern_source, BulletSpawner2D.PATTERN_FROM_HELPER_FAN, "pattern")
	assert_eq(sp.collect_spawn_transforms().size(), 7, "seven bullets")
	assert_almost_eq(sp.shoot_interval_sec, 0.2, 0.0001, "interval")
	sp.apply_settings({"shoot_interval_sec": 0.5})
	assert_almost_eq(sp.shoot_interval_sec, 0.5, 0.0001, "a second call")
	sp.restore_settings()
	assert_eq(sp.pattern_source, BulletSpawner2D.PATTERN_FROM_HELPER_RING, "restored to the scene's pattern")
	assert_eq(sp.helper_bullets_amount, 4, "and amount")
	assert_almost_eq(sp.shoot_interval_sec, 0.7, 0.0001, "the value before the FIRST change, not the second")
	assert_false(sp.spin_enabled, "spin back off")
	assert_almost_eq(sp.helper_ring_radius, 33.0, 0.0001, "untouched settings stay")


func test_restore_first_switches_attacks_cleanly() -> void:
	var sp := make_spawner(H.make_volley_data(4, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	sp.apply_settings({"spin_enabled": true, "spin_speed_deg_per_sec": 90.0, "burst_enabled": true})
	sp.apply_settings({"helper_bullets_amount": 12}, true)
	assert_false(sp.spin_enabled, "the previous attack's spin is gone")
	assert_false(sp.burst_enabled, "and its burst")
	assert_eq(sp.helper_bullets_amount, 12, "the new attack applied")


func test_unknown_names_and_wrong_types_are_refused_one_by_one() -> void:
	var sp := make_spawner(H.make_volley_data(4, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	var applied: int = sp.apply_settings({"helper_bullet_amount": 3, "shoot_interval_sec": "fast", "helper_ring_radius": 20, "zzz": 1})
	expect_error_sequence([
		"BulletSpawner2D.apply_settings: unknown setting 'helper_bullet_amount' (did you mean 'helper_bullets_amount'?), ignoring it.",
		"BulletSpawner2D.apply_settings: setting 'shoot_interval_sec' expects float, got String, ignoring it.",
		"BulletSpawner2D.apply_settings: unknown setting 'zzz', ignoring it.",
	])
	assert_eq(applied, 1, "the valid one (an int for a float) still applied")
	assert_almost_eq(sp.helper_ring_radius, 20.0, 0.0001, "converted")
	sp.apply_settings({"shoot_interval_sec": -1.0})
	expect_error_sequence(["BulletSpawner2D: shoot_interval_sec must be finite and > 0, keeping the old value."])
	assert_eq(sp.apply_settings({}), 0, "an empty Dictionary changes nothing")


func test_resources_and_lasers_work_too() -> void:
	var data := LaserData2D.new()
	var ls := LaserSpawner2D.new()
	ls.shooting_enabled = false
	add(ls)
	assert_eq(ls.apply_settings({"laser_data": data, "helper_bullets_amount": 3}), 2, "a laser spawner takes settings")
	assert_eq(ls.laser_data, data, "a resource setting")
	ls.apply_settings({"laser_data": BulletVolleyData2D.new()})
	expect_error_sequence(["LaserSpawner2D.apply_settings: setting 'laser_data' expects LaserData2D, got BulletVolleyData2D, ignoring it."])
	ls.restore_settings()
	assert_null(ls.laser_data, "restored to null")
