extends BlastTest
## The spawners under a BulletTurret2D: they hold their fire until it points at
## a target, then shoot at once and never repay the wait; what had begun goes
## on; manual shots are refused with a reason; one turret, many guns.


func _gun(turret: Node, interval := 0.5) -> BulletSpawner2D:
	var gun := BulletSpawner2D.new()
	gun.spawn_data = H.make_volley_data(1, 200.0, 30.0)
	gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM
	gun.helper_custom_transforms = [Transform2D.IDENTITY] as Array[Transform2D]
	gun.shoot_interval_sec = interval
	turret.add_child(gun)
	watch_signals(gun)
	return gun


func test_a_gun_waits_for_the_lock_then_fires_at_once_without_a_backlog() -> void:
	var turret := make_turret()
	turret.turn_speed_degrees = 180.0
	var gun := _gun(turret, 0.25)
	await idle(120)
	assert_signal_emit_count(gun, "volley_fired", 0, "nobody there")
	assert_signal_emit_count(gun, "volley_skipped", 0, "waiting is no failed shot")
	var foe := make_foe(Vector2(0, 100))
	for i in 60:
		await idle()
		if turret.is_on_target():
			break
	assert_signal_emit_count(gun, "volley_fired", 1, "in the frame of the lock")
	await idle(14)
	assert_signal_emit_count(gun, "volley_fired", 1, "one shot, not the two seconds it waited")
	await idle(32)
	assert_signal_emit_count(gun, "volley_fired", 4, "its own cadence from there")
	foe.free()
	await idle(60)
	assert_signal_emit_count(gun, "volley_fired", 4)
	assert_true(gun.shooting_enabled, "the turret never touches the switches")


func test_every_gun_waits_whatever_it_fires_and_however_deep_it_is() -> void:
	var turret := make_turret()
	var arm := Node2D.new()
	turret.add_child(arm)
	var gun := _gun(arm)
	var ray := LaserSpawner2D.new()
	ray.laser_data = H.make_laser(0.0, 0.0, 0.1, 0.0)
	ray.shoot_interval_sec = 0.2
	watch_signals(ray)
	turret.add_child(ray)
	assert_eq(turret.get_guns(), [gun, ray])
	await idle(40)
	assert_signal_emit_count(gun, "volley_fired", 0)
	assert_signal_emit_count(ray, "laser_fired", 0)
	make_foe(Vector2(100, 0))
	await idle(10)
	assert_signal_emit_count(gun, "volley_fired", 1)
	assert_signal_emit_count(ray, "laser_fired", 1)


func test_single_shots_and_bursts_are_refused_with_a_reason() -> void:
	var turret := make_turret()
	var gun := _gun(turret)
	gun.shooting_enabled = false
	gun.burst_enabled = true
	await idle(2)
	assert_false(gun.shoot_once())
	assert_false(gun.shoot_once_with({"helper_bullets_amount": 3}))
	gun.begin_burst()
	assert_signal_emit_count(gun, "volley_skipped", 3)
	assert_eq(get_signal_parameters(gun, "volley_skipped"), [&"no_target"])
	assert_true(gun.shoot_from(Transform2D.IDENTITY), "a shot from somewhere else is not the turret's")
	turret.guns_need_target = false
	assert_true(gun.shoot_once())
	turret.guns_need_target = true
	assert_false(gun.shoot_once())
	turret.enabled = false
	assert_true(gun.shoot_once(), "off: it is a plain node")


func test_a_burst_that_began_goes_on_without_the_target() -> void:
	var turret := make_turret()
	var foe := make_foe(Vector2(100, 0))
	var gun := _gun(turret, 5.0)
	gun.burst_enabled = true
	gun.burst_count = 4
	gun.burst_interval_sec = 0.1
	for i in 30:
		await idle()
		if get_signal_emit_count(gun, "volley_fired") > 0:
			break
	foe.free()
	await idle(40)
	assert_signal_emit_count(gun, "volley_fired", 4)
	assert_signal_emit_count(gun, "burst_finished", 1)


func test_a_warned_shot_goes_through() -> void:
	var turret := make_turret()
	var foe := make_foe(Vector2(100, 0))
	var gun := _gun(turret, 5.0)
	gun.telegraph_sec = 0.3
	for i in 30:
		await idle()
		if get_signal_emit_count(gun, "volley_telegraphed") > 0:
			break
	foe.free()
	await idle(25)
	assert_signal_emit_count(gun, "volley_fired", 1)


