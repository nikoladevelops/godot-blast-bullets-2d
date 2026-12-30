extends BlastTest
## Physics input, facing, gun holds and lives share one hurtbox.


func _player() -> BulletPlayer2D:
	var p := BulletPlayer2D.new()
	p.stays_on_screen = false
	p.speed = 60.0
	p.focus_speed = 30.0
	p.aim = BulletPlayer2D.AIM_MOVEMENT
	p.use_default_keys = false
	add(p)
	return p


func test_strength_focus_and_diagonal() -> void:
	var p := _player()
	Input.action_press(p.action_right, 0.5)
	await idle(4)
	Input.action_release(p.action_right)
	assert_almost_eq(p.position.x, 2.0, 0.001)
	Input.action_press(p.action_right)
	Input.action_press(p.action_down)
	Input.action_press(p.action_focus)
	await idle(6)
	Input.action_release(p.action_focus)
	Input.action_release(p.action_down)
	Input.action_release(p.action_right)
	assert_almost_eq(p.position.distance_to(Vector2(2, 0)), 3.0, 0.001)
	assert_almost_eq(p.rotation, PI / 4, 0.001)
	p.action_up = &"unmapped"
	await idle(3)
	assert_eq(p.get_setup_warnings().size(), 1)


func test_mouse_and_script_motion() -> void:
	var p := _player()
	p.aim = BulletPlayer2D.AIM_MOUSE
	p.move_mode = BulletPlayer2D.MOVE_MOUSE_FOLLOW
	var goal := Vector2(260, 100)
	mouse_to(goal)
	assert_almost_eq(p.get_global_mouse_position(), goal, Vector2(0.01, 0.01))
	await idle(4)
	assert_almost_eq(p.position.distance_to(goal.normalized() * 4.0), 0.0, 0.001)
	assert_almost_eq(p.rotation, goal.angle(), 0.001)
	p.move_mode = BulletPlayer2D.MOVE_NONE
	p.position = Vector2(91, 82)
	await idle(3)
	assert_eq(p.position, Vector2(91, 82))


func test_player_guns_held_toggle_always_and_dead() -> void:
	var p := _player()
	var gun := BulletSpawner2D.new()
	gun.spawn_data = H.make_volley_data(1, 200.0, 2.0)
	gun.spawn_data.collision_mask = 8
	gun.shoot_interval_sec = 0.1
	var masks: Array[int] = []
	gun.volley_fired.connect(func(v, _n): masks.append(v.get_collision_mask()))
	p.add_child(gun)
	await idle(10)
	assert_eq(gun.get_volleys_fired(), 0)
	Input.action_press(p.action_fire)
	await idle(3)
	Input.action_release(p.action_fire)
	await idle(12)
	assert_eq(masks, [1])
	p.fire_mode = BulletPlayer2D.FIRE_TOGGLE
	Input.action_press(p.action_fire)
	await idle(2)
	Input.action_release(p.action_fire)
	await idle(8)
	assert_eq(gun.get_volleys_fired(), 3)
	Input.action_press(p.action_fire)
	await idle(2)
	Input.action_release(p.action_fire)
	await idle(8)
	assert_eq(gun.get_volleys_fired(), 3)
	p.fire_mode = BulletPlayer2D.FIRE_ALWAYS
	await idle(2)
	assert_eq(gun.get_volleys_fired(), 4)
	p.kill()
	await idle(8)
	assert_eq(gun.get_volleys_fired(), 4)


func test_hit_and_respawn_immunity_and_last_life() -> void:
	var p := _player()
	assert_eq(p.collision_layer, 2)
	p.lives = 2
	p.invulnerable_sec = 0.15
	p.respawn_sec = 0.1
	var events := []
	p.life_lost.connect(func(left): events.append(left))
	p.respawned.connect(func(): events.append("back"))
	p.game_over.connect(func(): events.append("over"))
	p.position = Vector2(90, 70)
	assert_eq(p.take_damage(1), 1.0)
	assert_eq(p.take_damage(1), 0.0)
	await idle(10)
	assert_eq(p.take_damage(100), p.max_health - 1.0)
	await idle(4)
	assert_true(p.is_dead())
	await idle(3)
	assert_eq(events, [1, "back"])
	assert_eq(p.position, Vector2.ZERO)
	assert_eq(p.take_damage(100), 0.0)
	assert_eq(p.health, p.max_health)
	await idle(10)
	p.take_damage(100)
	await idle(10)
	assert_true(p.is_dead())
	assert_eq(events, [1, "back", 0, "over"])


