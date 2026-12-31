extends BlastTest
## A repeated wave can send the same character again with a fresh life.


func _wave(count := 1) -> BulletWave2D:
	var wave := BulletWave2D.new()
	wave.reuse_characters = true
	wave.repeat = 0
	wave.repeat_delay_sec = 0
	for i in count:
		var foe := BulletActor2D.new()
		foe.name = "Foe%d" % i
		foe.position = Vector2(30 + i, 12)
		wave.add_child(foe)
	return wave


func test_same_character_before_entry_and_after_placement() -> void:
	var wave := _wave()
	var seen := []
	wave.character_reused.connect(func(c): seen.append([c.get_instance_id(), c.is_inside_tree(), c.position, c.get_health()]))
	wave.enemy_spawned.connect(func(c): seen.append(c.is_inside_tree()))
	wave.health_scale_per_repeat = 2
	add(wave)
	await idle(2)
	var foe: BulletActor2D = wave.get_child(0)
	var id := foe.get_instance_id()
	var hp := foe.max_health
	foe.position = Vector2(200, 80)
	foe.kill()
	await idle(2)
	assert_eq(wave.get_child(0).get_instance_id(), id)
	assert_eq(seen, [true, [id, false, Vector2(30, 12), hp * 2], true])
	wave.get_child(0).kill()
	await idle(2)
	assert_eq(wave.get_child(0).get_health(), hp * 4)


func test_opt_in_and_limit() -> void:
	var wave := BulletWave2D.new()
	add(wave)
	assert_false(wave.reuse_characters)
	assert_false(is_editor_visible(wave, &"max_pooled_characters"))
	wave.reuse_characters = true
	assert_true(is_editor_visible(wave, &"max_pooled_characters"))
	assert_eq(wave.max_pooled_characters, 0)
	wave.max_pooled_characters = 4
	wave.max_pooled_characters = -1
	expect_error("BulletWave2D: max_pooled_characters must be an integer >= 0 (0 = no limit), keeping the old value.")
	assert_eq(wave.max_pooled_characters, 4)


func test_limit_disable_and_free_release_parked_characters() -> void:
	var wave := _wave(3)
	wave.repeat = 1
	wave.max_pooled_characters = 2
	add(wave)
	await idle(2)
	var foes := wave.get_children()
	for foe in foes:
		foe.kill()
	await idle(2)
	assert_eq(wave.get_child_count(), 0)
	assert_eq(foes.filter(is_instance_valid).size(), 2)
	wave.max_pooled_characters = 1
	await idle(2)
	assert_eq(foes.filter(is_instance_valid).size(), 1)
	wave.reuse_characters = false
	await idle(2)
	assert_eq(foes.filter(is_instance_valid).size(), 0)
	wave.reuse_characters = true
	wave.start()
	await idle(2)
	var last: Node = wave.get_child(0)
	last.kill()
	await idle(2)
	assert_true(is_instance_valid(last))
	wave.queue_free()
	await idle(2)
	assert_false(is_instance_valid(last))


func test_reuse_only_the_right_child_and_restore_one_shot_wires() -> void:
	var wave := _wave(2)
	var deaths := []
	var originals := wave.get_children()
	for foe in originals:
		foe.died.connect(func(_source): deaths.append(foe.name), CONNECT_ONE_SHOT)
	add(wave)
	await idle(2)
	for round_index in 3:
		assert_eq(wave.get_children(), originals)
		wave.get_child(1).kill()
		wave.get_child(0).kill()
		await idle(2)
		assert_eq(deaths.size(), (round_index + 1) * 2)


func test_script_queue_free_and_reparent_win() -> void:
	var wave := _wave(3)
	var other := Node2D.new()
	add(other)
	add(wave)
	await idle(2)
	var a: BulletActor2D = wave.get_child(0)
	var b: BulletActor2D = wave.get_child(1)
	var c: BulletActor2D = wave.get_child(2)
	a.died.connect(func(_source): a.queue_free())
	a.kill()
	b.kill()
	b.reparent(other)
	c.kill()
	c.queue_free()
	await idle(3)
	assert_false(is_instance_valid(a))
	assert_false(is_instance_valid(c))
	assert_same(b.get_parent(), other)
	assert_eq(wave.get_alive_count(), 3)