func test_a_gun_belongs_to_the_nearest_turret_above_it() -> void:
	var outer := make_turret()
	var inner := BulletTurret2D.new()
	inner.guns_need_target = false
	inner.target_group = &"nobody"
	outer.add_child(inner)
	var gun := _gun(inner)
	assert_eq([outer.get_guns().size(), inner.get_guns()], [0, [gun]])
	assert_true(gun.shoot_once())
	inner.remove_child(gun)
	assert_eq(inner.get_guns().size(), 0)
	outer.add_child(gun)
	assert_eq(outer.get_guns(), [gun])
	assert_false(gun.shoot_once())
	outer.remove_child(gun)
	add(gun)
	assert_eq(outer.get_guns().size(), 0)
	assert_true(gun.shoot_once(), "free of any turret")


func test_a_turret_put_above_a_gun_later_takes_it_when_it_enters_the_tree() -> void:
	var turret := BulletTurret2D.new()
	turret.target_group = &"foes"
	var gun := _gun(turret)
	assert_eq(turret.get_guns().size(), 0)
	add(turret)
	assert_eq(turret.get_guns(), [gun])
	await idle(3)
	assert_signal_emit_count(gun, "volley_fired", 0)
	var parent := turret.get_parent()
	parent.remove_child(turret)
	assert_eq(turret.get_guns().size(), 0)
	parent.add_child(turret)
	assert_eq(turret.get_guns(), [gun])


## The shot of the frame leaves along the barrel as it stands after its turn.
func test_shots_leave_along_the_barrel(physics_steps: bool = use_parameters([false, true])) -> void:
	var turret := make_turret()
	turret.turn_speed_degrees = 0.0
	var foe := make_foe(Vector2(100, 0))
	var gun := _gun(turret, 0.05)
	gun.position = Vector2(30, 0)
	gun.process_callback = BulletSpawner2D.PROCESS_PHYSICS if physics_steps else BulletSpawner2D.PROCESS_IDLE
	var off := [0.0]
	gun.volley_fired.connect(func(v: BulletVolley2D, _number: int) -> void:
		var flight := v.get_bullet_velocity(0)
		off[0] = maxf(off[0], absf(flight.angle_to(foe.position - turret.position))))
	for i in 60:
		foe.position = Vector2.from_angle(i * 0.1) * 150.0
		await idle()
	assert_gt(get_signal_emit_count(gun, "volley_fired"), 15)
	assert_almost_eq(off[0], 0.0, 0.001)


func test_the_turret_runs_on_the_time_of_its_guns() -> void:
	make_foe(Vector2(0, 100))
	var turret := make_turret()
	turret.turn_speed_degrees = 60.0
	_gun(turret)
	await idle(2)
	factory.time_scale = 0.0
	var before := turret.rotation
	await idle(10)
	assert_eq(turret.rotation, before, "the bullet world stands still")
	factory.time_scale = 0.5
	await idle(30)
	assert_almost_eq(rad_to_deg(turret.rotation - before), 15.0, 1.1)


func test_missiles_and_lasers_go_for_the_turrets_target() -> void:
	var first := make_foe(Vector2(300, 0))
	make_foe(Vector2(50, 200)) # nearer to the guns than what the turret is told to shoot
	var turret := make_turret()
	turret.focus(first)
	turret.turn_speed_degrees = 0.0
	var gun := _gun(turret, 100.0)
	gun.homing_enabled = true
	gun.homing_smoothing = 0.0
	gun.homing_target_source = BulletSpawner2D.HOMING_SOURCE_TURRET
	gun.homing_retarget_mode = BulletSpawner2D.HOMING_RETARGET_ON_INTERVAL
	gun.homing_retarget_interval_sec = 0.1
	var ray := LaserSpawner2D.new()
	ray.laser_data = H.make_laser(0.0, 0.0, 30.0, 0.0, 2000.0)
	ray.laser_data.aim = LaserData2D.LASER_AIM_LOCK_ON
	ray.laser_target_source = LaserSpawner2D.LASER_TARGET_TURRET
	ray.shoot_interval_sec = 100.0
	turret.add_child(ray)
	assert_eq([gun.get_setup_warnings().size(), ray.get_setup_warnings().size()], [0, 0])
	await idle(5)
	assert_eq(gun.resolve_homing_targets(), [first])
	assert_eq(ray.resolve_laser_targets(), [first])
	var missiles: BulletVolley2D = gun.get_live_volleys()[0]
	var beam: LaserVolley2D = ray.get_live_lasers()[0]
	assert_almost_eq(beam.get_beam_end(0), first.position, Vector2(0.1, 0.1))
	turret.focus(Vector2(-100, -100))
	await idle(12)
	assert_almost_eq(beam.get_beam_end(0), Vector2(-100, -100), Vector2(0.1, 0.1), "a place too")
	assert_almost_eq(missiles.get_bullet_velocity(0).angle(), (Vector2(-100, -100) - missiles.get_bullet_transform(0).origin).angle(), 0.01)
	turret.enabled = false
	await idle(2)
	assert_eq([gun.resolve_homing_targets(), ray.resolve_laser_targets()], [[], []], "nobody, and nothing to complain about")


