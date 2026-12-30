extends BlastTest
## State holds compose with turret holds. Only committed shots count.


func _gun(parent: Node) -> BulletSpawner2D:
	var g := BulletSpawner2D.new()
	g.spawn_data = H.make_volley_data(1, 200.0, 3.0)
	g.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FAN
	g.helper_bullets_amount = 1
	g.shoot_interval_sec = 0.5
	parent.add_child(g)
	return g


func test_switch_releases_one_due_shot_and_counts_only_its_guns() -> void:
	var a := BulletActor2D.new()
	var first := ActorState2D.new()
	var second := ActorState2D.new()
	first.name = "Bullet"
	second.name = "Laser"
	a.add_child(first)
	a.add_child(second)
	var always := _gun(a)
	var bullet := _gun(first)
	var ray := LaserSpawner2D.new()
	ray.laser_data = H.make_laser(0.0, 0.0, 0.2, 0.0)
	ray.shoot_interval_sec = 0.5
	second.add_child(ray)
	add(a)
	await idle(75)
	assert_eq([always.get_volleys_fired(), bullet.get_volleys_fired(), ray.get_volleys_fired()], [3, 3, 0])
	second.ends_after_shots = 1
	a.change_state(&"Laser")
	await idle(3)
	assert_eq(ray.get_volleys_fired(), 1)
	assert_eq(a.get_state(), &"Bullet")
	assert_eq(bullet.get_volleys_fired(), 3)
	await idle(16)
	assert_eq(bullet.get_volleys_fired(), 4)
	assert_eq(always.get_volleys_fired(), 4)


func test_turret_and_dash_windup_both_hold() -> void:
	var a := BulletActor2D.new()
	var s := ActorState2D.new()
	s.move = ActorState2D.MOVE_DASH
	s.windup_sec = 0.2
	a.add_child(s)
	var turret := BulletTurret2D.new()
	turret.target_group = &"absent"
	s.add_child(turret)
	var gun := _gun(turret)
	add(a)
	await idle(3)
	turret.guns_need_target = false
	await idle(5)
	assert_eq(gun.get_volleys_fired(), 0)
	turret.guns_need_target = true
	await idle(15)
	assert_eq(gun.get_volleys_fired(), 0)
	turret.guns_need_target = false
	await idle(2)
	assert_eq(gun.get_volleys_fired(), 1)
	a.on_death = BulletHurtbox2D.DEATH_NOTHING
	a.kill()
	await idle(40)
	assert_eq(gun.get_volleys_fired(), 1)


func test_shot_limit_holds_other_guns_in_the_same_tick() -> void:
	var a := BulletActor2D.new()
	var first := ActorState2D.new()
	first.ends_after_shots = 1
	a.add_child(first)
	var second := ActorState2D.new()
	second.name = "Rest"
	a.add_child(second)
	var left := _gun(first)
	var right := _gun(first)
	add(a)
	await idle(4)
	assert_eq(left.get_volleys_fired() + right.get_volleys_fired(), 1)
	assert_eq(a.get_state(), &"Rest")


func test_gun_mask_is_for_one_life_even_when_reused() -> void:
	var a := BulletActor2D.new()
	var gun := _gun(a)
	gun.spawn_data.collision_mask = 8
	var shots: Array[BulletVolley2D] = []
	gun.volley_fired.connect(func(v, _n): shots.append(v))
	add(a)
	assert_true(gun.shoot_once())
	assert_eq(shots[0].get_collision_mask(), 2)
	assert_eq(gun.spawn_data.collision_mask, 8)
	shots[0].set_collision_mask(4)
	assert_eq(shots[0].get_collision_mask(), 4)
	factory.clear_active_bullets()
	a.set("guns_hit_layers", 0)
	assert_true(gun.shoot_once())
	assert_same(shots[1], shots[0])
	assert_eq(shots[1].get_collision_mask(), 8)