func test_detached_and_restarted_characters_return_after_the_handler() -> void:
	var wave := _wave()
	add(wave)
	await idle(2)
	var foe: BulletActor2D = wave.get_child(0)
	wave.remove_child(foe)
	await idle(2)
	assert_same(wave.get_child(0), foe)
	var seen := []
	foe.died.connect(func(_source):
		wave.restart()
		seen.append(foe.is_dead())
	)
	foe.kill()
	await idle(2)
	assert_eq(seen, [true])
	assert_same(wave.get_child(0), foe)
	assert_false(foe.is_dead())


func test_reuse_handler_can_cancel_or_take_the_character() -> void:
	var wave := _wave()
	var other := Node2D.new()
	add(other)
	add(wave)
	await idle(2)
	var foe: BulletActor2D = wave.get_child(0)
	wave.character_reused.connect(func(c): other.add_child(c), CONNECT_ONE_SHOT)
	foe.kill()
	await idle(3)
	assert_same(foe.get_parent(), other)
	assert_eq(wave.get_alive_count(), 1)
	wave.character_reused.connect(func(c): c.queue_free(), CONNECT_ONE_SHOT)
	var next: BulletActor2D = wave.get_child(0)
	next.kill()
	await idle(3)
	assert_false(is_instance_valid(next))
	assert_eq(wave.get_alive_count(), 1)
	wave.character_reused.connect(func(_c): wave.restart(), CONNECT_ONE_SHOT)
	wave.get_child(0).kill()
	await idle(3)
	assert_eq(wave.get_alive_count(), 1)
	assert_eq(wave.get_child_count(), 1)


func test_wait_for_death_clip_even_after_cleared() -> void:
	var wave := _wave()
	wave.repeat = 1
	var foe: BulletActor2D = wave.get_child(0)
	var frames := SpriteFrames.new()
	frames.add_frame(&"default", GradientTexture2D.new())
	frames.add_animation(&"death")
	frames.set_animation_speed(&"death", 10)
	frames.add_frame(&"death", GradientTexture2D.new())
	foe.sprite_frames = frames
	foe.death_animation = &"death"
	add(wave)
	await idle(2)
	foe.kill()
	await idle(2)
	assert_true(foe.is_inside_tree())
	assert_eq(wave.get_alive_count(), 0)
	assert_same(foe.debug_get_frame(), frames.get_frame_texture(&"death", 0))
	await idle(8)
	assert_false(foe.is_inside_tree())
	wave.start()
	await idle(2)
	assert_same(wave.get_child(0), foe)
	assert_same(foe.debug_get_frame(), frames.get_frame_texture(&"default", 0))
	assert_true(foe.monitorable)


func _armed(reuse: bool) -> BulletWave2D:
	var wave := _wave()
	wave.reuse_characters = reuse
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	var actor: BulletActor2D = wave.get_child(0)
	actor.add_to_group(&"guards")
	actor.collision_layer = 8
	actor.collision_mask = 16
	actor.seed = 125
	actor.max_health = 42
	actor.guns_hit_layers = 16
	var state := ActorState2D.new()
	state.name = "Wait"
	state.max_times = 1
	actor.add_child(state)
	var gun := BulletSpawner2D.new()
	gun.name = "Gun"
	gun.shooting_enabled = false
	gun.shoot_interval_sec = 2
	state.add_child(gun)
	add(wave)
	return wave


func _compare_storage(a: Node, b: Node) -> void:
	for prop in a.get_property_list():
		if prop.usage & PROPERTY_USAGE_STORAGE and prop.type != TYPE_OBJECT:
			assert_eq(a.get(prop.name), b.get(prop.name), "%s.%s" % [a.name, prop.name])
	for i in a.get_child_count():
		_compare_storage(a.get_child(i), b.get_child(i))


