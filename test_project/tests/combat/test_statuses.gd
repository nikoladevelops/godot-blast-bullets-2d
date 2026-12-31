extends BlastTest
## BulletStatus2D as a resource (presets, setters, what they add up to) and how
## statuses run on whoever has them: damage in exact portions, stacking, one
## ending another, immunity, healing, fading. Carried here by BulletHurtbox2D
## and by a plain node (BulletFactory2D.give_status).
## own process: changes the tick rate, and Godot's frame timing keeps a remainder of it

const TICK := 1.0 / 60.0


func _hurtbox(health := 100.0) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.max_health = health
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	add(h)
	return h


func _status(status_name: StringName, duration := 1.0) -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = status_name
	s.duration_sec = duration
	return s


func test_every_preset_is_itself_and_no_other() -> void:
	var names := BulletStatus2D.get_preset_names()
	assert_eq(names.size(), ClassDB.class_get_enum_constants("BulletStatus2D", "Preset").size(), "a name each")
	var prints := {}
	for id in range(1, names.size()):
		var s := BulletStatus2D.create_preset(id)
		assert_eq(s.get_matching_preset(), id, names[id] + " knows itself")
		assert_false(String(s.status_name).is_empty(), names[id] + " has a name others can ask for")
		assert_false(prints.has(s.status_name), names[id] + " shares its name with nobody")
		prints[s.status_name] = id
		s.duration_sec += 1.0
		assert_eq(s.get_matching_preset(), BulletStatus2D.PRESET_CUSTOM, names[id] + " changed is custom")
		s.apply_preset(id)
		assert_eq(s.get_matching_preset(), id, names[id] + " again")


func test_bad_values_keep_the_old_ones() -> void:
	var s := BulletStatus2D.new()
	s.duration_sec = -1.0
	expect_error("BulletStatus2D: duration_sec must be a finite number >= 0 (0 = until something ends it), keeping the old value.")
	s.damage_interval_sec = 0.0
	expect_error("BulletStatus2D: damage_interval_sec must be a finite number >= 0.01, keeping the old value.")
	s.speed_scale = NAN
	expect_error("BulletStatus2D: speed_scale must be a finite number >= 0 (0 = it can't move), keeping the old value.")
	s.surface_color = Color(INF, 0, 0)
	expect_error("BulletStatus2D: surface_color must be a finite color, keeping the old value.")
	assert_eq([s.duration_sec, s.damage_interval_sec, s.speed_scale], [3.0, 0.5, 1.0], "as before")


func test_damage_comes_in_portions_and_adds_up_exactly() -> void:
	var h := _hurtbox()
	var s := _status(&"poison", 1.0)
	s.damage_per_sec = 10.0
	s.damage_interval_sec = 0.3
	var portions: Array = []
	h.damaged.connect(func(amount: float, _source: Object) -> void: portions.append(snappedf(amount, 0.001)))
	h.add_status(s)
	await idle(70)
	assert_eq(portions, [3.0, 3.0, 3.0, 1.0], "three whole intervals and what was left")
	assert_almost_eq(h.health, 90.0, 0.001, "10 a second for a second")
	assert_false(h.has_status(&"poison"), "over")


func test_the_same_total_at_every_step() -> void:
	for steps: int in [7, 60, 333]:
		var h := _hurtbox()
		var s := _status(&"burn", 2.0)
		s.damage_per_sec = 7.0
		h.add_status(s)
		Engine.physics_ticks_per_second = steps
		await idle(200) # over three seconds
		Engine.physics_ticks_per_second = 60
		assert_almost_eq(h.health, 86.0, 0.01, "%d ticks a second" % steps)


func test_stacking() -> void:
	var h := _hurtbox()
	var again := _status(&"again", 1.0)
	h.add_status(again)
	await idle(30)
	h.add_status(again)
	assert_almost_eq(h.get_status_time_left(&"again"), 1.0, 0.03, "started again")
	var more := _status(&"more", 1.0)
	more.stacking = BulletStatus2D.STACKING_ADD_TIME
	h.add_status(more)
	h.add_status(more)
	assert_almost_eq(h.get_status_time_left(&"more"), 2.0, 0.03, "its time adds up")
	var pile := _status(&"pile", 5.0)
	pile.stacking = BulletStatus2D.STACKING_ADD_STACK
	pile.max_stacks = 3
	pile.speed_scale = 0.5
	pile.damage_taken_scale = 2.0
	for i in 5:
		h.add_status(pile)
	assert_eq(h.get_status_stacks(&"pile"), 3, "up to max_stacks")
	assert_almost_eq(h.get_speed_scale(), 0.125, 0.0001, "half, three times")
	assert_almost_eq(h.get_damage_taken_now(), 8.0, 0.0001, "twice, three times")
	assert_eq(h.get_statuses().size(), 3, "three of them")