func test_state_clock_only_scales_its_own_guns() -> void:
	var a := BulletActor2D.new()
	var s := ActorState2D.new()
	a.add_child(s)
	s.guns_time_scale = 0.0
	var normal := _gun(a)
	var held := _gun(s)
	add(a)
	await idle(40)
	assert_eq(normal.get_volleys_fired(), 2)
	assert_eq(held.get_volleys_fired(), 0)
	s.guns_time_scale = 2.0
	await idle(20)
	assert_eq(held.get_volleys_fired(), 2)


func test_turret_source_uses_actor_only_without_a_turret() -> void:
	var prey := Node2D.new()
	prey.position = Vector2(0, 100)
	prey.add_to_group(&"prey")
	add(prey)
	var a := BulletActor2D.new()
	a.target_group = &"prey"
	var gun := _gun(a)
	gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
	gun.homing_enabled = true
	gun.homing_target_source = BulletSpawner2D.HOMING_SOURCE_TURRET
	var ray := LaserSpawner2D.new()
	ray.laser_data = H.make_laser(0.0, 0.0, 0.2, 0.0)
	ray.laser_data.aim = LaserData2D.LASER_AIM_TRACK
	ray.laser_target_source = LaserSpawner2D.LASER_TARGET_TURRET
	a.add_child(ray)
	add(a)
	await idle(3)
	assert_eq(gun.resolve_aimed_target(), prey)
	assert_eq(gun.resolve_homing_targets(), [prey])
	assert_eq(ray.resolve_laser_targets(), [prey])
	var turret := BulletTurret2D.new()
	turret.target_group = &"absent"
	a.add_child(turret)
	gun.reparent(turret)
	ray.reparent(turret)
	assert_null(gun.resolve_aimed_target())
	assert_eq(gun.resolve_homing_targets(), [])
	assert_eq(ray.resolve_laser_targets(), [])


func test_child_data_and_delayed_fragments_follow_the_live_mask() -> void:
	var a := BulletActor2D.new()
	var gun := _gun(a)
	gun.shooting_enabled = false
	var stage := BulletSplitStage2D.new()
	stage.count = 2
	stage.split_on_lifetime_over = true
	stage.child_data = H.make_volley_data(1)
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	gun.split_enabled = true
	gun.split_data = chain
	gun.spawn_data.max_life_time = 0.01
	add(a)
	assert_true(gun.shoot_once())
	a.guns_hit_layers = 4
	await idle(4)
	assert_eq(gun.get_live_volleys().size(), 1)
	assert_eq(gun.get_live_volleys()[0].get_collision_mask(), 2)
	assert_eq(stage.child_data.collision_mask, 8)
	factory.clear_active_bullets()
	gun.split_enabled = false
	var e := BulletExplosion2D.new()
	e.collision_mask = 32
	e.fragments = stage.child_data
	e.fragment_count = 3
	e.damage_delay_sec = 0.04
	gun.spawn_data.explosion = e
	assert_true(gun.shoot_once())
	var shot: BulletVolley2D = gun.get_live_volleys()[0]
	shot.set_collision_mask(16)
	assert_true(shot.explode_bullet(0))
	await idle(5)
	assert_eq(gun.get_live_volleys().size(), 1)
	assert_eq(gun.get_live_volleys()[0].get_collision_mask(), 16)
	assert_eq(e.collision_mask, 32)
	assert_eq(e.fragments.collision_mask, 8)


func test_laser_chain_uses_the_shot_mask_for_every_jump() -> void:
	var a := BulletActor2D.new()
	var ray := LaserSpawner2D.new()
	ray.shooting_enabled = false
	ray.laser_data = H.make_laser(0.0, 0.0, 0.4, 0.0, 400.0)
	ray.laser_data.collision_mask = 8
	ray.laser_data.chain_jumps = 1
	ray.laser_data.chain_range = 100.0
	a.add_child(ray)
	add(a)
	var first := make_area(Vector2(100, 0), Vector2(10, 10))
	var next := make_area(Vector2(100, 60), Vector2(10, 10))
	var wrong := make_area(Vector2(100, 30), Vector2(10, 10))
	first.collision_layer = 2
	next.collision_layer = 2
	wrong.collision_layer = 8
	await idle(2)
	assert_true(ray.shoot_once())
	a.guns_hit_layers = 8
	await idle(2)
	var laser: LaserVolley2D = factory.get_active_lasers()[0]
	assert_eq(laser.get_hit_order(0, first), 0)
	assert_eq(laser.get_hit_order(0, next), 1)
	assert_eq(laser.get_hit_order(0, wrong), -1)
	assert_eq(ray.laser_data.collision_mask, 8)