func test_reuse_neutrality_after_edits_and_restart() -> void:
	var fresh := _armed(false)
	var wave := _armed(true)
	await idle(3)
	var a: BulletActor2D = wave.get_child(0)
	var state: ActorState2D = a.get_child(0)
	var gun: BulletSpawner2D = state.get_child(0)
	assert_eq(a.get_state(), &"Wait")
	a.position = Vector2(700, 500)
	a.rotation = 2
	a.scale = Vector2(2, 2)
	a.hide()
	a.color = Color.GREEN
	a.modulate = Color.RED
	a.self_modulate = Color.BLUE
	a.material = CanvasItemMaterial.new()
	a.z_as_relative = false
	a.sprite_scale = Vector2(3, 5)
	a.sprite_turns = false
	a.sprite_offset = Vector2(1, 2)
	a.sprite_rotation_degrees = 7
	a.guns_hit_layers = 4
	a.collision_layer = 1
	a.collision_mask = 2
	a.monitorable = false
	a.monitoring = false
	a.body_radius = 40
	a.remove_from_group(&"guards")
	a.add_to_group(&"out")
	a.speed = 77
	a.seed = 999
	a.target_group = &"wrong"
	a.max_health = 250
	a.set_health(2)
	a.time_scale = 0.1
	a.make_invulnerable(10)
	a.touch_damage = 12
	a.hit_filter = func(_amount, _source): return 0
	var status := BulletStatus2D.new()
	status.status_name = &"chill"
	a.add_status(status)
	a.start_statuses.append(status)
	a.touch_statuses.append(status)
	a.preview_color = Color.YELLOW
	state.speed_scale = 3
	state.cooldown_sec = 4
	state.begins_at_once_below_health = 0.5
	gun.shoot_interval_sec = 6
	gun.rotation = 2
	gun.pause_shooting()
	wave.restart()
	fresh.restart()
	await idle(3)
	var b: BulletActor2D = fresh.get_child(0)
	assert_same(wave.get_child(0), a)
	_compare_storage(a, b)
	assert_eq(a.get_health(), b.get_health())
	assert_eq(a.material, b.material)
	assert_false(a.is_dead())
	assert_false(a.is_invulnerable())
	assert_true(a.get_statuses().is_empty())
	assert_false(a.hit_filter.is_valid())
	assert_true(a.is_in_group(&"guards"))
	assert_false(a.is_in_group(&"out"))
	assert_false(gun.is_shooting_paused())
	assert_eq(a.get_state(), b.get_state())
	assert_eq(a.get_state_time(), b.get_state_time())


func test_parked_body_absent_and_new_life_hittable_only_there() -> void:
	var wave := _wave()
	wave.repeat = 1
	add(wave)
	await idle(2)
	var foe: BulletActor2D = wave.get_child(0)
	var query := PhysicsPointQueryParameters2D.new()
	query.collide_with_areas = true
	query.collide_with_bodies = false
	query.position = foe.global_position
	var space := foe.get_world_2d().direct_space_state
	assert_eq(space.intersect_point(query).size(), 1)
	foe.kill()
	await idle(3)
	assert_eq(space.intersect_point(query).size(), 0)
	wave.position += Vector2(500, 300)
	wave.start()
	await idle(3)
	assert_same(wave.get_child(0), foe)
	assert_eq(space.intersect_point(query).size(), 0)
	query.position = foe.global_position
	assert_eq(space.intersect_point(query).size(), 1)


func test_new_life_has_no_old_touch_cooldown_in_either_direction() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var other := BulletHurtbox2D.new()
	other.position = actor.position
	for body in [actor, other]:
		body.collision_layer = 4
		body.collision_mask = 4
		body.touch_interval_sec = 10
		body.touch_damage = 1
	add(other)
	add(wave)
	await idle(4)
	assert_eq(actor.get_health(), actor.max_health - 1)
	assert_eq(other.get_health(), other.max_health - 1)
	actor.kill()
	await idle(4)
	assert_same(wave.get_child(0), actor)
	assert_eq(actor.get_health(), actor.max_health - 1)
	assert_eq(other.get_health(), other.max_health - 2)


func test_queued_or_broken_parked_copies_are_skipped() -> void:
	var wave := _wave(2)
	wave.repeat = 1
	wave.get_child(1).add_child(ActorState2D.new())
	add(wave)
	await idle(2)
	var originals := wave.get_children()
	for foe in originals:
		foe.kill()
	await idle(2)
	originals[0].queue_free()
	originals[1].get_child(0).queue_free()
	wave.start()
	await idle(3)
	assert_false(is_instance_valid(originals[0]))
	assert_false(is_instance_valid(originals[1]))
	assert_eq(wave.get_child(1).get_child_count(), 1)
	assert_eq(wave.get_alive_count(), 2)


func test_manual_death_can_be_revived_or_removed_by_script() -> void:
	var wave := _wave()
	wave.repeat = 1
	var actor: BulletActor2D = wave.get_child(0)
	actor.on_death = BulletHurtbox2D.DEATH_HIDE_BODY
	add(wave)
	await idle(2)
	actor.kill()
	await idle(2)
	assert_true(actor.is_inside_tree())
	assert_false(actor.visible)
	actor.revive()
	await idle(2)
	assert_true(actor.visible)
	assert_eq(wave.get_alive_count(), 0)
	wave.remove_child(actor)
	wave.start()
	await idle(2)
	assert_same(wave.get_child(0), actor)
	assert_true(actor.visible)


