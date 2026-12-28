extends BlastTest
## LaserSpawner2D.keep_burning: the auto fire of a Beam lights ONE laser and
## keeps it burning as long as the spawner shoots, whatever active_sec says. It
## fades when the shooting stops, for every way it can stop, and is lit again
## shoot_interval_sec after it went out. Bolts, single shots and shots of a
## pattern list are ordinary shots.

const STEP := 1.0 / 60.0

var _fired: Array[LaserVolley2D] = []


func before_each() -> void:
	await super()
	_fired = []


func _torch(interval := 0.1) -> LaserSpawner2D:
	var sp := LaserSpawner2D.new()
	sp.shooting_enabled = false
	sp.laser_data = H.make_laser(0.0, 0.0, 0.05, 0.0)
	sp.keep_burning = true
	sp.shoot_interval_sec = interval
	sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_FAN
	sp.helper_bullets_amount = 1
	sp.laser_fired.connect(func(laser: LaserVolley2D, _shot: int) -> void: _fired.append(laser))
	return sp


func _lit(sp: LaserSpawner2D) -> LaserVolley2D:
	add(sp)
	sp.shooting_enabled = true
	for frame in 20:
		await idle(1)
		if not _fired.is_empty():
			break
	assert_eq(_fired.size(), 1, "lit")
	return _fired[0]


func _burns(laser: LaserVolley2D) -> bool:
	return is_instance_valid(laser) and laser.is_laser_active() and laser.get_phase() < LaserVolley2D.PHASE_FADING


func test_one_beam_burns_while_it_shoots() -> void:
	var sp := _torch()
	watch_signals(sp)
	var laser: LaserVolley2D = await _lit(sp)
	await idle(120) # 2 s: 40 times its own active_sec, 20 intervals
	assert_true(_burns(laser), "still the same beam")
	assert_eq(_fired.size(), 1, "and only that one")
	assert_signal_emit_count(sp, "volley_skipped", 0, "nothing is reported as skipped")
	sp.shooting_enabled = false
	await idle(2)
	assert_false(_burns(laser), "out")
	await idle(30)
	assert_eq(_fired.size(), 1, "and stays out")


func test_it_hits_on_the_interval_without_a_break() -> void:
	var target: Area2D = make_area(Vector2(200, 0))
	assert_eq(target.collision_layer, 4)
	var sp := _torch()
	sp.laser_data.hit_interval_sec = 0.1
	var hits: Array[int] = []
	sp.laser_hit.connect(func(_t: Object, _l: LaserVolley2D, _b: int, _p: Vector2) -> void: hits.append(Engine.get_physics_frames()))
	await _lit(sp)
	await idle(120)
	assert_between(hits.size(), 19, 21, "ten hits a second")
	for k in range(1, hits.size()):
		assert_between(hits[k] - hits[k - 1], 5, 7, "evenly")


func test_every_way_to_stop_puts_it_out(way: String = use_parameters(["shooting", "keep_burning", "data", "tree", "disabled", "freed", "end"])) -> void:
	var sp := _torch()
	var laser: LaserVolley2D = await _lit(sp)
	match way:
		"shooting": sp.shooting_enabled = false
		"keep_burning": sp.keep_burning = false
		"data": sp.laser_data = H.make_laser()
		"tree": sp.get_parent().remove_child(sp)
		"disabled": sp.process_mode = Node.PROCESS_MODE_DISABLED
		"freed": sp.queue_free()
		"end": laser.end_laser()
	await idle(3)
	assert_false(_burns(laser), "out")
	if way == "tree":
		sp.queue_free()


func test_a_freed_spawner_never_leaves_an_endless_beam(policy: int = use_parameters([0, 1, 2, 3])) -> void:
	var sp := _torch()
	sp.orphaned_lasers = policy as LaserSpawner2D.OrphanedLasers
	var laser: LaserVolley2D = await _lit(sp)
	sp.free()
	await idle(3)
	assert_false(_burns(laser), "policy %d" % policy)