func test_character_and_child_guns_count_each_matching_mask_once() -> void:
	var a := BulletActor2D.new()
	a.collision_layer = 5
	a.guns_hit_layers = 2
	var state := ActorState2D.new()
	state.guns_time_scale = 2.0
	a.add_child(state)
	var gun := _gun(state)
	var laser := LaserSpawner2D.new()
	laser.shooting_enabled = false
	a.add_child(laser)
	add(a)
	assert_true(a.has_method("set_time_scale"))
	a.set("time_scale", 0.5)
	factory.time_scale = 0.5
	factory.set_time_scale_for_mask(3, 0.5)
	factory.set_time_scale_for_mask(4, 0.5)
	factory.set_time_scale_for_mask(2, 0.5)
	await idle(6)
	assert_almost_eq(a.get_state_time(), 0.00625, 0.00001)
	assert_eq(gun.get_process_time_scale(), 0.0625)
	assert_eq(laser.get_process_time_scale(), 0.03125)
	a.collision_layer = 8
	assert_eq(gun.get_process_time_scale(), 0.125)
	a.set("time_scale", 0.0)
	assert_eq(gun.get_process_time_scale(), 0.0)
	var before := a.get_state_time()
	await idle(3)
	assert_eq(a.get_state_time(), before)


func test_hurtbox_time_scales_status_and_gun_even_when_its_body_is_its_parent() -> void:
	var body := add(Node2D.new())
	var h := BulletHurtbox2D.new()
	h.collision_layer = 8
	body.add_child(h)
	var gun := _gun(h)
	gun.spawn_data.collision_mask = 0
	var status := BulletStatus2D.new()
	status.status_name = &"local"
	status.duration_sec = 2
	h.add_status(status)
	h.set("time_scale", 0.5)
	factory.set_time_scale_for_mask(8, 0.0)
	await idle(6)
	assert_eq(h.get_status_time_left(&"local"), 2.0)
	assert_eq(gun.get_volleys_fired(), 0)
	factory.clear_time_scales_for_masks()
	await idle(6)
	assert_almost_eq(h.get_status_time_left(&"local"), 1.95, 0.00001)
	assert_eq(gun.get_process_time_scale(), 0.5)
	assert_eq(gun.get_volleys_fired(), 1)


func test_local_time_rejects_bad_scales_and_keeps_the_clock() -> void:
	var a := BulletActor2D.new()
	add(a)
	assert_eq(a.get("time_scale"), 1.0)
	a.set("time_scale", 0.25)
	for bad in [-1.0, NAN, INF, -INF]:
		a.set("time_scale", bad)
		assert_eq(a.get("time_scale"), 0.25)
	expect_errors_containing("BulletHurtbox2D: time_scale must be a finite number >= 0, keeping the old value.", 4)


func test_local_freeze_holds_patrol_frames_and_state_time() -> void:
	var a := BulletActor2D.new()
	var frames := SpriteFrames.new()
	frames.add_frame(&"default", H.make_texture(16))
	frames.add_frame(&"default", H.make_texture(32))
	frames.set_animation_speed(&"default", 10)
	a.sprite_frames = frames
	var state := ActorState2D.new()
	state.move = ActorState2D.MOVE_PATROL
	state.points = PackedVector2Array([Vector2(500, 0)])
	a.add_child(state)
	add(a)
	a.set("time_scale", 0.5)
	await idle(4)
	a.set("time_scale", 0.0)
	await idle(8)
	assert_almost_eq(a.position.x, 4.0, 0.001)
	assert_almost_eq(a.get_state_time(), 2.0 / 60, 0.00001)
	assert_eq(a.debug_get_frame().get_width(), 16)
	a.set("time_scale", 1.0)
	await idle(5)
	assert_eq(a.debug_get_frame().get_width(), 32)
