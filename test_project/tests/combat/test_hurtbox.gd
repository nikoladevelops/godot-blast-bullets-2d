extends BlastTest
## BulletHurtbox2D: health and its signals, what makes it invulnerable, how it
## heals, what happens to its body when it dies, coming back, hurting by touch,
## its round hitbox, whom it paints.


func _hurtbox(at := Vector2.ZERO, health := 10.0) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.max_health = health
	h.position = at
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	add(h)
	return h


func test_health_and_its_signals() -> void:
	var h := _hurtbox()
	watch_signals(h)
	assert_eq(h.health, 10.0, "full")
	assert_eq(h.take_damage(3.0, self), 3.0, "took it")
	assert_signal_emitted_with_parameters(h, "damaged", [3.0, self])
	assert_signal_emitted_with_parameters(h, "health_changed", [7.0, 10.0])
	assert_eq(h.heal(1.0), 1.0, "healed")
	assert_eq(h.heal(100.0), 2.0, "no more than fits")
	assert_eq(h.take_damage(25.0, self), 10.0, "only what was left")
	assert_true(h.is_dead(), "dead")
	assert_signal_emitted_with_parameters(h, "died", [self])
	assert_eq(h.take_damage(1.0), 0.0, "the dead feel nothing")
	assert_eq(h.heal(1.0), 0.0, "nor does it help them")
	assert_signal_emit_count(h, "died", 1)


func test_refused_numbers() -> void:
	var h := _hurtbox()
	assert_eq(h.take_damage(NAN), 0.0)
	expect_error("BulletHurtbox2D.take_damage: amount must be a finite number >= 0, nothing changed.")
	assert_eq(h.heal(-1.0), 0.0)
	expect_error("BulletHurtbox2D.heal: amount must be a finite number >= 0, nothing changed.")
	h.max_health = 0.0
	expect_error("BulletHurtbox2D: max_health must be a finite number > 0, keeping the old value.")
	h.health = INF
	expect_error("BulletHurtbox2D: health must be a finite number, keeping the old value.")
	assert_eq([h.health, h.max_health], [10.0, 10.0], "as before")


func test_a_new_maximum_keeps_a_full_one_full() -> void:
	var h := _hurtbox()
	h.max_health = 50.0
	assert_eq(h.health, 50.0, "still full")
	h.take_damage(20.0)
	h.max_health = 20.0
	assert_eq(h.health, 20.0, "never above it")


func test_a_new_maximum_tells_the_health_bar() -> void:
	var h := _hurtbox(Vector2.ZERO, 100.0)
	watch_signals(h)
	h.max_health = 200.0
	assert_signal_emitted_with_parameters(h, "health_changed", [200.0, 200.0])
	h.max_health = 50.0
	assert_signal_emitted_with_parameters(h, "health_changed", [50.0, 50.0])
	h.take_damage(20.0)
	assert_signal_emit_count(h, "health_changed", 3)
	h.max_health = 40.0
	assert_signal_emitted_with_parameters(h, "health_changed", [30.0, 40.0]) # a bar shows both numbers
	h.max_health = 40.0
	assert_signal_emit_count(h, "health_changed", 4, "nothing new")


func test_invulnerable_after_a_hit() -> void:
	var h := _hurtbox()
	h.invulnerable_sec = 0.5
	h.take_damage(1.0)
	assert_true(h.is_invulnerable(), "for a while")
	assert_eq(h.take_damage(5.0), 0.0, "nothing gets through")
	await idle(31)
	assert_false(h.is_invulnerable(), "over")
	assert_eq(h.take_damage(1.0), 1.0, "hit again")
	h.make_invulnerable(0.0)
	h.make_invulnerable(-1.0)
	expect_error("BulletHurtbox2D.make_invulnerable: duration_sec must be a finite number >= 0, nothing changed.")


func test_regeneration_waits_for_quiet() -> void:
	var h := _hurtbox(Vector2.ZERO, 100.0)
	h.regeneration_per_sec = 10.0
	h.regeneration_delay_sec = 1.0
	h.take_damage(50.0)
	await idle(55)
	assert_eq(h.health, 50.0, "not yet")
	await idle(66)
	assert_almost_eq(h.health, 60.0, 0.5, "a second of it")