func test_one_status_ends_another_and_says_so() -> void:
	var h := _hurtbox()
	watch_signals(h)
	var ice := BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)
	var fire := BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)
	assert_true(h.add_status(ice), "frozen")
	assert_eq(h.get_speed_scale(), 0.0, "and still")
	assert_true(h.add_status(fire), "burning")
	assert_false(h.has_status(ice.status_name), "thawed")
	assert_true(h.has_status(fire.status_name), "burning")
	assert_signal_emit_count(h, "status_started", 2)
	assert_signal_emitted_with_parameters(h, "status_ended", [ice])
	assert_true(h.clear_status(fire.status_name), "put out")
	assert_false(h.clear_status(fire.status_name), "once")
	h.add_status(ice)
	h.clear_statuses()
	assert_eq(h.get_statuses(), [] as Array[BulletStatus2D], "none")


func test_immunity_and_healing() -> void:
	var h := _hurtbox()
	h.immune_to = PackedStringArray(["frozen"])
	assert_false(h.add_status(BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)), "refused")
	h.take_damage(50.0)
	var balm := _status(&"balm", 1.0)
	balm.damage_per_sec = -20.0
	h.add_status(balm)
	await idle(70)
	assert_almost_eq(h.health, 70.0, 0.001, "20 back")
	balm.duration_sec = 0.0
	h.add_status(balm)
	await idle(200)
	assert_eq(h.health, 100.0, "never past the maximum")
	assert_true(h.has_status(&"balm"), "it stays until something ends it")
	assert_eq(h.get_status_time_left(&"balm"), -1.0, "without an end")


func test_strength_scales_the_damage() -> void:
	var h := _hurtbox()
	var s := _status(&"burn", 1.0)
	s.damage_per_sec = 10.0
	h.add_status(s, 0.5, 3.0)
	await idle(60)
	assert_almost_eq(h.health, 85.0, 0.001, "half a second at three times the damage")


func test_refused_arguments() -> void:
	var h := _hurtbox()
	assert_false(h.add_status(null), "nothing")
	expect_error("BulletHurtbox2D.add_status: status is null, nothing changed.")
	assert_false(h.add_status(_status(&"x"), INF), "endless")
	expect_error("BulletHurtbox2D.add_status: duration_sec and strength must be finite, strength >= 0, nothing changed.")
	assert_false(factory.give_status(null, _status(&"x")), "nobody")
	expect_error("BulletFactory2D.give_status: target and status can't be null, nothing changed.")
	assert_false(factory.give_status(self, _status(&"x")), "no CanvasItem")
	expect_error("BulletFactory2D.give_status: target must be a CanvasItem or null (a freed object is neither), nothing changed.")


func test_a_plain_node_wears_statuses_and_gets_its_material_back() -> void:
	var sprite := Sprite2D.new()
	sprite.texture = H.make_texture(16)
	add(sprite)
	var hits: Array = []
	var ends: Array = []
	factory.status_damage.connect(func(target: Object, status: BulletStatus2D, amount: float) -> void: hits.append([target, status.status_name, snappedf(amount, 0.001)]))
	factory.status_ended.connect(func(target: Object, status: BulletStatus2D) -> void: ends.append([target, status.status_name]))
	var s := _status(&"burn", 1.0)
	s.damage_per_sec = 4.0
	s.surface = BulletStatus2D.SURFACE_FIRE
	assert_true(factory.give_status(sprite, s), "given")
	await idle(3)
	assert_true(sprite.material is ShaderMaterial, "painted")
	assert_eq(factory.get_statuses(sprite), [s] as Array[BulletStatus2D], "worn")
	await idle(90)
	assert_eq(hits, [[sprite, &"burn", 2.0], [sprite, &"burn", 2.0]], "the game hears of the damage")
	assert_eq(ends, [[sprite, &"burn"]], "and of the end")
	assert_null(sprite.material, "clean again")
	assert_eq(factory.debug_get_combat_stats().nodes_with_statuses, 0, "forgotten")


func test_a_picture_with_a_material_of_its_own_keeps_it() -> void:
	var sprite := Sprite2D.new()
	sprite.name = "Painted"
	sprite.texture = H.make_texture(16)
	var own := CanvasItemMaterial.new()
	sprite.material = own
	add(sprite)
	factory.give_status(sprite, BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING))
	await idle(5)
	assert_same(sprite.material, own, "untouched")
	expect_warning_sequence([], "painted on top of it (test_own_materials)")


func test_a_status_stands_still_with_the_world() -> void:
	var h := _hurtbox()
	var s := _status(&"burn", 1.0)
	s.damage_per_sec = 10.0
	h.add_status(s)
	factory.time_scale = 0.0
	await idle(90)
	assert_eq(h.health, 100.0, "frozen")
	factory.time_scale = 2.0
	await idle(31)
	assert_almost_eq(h.health, 90.0, 0.001, "twice as fast")
	factory.time_scale = 1.0


func test_a_node_freed_with_statuses_on_leaves_nothing() -> void:
	var sprite := Sprite2D.new()
	sprite.texture = H.make_texture(16)
	add_child(sprite)
	factory.give_status(sprite, _status(&"burn", 10.0))
	await idle(3)
	sprite.free()
	await idle(2)
	assert_eq(factory.debug_get_combat_stats().nodes_with_statuses, 0, "forgotten")


