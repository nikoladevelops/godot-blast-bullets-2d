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