func test_what_becomes_of_the_body() -> void:
	for how: int in [BulletHurtbox2D.DEATH_NOTHING, BulletHurtbox2D.DEATH_FREE_BODY, BulletHurtbox2D.DEATH_HIDE_BODY]:
		var body := Node2D.new()
		add_child(body)
		var h := BulletHurtbox2D.new()
		h.on_death = how
		body.add_child(h)
		await idle(1)
		assert_same(h.get_body(), body, "its parent")
		h.kill()
		if how != BulletHurtbox2D.DEATH_FREE_BODY:
			await idle(1)
			assert_eq(body.visible, how == BulletHurtbox2D.DEATH_NOTHING, "seen or not")
			assert_false(h.monitorable, "bullets fly through it")
			h.revive()
			await idle(1)
			assert_true(body.visible and h.monitorable and h.health == 10.0, "all of it back")
			body.free()
		else:
			assert_true(body.is_queued_for_deletion(), "gone")
			await idle(1)


func test_dying_and_coming_back_in_one_frame_leaves_it_as_it_was() -> void:
	var h := _hurtbox()
	for i in 3:
		h.kill()
		h.revive()
	h.kill()
	await idle(1)
	assert_false(h.monitorable, "dead in the end")
	h.revive()
	h.kill()
	h.revive(4.0)
	await idle(1)
	assert_true(h.monitorable, "alive in the end")
	assert_eq(h.health, 4.0, "with what it was given")
	h.monitorable = false # the game's own choice
	h.kill()
	await idle(1)
	h.revive()
	await idle(1)
	assert_false(h.monitorable, "which stays")


func test_a_copy_of_a_dead_one_can_be_hit() -> void:
	for on: bool in [true, false]:
		var h := _hurtbox()
		h.monitorable = on
		await idle(1)
		h.kill()
		await idle(2)
		assert_false(h.monitorable, "bullets fly through the dead")
		var scene := PackedScene.new()
		scene.pack(h)
		for copy: BulletHurtbox2D in [h.duplicate(), scene.instantiate()]:
			add(copy)
			await idle(2)
			assert_false(copy.is_dead(), "alive")
			assert_eq(copy.monitorable, on, "as before its original died")
			assert_eq(copy.get_meta_list().size(), 0, "nothing stays behind")
		h.revive()
		await idle(2)
		assert_eq([h.monitorable, h.get_meta_list().size()], [on, 0], "so is the revived one")


func test_a_handler_may_save_it() -> void:
	var h := _hurtbox()
	h.health_changed.connect(func(health: float, _most: float) -> void:
		if health <= 0.0:
			h.health = 5.0)
	watch_signals(h)
	h.take_damage(100.0)
	assert_false(h.is_dead(), "a last-second heal")
	assert_eq(h.health, 5.0)
	assert_signal_emit_count(h, "died", 0)


func test_its_round_hitbox_gives_way_to_shapes_of_its_own() -> void:
	var h := _hurtbox()
	assert_eq(h.debug_get_preview().radius, 16.0, "round")
	assert_eq(h.get_shape_owners().size(), 1, "one shape")
	var shape := CollisionShape2D.new()
	shape.shape = H.make_circle_shape(5.0)
	h.add_child(shape)
	await idle(1)
	assert_eq(h.debug_get_preview().radius, 0.0, "the child's instead")
	assert_eq(h.get_shape_owners().size(), 1, "one shape")
	shape.free()
	await idle(1)
	assert_eq(h.debug_get_preview().radius, 16.0, "round again")
	h.hit_radius = 0.0
	assert_has(Array(h.get_setup_warnings()), "hit_radius is 0 and there is no CollisionShape2D below: nothing can hit it.")


func test_it_hurts_by_touching() -> void:
	var foe := _hurtbox()
	foe.collision_layer = 0
	foe.collision_mask = 1
	foe.touch_damage = 2.0
	foe.touch_interval_sec = 0.5
	var poison := BulletStatus2D.create_preset(BulletStatus2D.PRESET_CHILLED)
	foe.touch_statuses = [poison]
	var hero := _hurtbox(Vector2(20, 0))
	var away := _hurtbox(Vector2(200, 0))
	watch_signals(foe)
	await idle(20)
	assert_eq(hero.health, 8.0, "once")
	assert_true(hero.has_status(poison.status_name), "and chilled")
	assert_eq(away.health, 10.0, "out of reach")
	assert_signal_emitted_with_parameters(foe, "touched", [hero])
	await idle(30)
	assert_eq(hero.health, 6.0, "again after the interval")
	hero.position.x = 500.0
	await idle(60)
	assert_eq(hero.health, 6.0, "it got away")
	assert_eq(foe.health, 10.0, "nobody hurts the foe")