func test_it_is_lit_again_an_interval_after_it_went_out() -> void:
	var sp := _torch(0.5)
	var laser: LaserVolley2D = await _lit(sp)
	await idle(60)
	laser.end_laser()
	var waited := 0
	for frame in 60:
		await idle(1)
		waited += 1
		if _fired.size() > 1:
			break
	assert_between(waited, 28, 33, "half a second in the dark, however long it burned")


func test_it_fades_and_grows_like_any_beam() -> void:
	var sp := _torch()
	sp.laser_data = H.make_laser(0.0, 0.1, 0.05, 0.2)
	var laser: LaserVolley2D = await _lit(sp)
	await idle(30)
	sp.shooting_enabled = false
	await idle(3)
	assert_eq(laser.get_phase(), LaserVolley2D.PHASE_FADING, "fades")
	await idle(15)
	assert_false(laser.is_laser_active(), "gone after its fade")


func test_a_burst_or_a_warning_lights_one_beam() -> void:
	var sp := _torch()
	sp.burst_enabled = true
	sp.burst_count = 4
	sp.telegraph_enabled = true
	sp.telegraph_sec = 0.2
	watch_signals(sp)
	add(sp)
	sp.shooting_enabled = true
	for frame in 60:
		await idle(1)
	assert_eq(_fired.size(), 1, "one beam, not a burst")
	assert_signal_emit_count(sp, "volley_telegraphed", 1, "warned once")
	assert_true(_burns(_fired[0]), "and it burns")


func test_single_shots_and_bolts_are_ordinary_shots() -> void:
	var sp := _torch()
	add(sp)
	assert_true(sp.shoot_once(), "fired by hand")
	await idle(8)
	assert_false(_burns(_fired[0]), "its own 0.05 s")
	sp.laser_data = H.make_laser(0.0, 0.0, 0.05)
	sp.laser_data.type = LaserData2D.LASER_BOLT
	_fired.clear()
	sp.shooting_enabled = true
	await idle(60)
	assert_between(_fired.size(), 9, 11, "a bolt per interval")


func test_under_a_turret_it_burns_while_there_is_a_target() -> void:
	var turret := BulletTurret2D.new()
	turret.target_group = &"torch_targets"
	add(turret)
	var target := Node2D.new()
	target.position = Vector2(150, 0)
	target.add_to_group(&"torch_targets")
	add(target)
	var sp := _torch()
	turret.add_child(sp)
	sp.shooting_enabled = true
	await idle(60)
	assert_eq(_fired.size(), 1, "lit at the target")
	assert_true(_burns(_fired[0]), "burning")
	target.remove_from_group(&"torch_targets")
	target.queue_free()
	await idle(30)
	assert_false(_burns(_fired[0]), "nobody there: out")
	var next := Node2D.new()
	next.position = Vector2(150, 0)
	next.add_to_group(&"torch_targets")
	add(next)
	await idle(60)
	assert_eq(_fired.size(), 2, "the next target: lit again")


func test_a_handler_may_do_anything_to_it() -> void:
	var sp := _torch()
	add(sp)
	sp.laser_fired.connect(func(_l: LaserVolley2D, _s: int) -> void:
		if _fired.size() == 1:
			sp.laser_data = H.make_laser(0.0, 0.0, 0.05)
		elif _fired.size() == 2:
			sp.shooting_enabled = false)
	sp.shooting_enabled = true
	await idle(60)
	assert_eq(_fired.size(), 2, "the new data lit its own beam, then it stopped")
	for laser in _fired:
		assert_false(_burns(laser), "nothing burns on")


func test_slow_motion_and_pauses_keep_it() -> void:
	var sp := _torch()
	var laser: LaserVolley2D = await _lit(sp)
	factory.time_scale = 0.0
	await idle(30)
	assert_true(_burns(laser), "frozen, not out")
	factory.time_scale = 1.0
	factory.set_is_factory_processing_bullets(false)
	await idle(30)
	factory.set_is_factory_processing_bullets(true)
	await idle(5)
	assert_true(_burns(laser), "burns on")
	assert_eq(_fired.size(), 1, "the same beam")