func test_guns_restart_their_initial_wait_and_shot_budget() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var bullets := BulletSpawner2D.new()
	bullets.spawn_data = H.make_volley_data(1, 200, 1)
	bullets.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FAN
	bullets.helper_bullets_amount = 1
	var laser := LaserSpawner2D.new()
	laser.laser_data = H.make_laser(0.0, 0.0, 0.2, 0.0)
	for gun in [bullets, laser]:
		gun.shoot_initial_delay_sec = 0.1
		gun.max_volleys = 1
		actor.add_child(gun)
	add(wave)
	for i in 3:
		await idle(3)
		assert_same(wave.get_child(0), actor)
		assert_eq([bullets.get_volleys_fired(), laser.get_volleys_fired()], [0, 0])
		await idle(7)
		assert_eq([bullets.get_volleys_fired(), laser.get_volleys_fired()], [1, 1])
		actor.kill()


func test_player_restarts_with_its_original_lives_and_input() -> void:
	var wave := _wave(0)
	var player := BulletPlayer2D.new()
	player.lives = 1
	player.on_death = BulletHurtbox2D.DEATH_FREE_BODY
	player.move_mode = BulletPlayer2D.MOVE_NONE
	var left := []
	player.life_lost.connect(func(n): left.append(n))
	wave.add_child(player)
	add(wave)
	for i in 3:
		await idle(2)
		assert_same(wave.get_child(0), player)
		assert_eq(player.move_mode, BulletPlayer2D.MOVE_NONE)
		assert_false(player.is_invulnerable())
		player.move_mode = BulletPlayer2D.MOVE_EIGHT_WAY
		player.kill()
	assert_eq(left, [0, 0, 0])


func test_script_resets_before_entry_and_ready_runs_once() -> void:
	var wave := _wave()
	var script := GDScript.new()
	script.source_code = "extends BulletActor2D\nvar own := 0\nvar log := []\nfunc _enter_tree(): log.append(own)\nfunc _ready(): log.append('ready')\n"
	script.reload()
	var actor: Node = wave.get_child(0)
	actor.set_script(script)
	wave.character_reused.connect(func(c): c.own = 42)
	add(wave)
	await idle(2)
	actor.own = 7
	actor.kill()
	await idle(2)
	assert_eq(actor.log, [0, "ready", 42])


func test_freeing_wave_before_collection_frees_removed_character() -> void:
	var wave := _wave()
	add(wave)
	await idle(2)
	var actor := wave.get_child(0)
	wave.remove_child(actor)
	wave.queue_free()
	await idle(2)
	assert_false(is_instance_valid(actor))


func _mutate_all(node: Node, cls: StringName) -> int:
	var changed := 0
	for prop in ClassDB.class_get_property_list(cls, true):
		if (prop.usage & PROPERTY_USAGE_STORAGE) == 0:
			continue
		var old: Variant = node.get(prop.name)
		match int(prop.type):
			TYPE_BOOL:
				node.set(prop.name, not bool(old))
			TYPE_INT:
				node.set(prop.name, 1 if int(old) == 0 else 0)
			TYPE_FLOAT:
				node.set(prop.name, 0.37)
			TYPE_VECTOR2:
				node.set(prop.name, Vector2(3, 4))
			TYPE_COLOR:
				node.set(prop.name, Color.MAGENTA)
			TYPE_STRING, TYPE_STRING_NAME:
				node.set(prop.name, "Edited")
			TYPE_NODE_PATH:
				node.set(prop.name, NodePath("Edited"))
			TYPE_PACKED_STRING_ARRAY:
				node.set(prop.name, PackedStringArray(["Edited"]))
			TYPE_PACKED_VECTOR2_ARRAY:
				node.set(prop.name, PackedVector2Array([Vector2.ONE]))
		if node.get(prop.name) != old:
			changed += 1
	return changed


func test_all_character_and_state_knobs_go_back_to_the_template() -> void:
	var cold := _armed(false)
	var wave := _armed(true)
	await idle(2)
	var actor: BulletActor2D = wave.get_child(0)
	var state: ActorState2D = actor.get_child(0)
	var changed := _mutate_all(state, &"ActorState2D")
	for cls in [&"BulletHurtbox2D", &"BulletCharacter2D", &"BulletActor2D"]:
		changed += _mutate_all(actor, cls)
	assert_gt(changed, 80)
	wave.restart()
	cold.restart()
	await idle(3)
	assert_same(wave.get_child(0), actor)
	_compare_storage(actor, cold.get_child(0))