func test_touched_without_damage_tells_and_does_nothing() -> void:
	var gem := _hurtbox()
	gem.collision_layer = 0
	gem.collision_mask = 1
	gem.touch_interval_sec = 0.5
	var hero := _hurtbox(Vector2(20, 0))
	hero.invulnerable_sec = 1.0
	hero.hit_filter = func(_damage: float, _source: Object) -> bool:
		fail_test("nobody is hit")
		return true
	watch_signals(hero)
	await idle(20)
	var seen: Array[BulletHurtbox2D] = []
	var listen := func(other: BulletHurtbox2D) -> void: seen.append(other)
	gem.touched.connect(listen)
	await idle(2)
	assert_eq(seen.size(), 0, "only for who asks")
	gem.touched_without_damage = true # while they touch already
	await idle(1)
	assert_eq(seen, [hero] as Array[BulletHurtbox2D], "at once")
	await idle(31)
	assert_eq(seen.size(), 2, "again after touch_interval_sec")
	assert_eq([hero.health, hero.is_invulnerable()], [10.0, false], "nothing happened to it")
	assert_signal_not_emitted(hero, "damaged")
	assert_signal_not_emitted(hero, "blocked")
	gem.touched_without_damage = false
	await idle(40)
	assert_eq(seen.size(), 2, "off")
	gem.touched_without_damage = true
	await idle(1)
	assert_eq(seen.size(), 3, "on again: who is there now")
	assert_does_not_have(Array(gem.get_setup_warnings()), "touched_without_damage is on, but monitoring is off: it notices nobody.")
	gem.monitoring = false
	assert_has(Array(gem.get_setup_warnings()), "touched_without_damage is on, but monitoring is off: it notices nobody.")
	gem.collision_mask = 0
	assert_has(Array(gem.get_setup_warnings()), "touched_without_damage is on, but collision_mask is empty: choose the layers of whom it notices.")
	await idle(40)
	assert_eq(seen.size(), 3, "monitoring off notices nobody")


func test_a_touched_handler_without_damage_may_free_anybody() -> void:
	var gem := _hurtbox()
	gem.collision_layer = 0
	gem.collision_mask = 1
	for i in 3:
		_hurtbox(Vector2(20, 0))
	gem.touched_without_damage = true
	var told := [0]
	gem.touched.connect(func(other: BulletHurtbox2D) -> void:
		told[0] += 1
		other.free()
		gem.queue_free())
	await idle(5)
	assert_false(is_instance_valid(gem))
	assert_eq(told, [1], "it says nothing more once it goes")
	expect_no_errors()


func test_a_flash_and_statuses_are_painted_on_the_body_only() -> void:
	var body := Node2D.new()
	add(body)
	var picture := Sprite2D.new()
	picture.texture = H.make_texture(16)
	body.add_child(picture)
	var h := BulletHurtbox2D.new()
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	body.add_child(h)
	await idle(2)
	assert_null(picture.material, "plain")
	h.take_damage(1.0)
	await idle(1)
	assert_true(picture.material is ShaderMaterial, "it flashes")
	assert_eq(h.debug_get_painted_count(), 1, "one picture")
	await idle(12)
	assert_null(picture.material, "and is done")
	h.add_status(BulletStatus2D.create_preset(BulletStatus2D.PRESET_PETRIFIED))
	await idle(2)
	assert_true(picture.material is ShaderMaterial, "stone")
	h.free()
	assert_null(picture.material, "it leaves nothing behind")


func test_the_health_bar() -> void:
	var h := _hurtbox()
	h.health_bar_enabled = true
	await idle(2)
	assert_false(h.debug_get_health_bar().drawn, "full: not shown")
	h.take_damage(4.0)
	await idle(2)
	assert_true(h.debug_get_health_bar().drawn, "hurt: shown")
	assert_almost_eq(h.debug_get_health_bar().full, 0.6, 0.001)
	h.kill()
	await idle(2)
	assert_false(h.debug_get_health_bar().drawn, "dead: gone")


func test_start_statuses_and_a_body_of_another_name() -> void:
	var root := Node2D.new()
	add(root)
	var picture := Sprite2D.new()
	picture.name = "Picture"
	picture.texture = H.make_texture(8)
	root.add_child(picture)
	var h := BulletHurtbox2D.new()
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	h.body_path = NodePath("../Picture")
	h.start_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_SHIELDED)]
	root.add_child(h)
	await idle(2)
	assert_same(h.get_body(), picture, "named")
	assert_eq(h.get_statuses().size(), 1, "from the start")
	assert_true(picture.material is ShaderMaterial, "seen")