func test_nearest_target_and_grazing_without_a_proxy() -> void:
	var p := _player()
	p.add_to_group(&"player")
	p.target_group = &"enemies"
	p.aim = BulletPlayer2D.AIM_NEAREST_TARGET
	var enemy := BulletSpawner2D.new()
	enemy.graze_node_group = &"player"
	enemy.add_to_group(&"enemies")
	enemy.position = Vector2(0, -90)
	enemy.shooting_enabled = false
	add(enemy)
	await idle(2)
	assert_eq(p.get_target(), enemy)
	assert_almost_eq(p.rotation, -PI / 2, 0.001)
	assert_eq(enemy.resolve_graze_targets(), [p])


func test_screen_margin_follows_the_camera() -> void:
	var p := _player()
	p.screen_margin = 17
	p.stays_on_screen = true
	var camera := Camera2D.new()
	camera.position = Vector2(1200, 800)
	camera.zoom = Vector2(2, 2)
	add(camera)
	camera.make_current()
	camera.force_update_scroll()
	p.position = Vector2(-10000, -10000)
	await idle(2)
	assert_almost_eq((p.get_canvas_transform() * p.global_position).distance_to(Vector2(17,17)), 0.0, 0.01)


func test_respawn_clears_only_hostile_bullets_and_keeps_the_death_position() -> void:
	var p := _player()
	p.respawn_place = BulletPlayer2D.RESPAWN_WHERE_IT_DIED
	p.respawn_sec = 0.05
	p.clears_bullets_on_respawn = true
	p.position = Vector2(260, 100)
	var shot := H.make_volley_data(1)
	shot.collision_mask = 1
	var friendly := factory.spawn_volley(shot)
	shot.collision_mask = 2
	factory.spawn_volley(shot)
	p.kill()
	await idle(5)
	assert_eq(p.position, Vector2(260, 100))
	assert_eq(factory.get_active_volleys(), [friendly])


func test_fire_from_an_invulnerable_player_can_hurt_an_actor() -> void:
	var p := _player()
	p.make_invulnerable(1.0)
	p.aim = BulletPlayer2D.AIM_FIXED
	p.fire_mode = BulletPlayer2D.FIRE_ALWAYS
	var a := BulletActor2D.new()
	a.position = Vector2(70, 0)
	add(a)
	var gun := BulletSpawner2D.new()
	gun.spawn_data = H.make_volley_data(1, 300.0)
	gun.spawn_data.collision_shape = H.make_circle_shape()
	gun.shoot_interval_sec = 1.0
	p.add_child(gun)
	await idle(24)
	assert_eq(a.health, a.max_health - 1.0)
	assert_eq(p.health, p.max_health)


func test_a_script_that_ends_the_player_while_it_moves() -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletPlayer2D\nvar how := 0\nfunc _init():\n\tset_notify_local_transform(true)\nfunc _notification(what):\n\tif what == NOTIFICATION_LOCAL_TRANSFORM_CHANGED:\n\t\tif how == 1:\n\t\t\tfree()\n\t\telif how == 2:\n\t\t\tqueue_free()\n\t\telif how == 3:\n\t\t\tget_parent().remove_child(self)\n"
	script.reload()
	for respawn in [false, true]:
		for how in [1, 2, 3]:
			var p := BulletPlayer2D.new()
			p.set_script(script)
			p.stays_on_screen = false
			p.use_default_keys = false
			p.respawn_sec = 0.0
			var back := []
			p.respawned.connect(func(): back.append(1))
			add_child(p)
			await idle(2)
			p.position = Vector2(50, 0)
			p.set("how", how)
			if respawn:
				p.kill()
			else:
				Input.action_press(&"ui_right")
			await idle(3)
			Input.action_release(&"ui_right")
			assert_eq(is_instance_valid(p), how == 3)
			assert_eq(back, [], "it does not come back once it is gone")
			if is_instance_valid(p):
				p.free()


func test_free_the_body_waits_for_the_last_life() -> void:
	var p := _player()
	p.on_death = BulletHurtbox2D.DEATH_FREE_BODY
	p.lives = 2
	p.respawn_sec = 0.05
	var said := []
	p.life_lost.connect(func(left): said.append(left))
	p.respawned.connect(func(): said.append("back"))
	p.game_over.connect(func(): said.append("over"))
	p.kill()
	await idle(2)
	assert_true(is_instance_valid(p) and not p.visible, "with a life left it only hides")
	await idle(4)
	assert_eq([p.visible, p.is_dead(), said], [true, false, [1, "back"]])
	p.kill()
	await idle(2)
	assert_false(is_instance_valid(p), "the last life: the chosen way")
	assert_eq(said, [1, "back", 0, "over"])