## Between a target's end and the turret's next frame it is nobody already.
func test_a_target_that_just_died_is_nobody(how: String = use_parameters(["free", "queue_free", "tree"])) -> void:
	var foe := make_foe(Vector2(300, 0))
	var turret := make_turret()
	var gun := _gun(turret, 100.0)
	gun.homing_enabled = true
	gun.homing_target_source = BulletSpawner2D.HOMING_SOURCE_TURRET
	await idle(4)
	match how:
		"free": foe.free()
		"queue_free": foe.queue_free()
		"tree": foe.get_parent().remove_child(foe)
	assert_eq(gun.resolve_homing_targets(), [])
	assert_true(gun.shoot_once(), "flies straight")
	gun.retarget_live_volleys()
	if how == "tree":
		foe.free()


func test_a_turret_source_without_a_turret_says_so() -> void:
	var gun := make_spawner(H.make_volley_data(1, 100.0, 1.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	gun.homing_enabled = true
	gun.homing_target_source = BulletSpawner2D.HOMING_SOURCE_TURRET
	assert_eq(Array(gun.get_setup_warnings()), ["homing_target_source is Turret but the spawner is not under a BulletTurret2D: volleys fly without homing."])
	assert_eq(gun.resolve_homing_targets(), [])
	expect_warning_sequence(["BulletSpawner2D::resolve_homing_targets: homing_target_source is Turret but the spawner is not under a BulletTurret2D, volley flies without homing."])
	var ray := LaserSpawner2D.new()
	ray.shooting_enabled = false
	ray.laser_data = H.make_laser()
	ray.laser_data.aim = LaserData2D.LASER_AIM_TRACK
	ray.laser_target_source = LaserSpawner2D.LASER_TARGET_TURRET
	add(ray)
	assert_eq(Array(ray.get_setup_warnings()), ["laser_target_source is Turret but the spawner is not under a BulletTurret2D: the lasers have no target."])


## Turrets that switch between moving targets, against real hitboxes: every
## single shot hits the target it was meant for (they pass through the others).
func test_every_shot_of_a_battery_hits_what_it_was_aimed_at() -> void:
	seed(11)
	var open := {} # [volley, its life] -> target
	var shots := [0]
	var foes: Array[Area2D] = []
	for i in 6:
		var foe := make_area(Vector2(randf_range(-300, 300), randf_range(-200, 200)))
		foe.collision_layer = 8 # what H.make_volley_data hits
		foe.add_to_group(&"foes")
		foes.append(foe)
	var guns: Array[BulletSpawner2D] = []
	for i in 4:
		var turret := make_turret(Vector2(-450 + i * 300, 350))
		turret.pick = BulletTurret2D.PICK_RANDOM
		turret.keep_target = false
		turret.search_interval_sec = 0.4
		turret.lead_target = true
		turret.turn_speed_degrees = 720.0
		turret.fire_angle_degrees = 0.5
		var gun := _gun(turret, 0.2)
		gun.position.x = 20.0
		gun.spawn_data = H.make_volley_data(1, 600.0, 4.0)
		gun.spawn_data.bullet_max_collision_count = 0
		gun.volley_fired.connect(func(v: BulletVolley2D, _number: int) -> void:
			shots[0] += 1
			open[[v, v.get_life_id()]] = turret.get_target())
		gun.area_entered.connect(func(area: Object, v: BulletVolley2D, _i: int) -> void:
			if open.get([v, v.get_life_id()]) == area:
				open.erase([v, v.get_life_id()]))
		guns.append(gun)
	for i in 700:
		if i == 400:
			for gun in guns:
				gun.shooting_enabled = false
		for k in foes.size():
			foes[k].position += Vector2.from_angle(k * 1.1) * (k * 30.0) / 60.0
		await physics(1)
	assert_gt(shots[0], 60)
	assert_eq(open.size(), 0, "of %d shots" % shots[0])