func test_setup_warnings() -> void:
	var h := _hurtbox()
	assert_eq(Array(h.get_setup_warnings()), [], "ready to use as it is")
	h.touch_damage = 1.0
	assert_eq(Array(h.get_setup_warnings()), ["touch_damage is set, but collision_mask is empty: choose the layers of whom it hurts by touching."])
	h.collision_mask = 2
	h.monitoring = false
	h.collision_layer = 0
	assert_eq(Array(h.get_setup_warnings()), ["touch_damage is set, but monitoring is off: it notices nobody.", "collision_layer is empty: no bullet can hit it."])


func test_a_revived_one_gets_its_start_statuses_again() -> void:
	var h := _hurtbox()
	h.start_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_SHIELDED)]
	await idle(2)
	assert_eq(h.get_statuses().size(), 1, "from the start")
	h.revive() # it lives: nothing to give again
	h.clear_statuses()
	await idle(2)
	assert_eq(h.get_statuses().size(), 0, "it was never dead")
	h.kill()
	await idle(2)
	assert_eq(h.get_statuses().size(), 0, "the dead have none")
	h.revive()
	await idle(2)
	assert_eq(h.get_statuses().size(), 1, "a new life")


## Hide the Body: whoever is not seen does not shoot.
func test_a_hidden_body_holds_its_guns() -> void:
	for how: int in [BulletHurtbox2D.DEATH_HIDE_BODY, BulletHurtbox2D.DEATH_NOTHING]:
		var body := Node2D.new()
		add(body)
		var h := BulletHurtbox2D.new()
		h.on_death = how
		body.add_child(h)
		var gun := make_spawner(H.make_volley_data(1, 100.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
		gun.shoot_interval_sec = 0.1
		gun.shooting_enabled = true
		gun.reparent(body)
		var shots := [0]
		gun.volley_fired.connect(func(_v: BulletVolley2D, _n: int) -> void: shots[0] += 1)
		await idle(30)
		assert_gt(shots[0], 2, "it shoots")
		h.kill()
		shots[0] = 0
		await idle(60)
		if how == BulletHurtbox2D.DEATH_NOTHING:
			assert_gt(shots[0], 4, "a corpse that is seen is the game's business")
			body.queue_free()
			continue
		assert_eq(shots[0], 0, "not while hidden")
		var late := make_spawner(H.make_volley_data(1, 100.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
		late.shoot_interval_sec = 0.1
		late.reparent(body)
		late.volley_fired.connect(func(_v: BulletVolley2D, _n: int) -> void: shots[0] += 1)
		await idle(1)
		late.shooting_enabled = true
		await idle(20)
		assert_eq(shots[0], 0, "nor one that comes later")
		late.free()
		remove_child(body)
		add_child(body)
		await idle(30)
		assert_eq(shots[0], 0, "nor after it was away")
		h.revive()
		await idle(2)
		assert_between(shots[0], 0, 1, "no burst for the lost time")
		await idle(30)
		assert_between(shots[0], 4, 6, "as before")
		body.queue_free()


func test_a_body_on_the_same_layer_is_warned_about() -> void:
	var text := "Enemy is on a collision layer of this hurtbox: it takes the bullets away before they hurt. Give Enemy other layers (its collision_layer)."
	for body: CollisionObject2D in [CharacterBody2D.new(), Area2D.new(), BulletHurtbox2D.new()]:
		body.name = "Enemy"
		var h := BulletHurtbox2D.new()
		body.add_child(h)
		add(body)
		assert_eq(text in h.get_setup_warnings(), not body is BulletHurtbox2D, body.get_class())
		body.collision_layer = 2
		assert_false(text in h.get_setup_warnings(), "layers of its own")
		body.collision_layer = 3
		assert_eq(text in h.get_setup_warnings(), not body is BulletHurtbox2D, "one in common")
		h.collision_layer = 4
		assert_false(text in h.get_setup_warnings())
		body.name = "Done"


func test_a_death_explosion_that_hurts_nobody_is_warned_about() -> void:
	var text := "death_explosion hurts nobody: choose whom it hits, in its own collision_mask or in the one of this hurtbox."
	var h := _hurtbox()
	assert_false(text in h.get_setup_warnings(), "none")
	h.death_explosion = BulletExplosion2D.new()
	assert_false(text in h.get_setup_warnings(), "only a picture")
	h.death_explosion.damage = 5.0
	assert_true(text in h.get_setup_warnings())
	h.collision_mask = 1
	assert_false(text in h.get_setup_warnings(), "the mask of the hurtbox")
	h.collision_mask = 0
	h.death_explosion.collision_mask = 1
	assert_false(text in h.get_setup_warnings(), "one of its own")
	h.death_explosion.collision_mask = 0
	h.death_explosion.damage = 0.0
	h.death_explosion.statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)]
	assert_true(text in h.get_setup_warnings(), "statuses need somebody too")
	h.death_explosion.bullet_response = BulletExplosion2D.BULLETS_GET_STATUSES
	assert_false(text in h.get_setup_warnings(), "bullets are somebody")


func test_removed_during_hide_still_holds_guns_when_back() -> void:
	var body := add(Node2D.new()) as Node2D
	var box := BulletHurtbox2D.new()
	box.on_death = BulletHurtbox2D.DEATH_HIDE_BODY
	body.add_child(box)
	var gun := make_spawner(H.make_volley_data(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	gun.reparent(body)
	await idle(1)
	body.visibility_changed.connect(func(): body.remove_child(box), CONNECT_ONE_SHOT)
	box.kill()
	assert_false(box.is_inside_tree())
	body.add_child(box)
	await idle(2)
	assert_false(body.visible)
	assert_eq(gun.get_process_time_scale(), 0.0, "still hidden after re-entering")
	box.on_death = BulletHurtbox2D.DEATH_NOTHING
	box.revive()
	assert_true(body.visible)
	assert_eq(gun.get_process_time_scale(), 1.0)


func test_revive_during_hide_releases_the_guns_and_restores_visibility() -> void:
	var body := add(Node2D.new()) as Node2D
	var box := BulletHurtbox2D.new()
	box.on_death = BulletHurtbox2D.DEATH_HIDE_BODY
	body.add_child(box)
	var gun := make_spawner(H.make_volley_data(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	gun.reparent(body)
	await idle(1)
	body.visibility_changed.connect(func():
		if not body.visible:
			box.on_death = BulletHurtbox2D.DEATH_NOTHING
			box.revive())
	box.kill()
	await idle(2)
	assert_true(body.visible)
	assert_false(box.is_dead())
	assert_eq(gun.get_process_time_scale(), 1.0)


func test_touch_never_repays_missed_hits_after_a_long_tick() -> void:
	var foe := _hurtbox()
	foe.collision_layer = 0
	foe.collision_mask = 1
	foe.touch_damage = 1.0
	foe.touch_interval_sec = 0.1
	var hero := _hurtbox(Vector2(20, 0))
	for i in 10:
		await idle(1)
		if hero.health < 10:
			break
	assert_eq(hero.health, 9.0)
	foe.time_scale = 15.0 # 0.25 s crosses two deadlines
	await idle(1)
	foe.time_scale = 1.0
	assert_eq(hero.health, 8.0)
	await idle(2)
	assert_eq(hero.health, 8.0, "no queued hit")
	await idle(1)
	assert_eq(hero.health, 7.0, "next due at 0.3 s")


func test_frozen_hurtbox_keeps_health_bar_and_status_paint_fresh() -> void:
	var body := Node2D.new()
	add(body)
	var picture := Sprite2D.new()
	picture.texture = H.make_texture(16)
	body.add_child(picture)
	var h := BulletHurtbox2D.new()
	h.max_health = 10.0
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	h.health_bar_enabled = true
	h.health_bar_when_full = true
	h.time_scale = 0.0
	body.add_child(h)
	await idle(2)
	assert_true(h.debug_get_health_bar().drawn, "bar still draws at time_scale 0")
	assert_almost_eq(h.debug_get_health_bar().full, 1.0, 0.001)
	var burn := BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)
	h.add_status(burn, 2.0)
	h.take_damage(4.0)
	await idle(5)
	assert_true(h.debug_get_health_bar().drawn, "bar stays drawn after damage")
	assert_almost_eq(h.debug_get_health_bar().full, 0.6, 0.001, "bar reflects damage at time_scale 0")
	assert_eq(h.debug_get_painted_count(), 1, "status paint applies at time_scale 0")
	assert_almost_eq(h.get_status_time_left(burn.status_name), 2.0, 0.001, "status clock stays frozen")
	assert_almost_eq(h.health, 6.0, 0.001, "DoT stays frozen")
	h.kill()
	assert_false(h.debug_get_health_bar().drawn, "killing a frozen hurtbox drops its bar")
	await idle(2)
	assert_false(h.debug_get_health_bar().drawn, "bar stays dropped while dead and frozen")


func test_heal_reports_only_what_it_restored_before_handlers() -> void:
	var h := _hurtbox()
	h.take_damage(2.0)
	h.health_changed.connect(func(_now: float, _maximum: float) -> void: h.take_damage(5.0), CONNECT_ONE_SHOT)
	assert_eq(h.heal(7.0), 2.0, "only the missing health, before the next hit")
	assert_eq(h.health, 5.0, "the hit still counts")