func test_stop_in_ready_does_not_lose_the_character_death() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var script := GDScript.new()
	script.source_code = "extends BulletActor2D\nfunc _ready(): get_parent().stop()\n"
	script.reload()
	actor.set_script(script)
	add(wave)
	await idle(2)
	actor.kill()
	await idle(3)
	assert_eq(wave.get_alive_count(), 0)
	assert_false(actor.is_inside_tree())
	wave.start()
	await idle(2)
	assert_same(wave.get_child(0), actor)
	assert_false(actor.is_dead())


func test_changed_child_hurtbox_starts_full_and_scales_only_once() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var weak := BulletHurtbox2D.new()
	weak.max_health = 15
	weak.on_death = BulletHurtbox2D.DEATH_NOTHING
	actor.add_child(weak)
	wave.health_scale_per_repeat = 2
	add(wave)
	for i in 3:
		await idle(2)
		assert_same(wave.get_child(0), actor)
		assert_same(actor.get_child(0), weak)
		assert_false(weak.is_dead())
		assert_eq(weak.get_health(), 15.0 * pow(2, i))
		weak.kill()
		actor.kill()


func test_connecting_in_enemy_spawned_is_like_a_fresh_copy() -> void:
	var wave := BulletWave2D.new()
	wave.reuse_characters = true
	wave.repeat = 0
	wave.repeat_delay_sec = 0.1
	var foe := BulletActor2D.new()
	foe.name = "Foe"
	foe.max_health = 1.0
	wave.add_child(foe)
	var deaths := [0]
	var spawned := [0]
	var ids := {}
	wave.enemy_spawned.connect(func(n: Node) -> void:
		spawned[0] += 1
		ids[n.get_instance_id()] = true
		n.connect("died", func(_a = null, _b = null, _c = null) -> void: deaths[0] += 1))
	add_child_autofree(wave)
	for i in 400:
		await get_tree().physics_frame
		for c in wave.get_children():
			if c is BulletActor2D and c.health > 0.0 and i % 20 == 19:
				c.kill()
	assert_eq(spawned[0], 20)
	assert_eq(ids.size(), 1)
	assert_eq(deaths[0], 20, "each death is heard once")
	wave.free() # parked nodes are outside the tree until the wave goes
	assert_false(is_instance_valid(foe))


func test_keep_ready_and_internal_connections_and_drop_each_lifes_listeners() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var child := Node.new()
	child.name = "Counter"
	var script := GDScript.new()
	script.source_code = """extends Node
signal check
var internal := 0
func heard(_source): internal += 1
func _ready():
	check.connect(get_parent().get_parent().get_meta("ready_callback"))
"""
	script.reload()
	child.set_script(script)
	actor.add_child(child)
	var ready_calls := []
	var life_calls := []
	var named := func(): life_calls.append("child")
	wave.set_meta("ready_callback", func(): ready_calls.append(1))
	wave.enemy_spawned.connect(func(c):
		child.connect("check", named)
		if ready_calls.is_empty():
			c.died.connect(child.heard)
	)
	wave.character_reused.connect(func(c):
		c.died.connect(func(_source): life_calls.append("actor"))
	)
	add(wave)
	for i in 4:
		await idle(2)
		child.emit_signal("check")
		actor.kill()
		assert_eq(child.internal, i + 1)
	assert_eq(ready_calls.size(), 4)
	assert_eq(life_calls.count("child"), 4)
	assert_eq(life_calls.count("actor"), 3)
	await idle(2)
	assert_true(actor.died.is_connected(child.heard))


func test_per_life_connections_end_at_collection_but_incoming_signals_stay() -> void:
	var wave := _wave()
	wave.repeat = 1
	var actor: BulletActor2D = wave.get_child(0)
	var heard := []
	var listen := func(_source): heard.append(1)
	wave.enemy_spawned.connect(func(c): c.died.connect(listen))
	wave.finished.connect(actor.hide)
	add(wave)
	await idle(2)
	actor.kill()
	await idle(2)
	assert_false(actor.is_inside_tree())
	assert_false(actor.died.is_connected(listen))
	assert_eq(heard, [1])
	assert_false(actor.visible)
	wave.free()
	assert_false(is_instance_valid(actor))