func test_the_last_portion_counts_as_having_the_status() -> void:
	var went := []
	factory.exploded.connect(func(e: BulletExplosion2D, _at: Vector2) -> void: went.append(e.resource_name))
	var s := _status(&"poison", 1.0)
	s.damage_per_sec = 2.0
	s.damage_interval_sec = 0.5
	s.death_explosion = BulletExplosion2D.new()
	s.death_explosion.resource_name = "death"
	s.end_explosion = BulletExplosion2D.new()
	s.end_explosion.resource_name = "end"
	for health: float in [1.0, 2.0]: # killed halfway, killed as it ends
		went.clear()
		var h := BulletHurtbox2D.new()
		h.max_health = health
		h.on_death = BulletHurtbox2D.DEATH_NOTHING
		add(h)
		h.add_status(s)
		await idle(70)
		assert_true(h.is_dead(), "health %s" % health)
		assert_eq(went, ["death"], "health %s" % health)
	went.clear()
	var cleared := BulletHurtbox2D.new()
	cleared.on_death = BulletHurtbox2D.DEATH_NOTHING
	add(cleared)
	cleared.add_status(s)
	await idle(5)
	cleared.clear_statuses()
	cleared.kill()
	await idle(5)
	assert_eq(went, [], "cleared before it died")


func test_the_end_explosion_of_a_crate_hits_its_own_layer() -> void:
	var s := _status(&"fuse", 0.1)
	s.end_explosion = BulletExplosion2D.new()
	s.end_explosion.damage = 3.0
	s.end_explosion.damage_falloff = 0.0
	var crate := make_area(Vector2.ZERO, Vector2(20, 20), 4)
	var hurt := []
	for layer in [4, 8]:
		var h := BulletHurtbox2D.new()
		h.position = Vector2(30, 0)
		h.collision_layer = layer
		h.on_death = BulletHurtbox2D.DEATH_NOTHING
		add(h)
		hurt.append(h)
	await physics(2)
	factory.give_status(crate, s)
	await idle(15)
	assert_eq([hurt[0].health, hurt[1].health], [7.0, 10.0], "its own layer, no other")


func test_slowed_guns() -> void:
	var body := Node2D.new()
	add(body)
	var h := BulletHurtbox2D.new()
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	body.add_child(h)
	var gun := make_spawner(H.make_volley_data(1))
	gun.reparent(body)
	gun.shoot_interval_sec = 0.1
	var s := _status(&"cold", 10.0)
	s.fire_rate_scale = 0.5
	h.add_status(s)
	await idle(2)
	watch_signals(gun)
	gun.set_shooting_enabled(true)
	await idle(61)
	var slowed: int = get_signal_emit_count(gun, "volley_fired")
	h.clear_statuses()
	await idle(61)
	assert_between(slowed, 4, 6, "half as often")
	assert_between(get_signal_emit_count(gun, "volley_fired") - slowed, 9, 12, "as before")


func _smoky() -> BulletStatus2D:
	var puff := LookBurst2D.new()
	puff.layers = [LookParticles2D.new()]
	var s := _status(&"smoky", 5.0)
	s.bursts = [puff] as Array[LookBurst2D]
	return s


## The puffs of a status are as big as the picture they rise from, whoever
## draws it: a sprite below the body or the character itself.
func test_puffs_fit_a_character_that_draws_itself(turned: bool = use_parameters([false, true])) -> void:
	var frames := SpriteFrames.new()
	frames.add_frame(&"default", H.make_texture(120))
	var s := _smoky()
	var widths: Array[float] = []
	for draws_itself: bool in [true, false]:
		var actor := BulletActor2D.new()
		actor.body_radius = 10.0
		actor.position = Vector2(300, 300)
		actor.rotation = 0.7 if turned else 0.0
		if draws_itself:
			actor.sprite_frames = frames
			actor.sprite_scale = Vector2(1.5, 0.5)
		else:
			var sprite := Sprite2D.new()
			sprite.texture = frames.get_frame_texture(&"default", 0)
			sprite.scale = Vector2(1.5, 0.5)
			actor.add_child(sprite)
		add(actor)
		await idle(2)
		actor.add_status(s)
		await idle(2)
		var row: Dictionary = factory.debug_get_look_stats()["drawn"][0]
		var buf: PackedFloat32Array = (row["multimesh"] as MultiMesh).buffer
		widths.append(Vector2(buf[0], buf[4]).length())
		actor.free()
		await idle(120)
		assert_eq(factory.debug_get_look_stats()["ghosts"], 0, "the air is clear again")
	assert_almost_eq(widths[0], widths[1], 0.01, "drawn by itself / by a sprite")


## Without a picture it draws its circle.
func test_puffs_fit_a_character_drawn_as_a_circle() -> void:
	var s := _smoky()
	var actor := BulletActor2D.new()
	actor.body_radius = 50.0
	add(actor)
	await idle(2)
	actor.add_status(s)
	await idle(2)
	var row: Dictionary = factory.debug_get_look_stats()["drawn"][0]
	var buf: PackedFloat32Array = (row["multimesh"] as MultiMesh).buffer
	assert_almost_eq(Vector2(buf[0], buf[4]).length(), 100.0, 0.01)
