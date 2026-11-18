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


## restore_first: a restored Resource whose script frees the spawner ends the
## call there (it once went on with the freed spawner: SIGSEGV).
func test_a_restore_that_frees_the_spawner_ends_the_call() -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletVolleyData2D\nvar victim: Node\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and is_instance_valid(victim):\n\t\tvictim.free()\n"
	script.reload()
	var sp := make_spawner(H.make_volley_data(2, 100.0, 3.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	var scripted = script.new()
	scripted.victim = sp
	assert_eq(sp.apply_settings({"spawn_data": scripted}), 1, "applied")
	scripted = null # the spawner holds the only reference now
	assert_eq(sp.apply_settings({"helper_bullets_amount": 3}, true), 0, "the restore freed the spawner: nothing more")
	assert_true(not is_instance_valid(sp) or sp.is_queued_for_deletion(), "freed (queued until the frame ends)")
	await idle(2)
	assert_false(is_instance_valid(sp), "gone")


## A restored resource is held by the spawner only: freeing the spawner frees
## it (the baseline once leaked every restored value).
func test_restored_resources_are_released_with_the_spawner() -> void:
	var a := H.make_volley_data(2, 100.0, 3.0)
	var wa: WeakRef = weakref(a)
	var sp := make_spawner(a, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	a = null
	sp.apply_settings({"spawn_data": H.make_volley_data(2, 100.0, 3.0)})
	sp.restore_settings()
	assert_eq(sp.spawn_data, wa.get_ref(), "restored")
	sp.free()
	await idle(1)
	assert_null(wa.get_ref(), "released with the spawner")


## A null resource (an empty Ref read back with get()) is a null: applied, and
## restored the same way.
func test_a_null_resource_applies_as_null() -> void:
	var sp := make_spawner(H.make_volley_data(4, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	sp.flock = BulletFlock2D.new()
	var empty: BulletFlock2D = null
	assert_eq(sp.apply_settings({"flock": empty, "clash": sp.get("clash")}), 2, "typed nulls apply")
	assert_null(sp.flock, "set to null")
	sp.restore_settings()
	assert_not_null(sp.flock, "restored")
	assert_eq(sp.apply_settings({"flock": null}), 1, "an untyped null applies too")
	assert_null(sp.flock, "set to null again")


## One call, one preview rebuild: preview look setters, geometry knobs and a
## restore_first all land in one batch.
func test_one_call_rebuilds_the_preview_once() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 8)
	await idle(6)
	var before: int = sp.debug_get_preview_stats()["rebuilds"]
	sp.apply_settings({"preview_dot_color": Color.RED, "preview_path_color": Color.BLUE, "helper_ring_radius": 90.0, "helper_bullets_amount": 12})
	await idle(2)
	assert_eq(sp.debug_get_preview_stats()["rebuilds"] - before, 1, "one rebuild for four settings")
	before = sp.debug_get_preview_stats()["rebuilds"]
	sp.apply_settings({"helper_ring_radius": 40.0}, true)
	await idle(2)
	assert_eq(sp.debug_get_preview_stats()["rebuilds"] - before, 1, "one rebuild with restore_first too")


## The values are read once: a handler that edits the caller's Dictionary
## while the setters run changes nothing of this call.
func test_the_callers_dictionary_is_read_once() -> void:
	var sp := make_spawner(H.make_volley_data(4, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	var settings := {"shooting_enabled": true, "helper_bullets_amount": 9}
	sp.shooting_started.connect(func() -> void: settings.clear())
	assert_eq(sp.apply_settings(settings), 2, "both applied")
	assert_eq(sp.helper_bullets_amount, 9, "the second value was read before the handler emptied the Dictionary")
	sp.set_shooting_enabled(false)


## An engine-typed Array setting (Array[Transform2D]) checks its elements: a
## wrong one is refused with the plugin's own text and not counted (Godot's
## conversion failed with an opaque error, the setter never ran, and the call
## still counted it as applied). Ints are accepted where floats are typed.
func test_a_typed_array_setting_checks_its_elements() -> void:
	var sp := make_spawner(H.make_volley_data(2, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM, 2)
	assert_eq(sp.apply_settings({"helper_custom_transforms": [Transform2D(), 1]}), 0, "refused")
	expect_error_sequence(["BulletSpawner2D.apply_settings: setting 'helper_custom_transforms' expects Array[Transform2D], got an Array holding int at index 1, ignoring it."])
	assert_eq(sp.helper_custom_transforms.size(), 0, "nothing written")
	assert_eq(sp.apply_settings({"helper_custom_transforms": [Transform2D(0.0, Vector2(5, 0))]}), 1, "a right one applies")
	assert_eq(sp.helper_custom_transforms.size(), 1, "written")