func test_life_connections_include_counted_listeners() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var listen := func(_source): pass
	add(wave)
	await idle(2)
	actor.died.connect(listen, CONNECT_REFERENCE_COUNTED)
	actor.died.connect(listen, CONNECT_REFERENCE_COUNTED)
	actor.kill()
	await idle(2)
	assert_same(wave.get_child(0), actor)
	assert_false(actor.died.is_connected(listen))


func test_reuse_warms_new_gifts_and_recognizes_a_factory_reset() -> void:
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	actor.touch_statuses = [BulletStatus2D.new()] as Array[BulletStatus2D]
	add(wave)
	await idle(2)
	assert_eq(factory.debug_get_warm_up_asked(), 1)
	actor.kill()
	await idle(2)
	assert_same(wave.get_child(0), actor)
	assert_eq(factory.debug_get_warm_up_asked(), 1)
	actor.death_explosion = BulletExplosion2D.new()
	await idle(2)
	assert_eq(factory.debug_get_warm_up_asked(), 2)
	factory.reset()
	assert_eq(factory.debug_get_warm_up_asked(), 0)
	wave.restart()
	await idle(3)
	assert_eq(factory.debug_get_warm_up_asked(), 1)


# Area2D tracks overlapping areas and bodies through their tree signals.
# It releases those connections itself when physics reports the exit.
func test_area_over_a_returning_foe(kind = use_parameters(["area death", "area removal", "body death", "body removal"])) -> void:
	var trigger := Area2D.new()
	var shape := CollisionShape2D.new()
	shape.shape = CircleShape2D.new()
	shape.shape.radius = 200
	trigger.add_child(shape)
	trigger.collision_mask = 4
	var seen := {"in": 0, "out": 0}
	add(trigger)
	var wave := _wave()
	wave.repeat_delay_sec = 0.1
	var foe: BulletActor2D = wave.get_child(0)
	var contact: CollisionObject2D = foe
	if kind.begins_with("body"):
		contact = CharacterBody2D.new()
		foe.add_child(contact)
		trigger.body_entered.connect(func(_n): seen["in"] += 1)
		trigger.body_exited.connect(func(_n): seen["out"] += 1)
	else:
		trigger.area_entered.connect(func(_n): seen["in"] += 1)
		trigger.area_exited.connect(func(_n): seen["out"] += 1)
	contact.collision_layer = 4
	var hit := CollisionShape2D.new()
	hit.shape = CircleShape2D.new()
	contact.add_child(hit)
	var spawned := []
	wave.enemy_spawned.connect(func(c): spawned.append(c.get_instance_id()))
	add(wave)
	for i in 300:
		await get_tree().physics_frame
		if i % 20 == 19:
			if kind.ends_with("death"):
				foe.kill()
			else:
				wave.remove_child(foe)
	assert_eq(spawned.size(), 15)
	assert_eq(spawned.count(foe.get_instance_id()), 15)
	assert_almost_eq(seen["in"], spawned.size(), 1)
	assert_almost_eq(seen["out"], spawned.size(), 1)
	await idle(3)
	wave.free()


func test_zone_and_aiming_spawner_keep_target_but_drop_script_tree_listeners() -> void:
	var zone := make_zone(Vector2.ZERO, 200, BulletZone2D.RESPONSE_LET_THROUGH)
	var gun := make_spawner(null, BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 1)
	var wave := _wave()
	var actor: BulletActor2D = wave.get_child(0)
	var script := GDScript.new()
	script.source_code = """extends Area2D
func listener(): return func(): hide()
func named(): hide()
"""
	script.reload()
	var receiver := Area2D.new()
	receiver.set_script(script)
	add(receiver)
	var from_script: Callable = receiver.call("listener")
	var named := Callable(receiver, "named")
	var bound := zone.set_visible.bind(false)
	var plain := gun.hide
	add(wave)
	await idle(2)
	gun.set_helper_aimed_target(actor)
	for i in 4:
		assert_same(gun.resolve_aimed_target(), actor)
		assert_eq(gun.collect_spawn_transforms().size(), 1)
		for cb in [from_script, named, bound, plain]:
			assert_false(actor.tree_entered.is_connected(cb))
			actor.tree_entered.connect(cb)
		actor.kill()
		await idle(3)
		assert_true(receiver.visible)
		assert_true(zone.visible)
		assert_true(gun.visible)
