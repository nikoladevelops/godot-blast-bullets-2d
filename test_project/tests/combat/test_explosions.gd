extends BlastTest
## BulletExplosion2D and BulletFactory2D.explode: whom a blast reaches and how
## hard, when, what it does to bullets, its fragments, sounds and feel, what is
## refused, and that nothing of it outlives a reset.


func _target(at: Vector2, layer := 1, radius := 10.0) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.position = at
	h.max_health = 100.0
	h.hit_radius = radius
	h.collision_layer = layer
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	add(h)
	return h


func _blast(damage := 10.0, radius := 100.0) -> BulletExplosion2D:
	var e := BulletExplosion2D.new()
	e.damage = damage
	e.radius = radius
	e.damage_falloff = 0.0
	return e


func test_every_preset_is_itself_and_no_other() -> void:
	var names := BulletExplosion2D.get_preset_names()
	assert_eq(names.size(), ClassDB.class_get_enum_constants("BulletExplosion2D", "Preset").size(), "a name each")
	for id in range(1, names.size()):
		var e := BulletExplosion2D.create_preset(id)
		assert_eq(e.get_matching_preset(), id, names[id] + " knows itself")
		assert_gt(e.bursts.size(), 0, names[id] + " is seen")
		e.radius += 1.0
		assert_eq(e.get_matching_preset(), BulletExplosion2D.PRESET_CUSTOM, names[id] + " changed is custom")


func test_whom_it_reaches() -> void:
	var inside := _target(Vector2(52, 0))
	var at_the_edge := _target(Vector2(109, 0)) # its circle reaches 1 px in
	var outside := _target(Vector2(111, 0))
	var other_layer := _target(Vector2(0, 50), 2)
	var wall := make_wall(Vector2(0, -60), Vector2(40, 40), 1)
	var area := make_area(Vector2(0, 70), Vector2(40, 40), 1)
	var switched_off := make_area(Vector2(-60, 0), Vector2(40, 40), 1)
	switched_off.monitorable = false
	await idle(3)
	var heard: Array = []
	factory.explosion_hit.connect(func(target: Object, _e: BulletExplosion2D, _at: Vector2, damage: float) -> void: heard.append([target, damage]))
	watch_signals(factory)
	var e := _blast()
	assert_true(factory.explode(e, Vector2.ZERO, 0.0, 1.0, Color.WHITE, 1), "it goes off")
	assert_eq(inside.health, 100.0, "not before the next step")
	await idle(1)
	assert_signal_emitted_with_parameters(factory, "exploded", [e, Vector2.ZERO])
	assert_eq([inside.health, at_the_edge.health, outside.health, other_layer.health], [90.0, 90.0, 100.0, 100.0], "by reach and layer")
	assert_eq(heard.map(func(h: Array) -> Object: return h[0]), [wall, inside, area, at_the_edge], "everything it hits, the nearest first")
	e.collision_mask = 2
	factory.explode(e, Vector2.ZERO, 0.0, 1.0, Color.WHITE, 1)
	await idle(1)
	assert_eq([inside.health, other_layer.health], [90.0, 90.0], "its own layers win")
	assert_eq(factory.debug_get_combat_stats().targets_hit_last, 1)


func test_falloff_and_scale() -> void:
	var near := _target(Vector2.ZERO)
	var half := _target(Vector2(60, 0))
	await idle(3)
	var e := _blast(10.0, 100.0)
	e.damage_falloff = 1.0
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_almost_eq(near.health, 90.0, 0.001, "all of it in the middle")
	assert_almost_eq(half.health, 95.0, 0.01, "half of it 50 px away from the hitbox")
	factory.explode(e, Vector2.ZERO, 0.0, 0.4)
	await idle(1)
	assert_almost_eq(half.health, 95.0, 0.01, "a smaller one does not reach it")
	e.damage_radius = 50.0
	factory.explode(e, Vector2.ZERO, 0.0, 2.0)
	await idle(1)
	assert_almost_eq(half.health, 90.0, 0.01, "its own reach, scaled")


func test_it_gives_statuses_even_without_damage() -> void:
	var h := _target(Vector2(20, 0))
	await idle(3)
	var e := _blast(0.0)
	var ice := BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)
	e.statuses = [ice]
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_true(h.has_status(ice.status_name), "frozen")
	assert_eq(h.health, 100.0, "unhurt")


func test_a_delay_counts_in_the_time_of_the_bullets() -> void:
	var h := _target(Vector2.ZERO)
	await idle(3)
	var e := _blast()
	e.damage_delay_sec = 0.5
	factory.explode(e, Vector2.ZERO)
	await idle(29)
	assert_eq(h.health, 100.0, "not yet")
	factory.time_scale = 0.0
	await idle(30)
	assert_eq(h.health, 100.0, "time stands still")
	factory.time_scale = 1.0
	await idle(2)
	assert_eq(h.health, 90.0, "now")


func test_whoever_blows_up_is_spared_and_named() -> void:
	var bomber := _target(Vector2.ZERO)
	var neighbour := _target(Vector2(30, 0))
	await idle(3)
	watch_signals(neighbour)
	factory.explode(_blast(), Vector2.ZERO, 0.0, 1.0, Color.WHITE, 0, bomber)
	await idle(1)
	assert_eq([bomber.health, neighbour.health], [100.0, 90.0], "only the neighbour")
	assert_signal_emitted_with_parameters(neighbour, "damaged", [10.0, bomber])


func test_a_death_explosion_and_a_chain_of_them() -> void:
	var row: Array[BulletHurtbox2D] = []
	var e := _blast(200.0, 50.0)
	for i in 5:
		var h := _target(Vector2(50.0 * i, 0))
		h.collision_mask = 1
		h.death_explosion = e
		row.append(h)
	await idle(3)
	watch_signals(factory)
	row[0].kill()
	var fell: Array = []
	for frame in 8:
		await idle(1)
		fell.append(row.filter(func(h: BulletHurtbox2D) -> bool: return h.is_dead()).size())
	assert_eq(fell, [2, 3, 4, 5, 5, 5, 5, 5], "one after another, a step each")
	assert_signal_emit_count(factory, "exploded", 5)


func test_what_it_does_to_bullets() -> void:
	var data := H.make_still_data(3)
	data.transforms = H.transforms_at([Vector2(20, 0), Vector2(0, 90), Vector2(300, 0)])
	var v := factory.spawn_volley(data)
	await idle(1)
	var e := _blast(0.0)
	e.bullet_response = BulletExplosion2D.BULLETS_PUSH_AWAY
	e.push_speed = 400.0
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(340, 0), Vector2(0.1, 0.1), "pushed hard, 20 px away")
	assert_almost_eq(v.get_bullet_velocity(1), Vector2(0, 130), Vector2(0.1, 0.1), "weaker farther out")
	assert_eq(v.get_bullet_velocity(2), Vector2.ZERO, "out of reach")
	e.bullet_response = BulletExplosion2D.BULLETS_CLEAR
	e.bullet_mask = 1 << 7
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_eq(v.get_active_bullet_count(), 3, "not those that hit other layers")
	e.bullet_mask = 0
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_eq(v.get_active_bullet_count(), 1, "cleared")


func test_fragments_belong_to_whose_bullet_it_was() -> void:
	var gun := make_spawner(H.make_volley_data(1))
	var e := _blast(0.0)
	e.fragments = H.make_volley_data(1, 100.0)
	e.fragment_count = 6
	factory.explode(e, Vector2(40, 40), 0.0, 1.0, Color.WHITE, 0, gun)
	await idle(1)
	assert_eq(gun.get_live_volleys().size(), 1, "the gun's")
	var v: BulletVolley2D = gun.get_live_volleys()[0]
	assert_eq(v.get_active_bullet_count(), 6, "as many as asked for")
	var ways := range(6).map(func(i: int) -> float: return fposmod(snappedf(rad_to_deg(v.get_bullet_velocity(i).angle()), 1.0), 360.0))
	assert_eq(ways, [0.0, 60.0, 120.0, 180.0, 240.0, 300.0], "all around")
	factory.explode(e, Vector2(40, 40))
	await idle(1)
	assert_eq(factory.get_active_volleys().size(), 2, "nobody's: the factory's")


func test_refusals() -> void:
	assert_false(factory.explode(null, Vector2.ZERO))
	expect_error("BulletFactory2D.explode: explosion is null, nothing explodes.")
	assert_false(factory.explode(_blast(), Vector2(NAN, 0)))
	expect_error("BulletFactory2D.explode: position, rotation and color must be finite, nothing explodes.")
	assert_false(factory.explode(_blast(), Vector2.ZERO, 0.0, 0.0))
	expect_error("BulletFactory2D.explode: scale must be a finite number > 0, nothing explodes.")
	assert_false(factory.explode(_blast(), Vector2.ZERO, 0.0, 1.0, Color.WHITE, -1))
	expect_error("BulletFactory2D.explode: collision_mask must be between 0 and 4294967295, nothing explodes.")
	var e := _blast()
	e.damage_falloff = 1.5
	expect_error("BulletExplosion2D: damage_falloff must be between 0 (the same everywhere) and 1 (nothing at the edge), keeping the old value.")
	assert_eq(factory.debug_get_combat_stats().explosions_waiting, 0, "none")


func test_feel() -> void:
	var camera := Camera2D.new()
	add(camera)
	camera.make_current()
	var e := _blast(0.0)
	e.shake_px = 10.0
	e.shake_sec = 0.3
	e.hit_stop_sec = 0.2
	factory.explode(e, Vector2.ZERO)
	assert_eq(factory.time_scale, 0.0, "time stops")
	var moved := 0.0
	for i in 15:
		await idle(1)
		moved = maxf(moved, camera.offset.length())
	assert_between(moved, 1.0, 15.0, "the camera shakes")
	await idle(30)
	assert_eq(camera.offset, Vector2.ZERO, "and comes to rest where it was")
	assert_eq(factory.time_scale, 1.0, "time goes on")
	factory.camera_shake_scale = 0.0
	factory.shake_camera(20.0, 0.5)
	await idle(5)
	assert_eq(camera.offset, Vector2.ZERO, "switched off by the player")


func test_a_reset_takes_what_waits() -> void:
	var h := _target(Vector2.ZERO)
	await idle(3)
	var e := _blast()
	e.damage_delay_sec = 0.2
	factory.explode(e, Vector2.ZERO)
	factory.reset()
	await idle(30)
	assert_eq(h.health, 100.0, "nothing comes after it")
	assert_eq(factory.debug_get_combat_stats().explosions_waiting, 0)


func test_a_crowd_is_hit_once_each() -> void:
	var crowd: Array[BulletHurtbox2D] = []
	for i in 300:
		crowd.append(_target(Vector2.from_angle(i * 0.7) * (i * 0.2)))
	await idle(3)
	factory.explode(_blast(), Vector2.ZERO)
	await idle(1)
	assert_eq(crowd.filter(func(h: BulletHurtbox2D) -> bool: return h.health == 90.0).size(), 300, "every one, once")


func test_push_turns_a_curve_driven_bullet(individual = use_parameters([false, true])) -> void:
	var data := H.make_volley_data(1, 50.0, 5.0)
	data.transforms = H.transforms_at([Vector2(0, 20)])
	var v := factory.spawn_volley(data)
	var curves := BulletCurvesData2D.new()
	var flat := Curve.new()
	flat.max_value = 100.0
	flat.add_point(Vector2(0, 50))
	flat.add_point(Vector2(1, 50))
	curves.movement_speed_curve = flat
	if individual:
		v.bullet_set_curves_data(0, curves)
	else:
		v.set_shared_bullet_curves_data(curves)
	await idle(2)
	var before := v.get_bullet_velocity(0)
	var e := _blast(0.0)
	e.bullet_response = BulletExplosion2D.BULLETS_PUSH_AWAY
	e.push_speed = 400.0
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	var after := v.get_bullet_velocity(0)
	assert_gt(after.y, before.y, "pushed away from the center")
	assert_almost_eq(after.length(), before.length(), 0.001, "the curve keeps control")
	expect_no_errors("a push is not a direct speed edit")


## A push is nobody's bullet_set_velocity call, so it never prints that one's
## refusals. The square of these speeds no longer fits a float, they still add up.
func test_a_push_at_absurd_speeds_is_silent_and_exact() -> void:
	var data := H.make_still_data(2)
	data.transforms = H.transforms_at([Vector2(20, 0), Vector2(0, 20)])
	var v := factory.spawn_volley(data)
	v.set_bullet_direction(0, Vector2.UP)
	v.set_bullet_speed(0, 1e20)
	var e := _blast(0.0)
	e.bullet_response = BulletExplosion2D.BULLETS_PUSH_AWAY
	e.push_speed = 1e20
	factory.explode(e, Vector2.ZERO)
	factory.debug_advance_time(0.0)
	assert_almost_eq(v.get_bullet_velocity(0) / 1e20, Vector2(0.85, -1.0), Vector2(1e-5, 1e-5), "its own flight and the push")
	assert_almost_eq(v.get_bullet_velocity(1) / 1e20, Vector2(0, 0.85), Vector2(1e-5, 1e-5), "a still one is pushed as hard")
	v.set_bullet_direction(0, Vector2.UP)
	v.set_bullet_speed(0, 3e38)
	var before := v.get_bullet_velocity(0)
	e.push_speed = 3e38
	factory.explode(e, Vector2.ZERO)
	factory.debug_advance_time(0.0)
	assert_eq(v.get_bullet_velocity(0), before, "more than a float holds: it flies on as it did")
	expect_no_errors("nobody called a setter")


## Who set it off and what it carries: readable in every handler it calls.
func test_a_handler_can_ask_whose_explosion_it_is() -> void:
	var target := _target(Vector2.ZERO)
	var tag := Resource.new()
	var heard: Array = []
	var note := func() -> void: heard.append([factory.get_explosion_source(), factory.get_explosion_custom_data()])
	factory.exploded.connect(func(_e: BulletExplosion2D, _at: Vector2) -> void: note.call())
	factory.explosion_hit.connect(func(_t: Object, _e: BulletExplosion2D, _at: Vector2, _d: float) -> void: note.call())
	target.damaged.connect(func(_amount: float, _source: Object) -> void: note.call())
	await idle(3)
	var e := _blast()
	factory.explode(e, Vector2.ZERO, 0.0, 1.0, Color.WHITE, 0, self, {"spell": 3})
	assert_true(factory.get_explosion_source() == null and factory.get_explosion_custom_data() == null, "none is going on")
	await idle(1)
	assert_eq(heard, [[self, {"spell": 3}], [self, {"spell": 3}], [self, {"spell": 3}]], "in all three")
	assert_true(factory.get_explosion_source() == null and factory.get_explosion_custom_data() == null, "over")
	heard.clear()
	e.custom_data = tag
	factory.explode(e, Vector2.ZERO)
	factory.explode(e, Vector2.ZERO, 0.0, 1.0, Color.WHITE, 0, null, 7)
	await idle(1)
	assert_eq([heard[0][1], heard[3][1]], [tag, 7], "its own, unless the call brings some")
	var freed := Node2D.new()
	heard.clear()
	factory.explode(_blast(), Vector2.ZERO, 0.0, 1.0, Color.WHITE, 0, freed)
	freed.free()
	await idle(1)
	assert_true(heard[0][0] == null, "whoever is gone is nobody")


func test_the_explosion_of_a_bullet_brings_its_custom_data() -> void:
	_target(Vector2(60, 0))
	var heard: Array = []
	factory.explosion_hit.connect(func(_t: Object, _e: BulletExplosion2D, _at: Vector2, _d: float) -> void: heard.append(factory.get_explosion_custom_data()))
	handle_events(factory)
	await idle(3)
	var mine := Resource.new()
	var special := Resource.new()
	var data := H.make_volley_data(1, 600.0, 30.0)
	data.collision_mask = 1
	data.damage = 0.0
	data.shared_bullets_custom_data = mine
	data.explosion = _blast(1.0, 40.0)
	data.explosion_triggers = 1 << EffectLayerData2D.EFFECT_ON_ANY_HIT
	for own: Resource in [null, special]:
		data.explosion.custom_data = own
		heard.clear()
		factory.spawn_volley(data)
		await idle(20)
		assert_eq(heard, [mine if own == null else own], "the bullet's, unless the explosion has some")


func test_a_preset_leaves_custom_data_alone() -> void:
	var e := BulletExplosion2D.new()
	var tag := Resource.new()
	e.custom_data = tag
	e.apply_preset(BulletExplosion2D.PRESET_FIREBALL)
	assert_same(e.custom_data, tag)
	assert_eq(e.get_matching_preset(), BulletExplosion2D.PRESET_FIREBALL, "still the preset")


func test_huge_scaled_explosion_hits_targets_and_clears_bullets() -> void:
	var target := _target(Vector2(100, 0))
	var data := H.make_volley_data(1, 0.0, 5.0)
	data.transforms = H.transforms_at([Vector2(100, 0)])
	factory.spawn_volley(data)
	await idle(3)
	var e := _blast(10.0, 1e38)
	e.bullet_response = BulletExplosion2D.BULLETS_CLEAR
	factory.explode(e, Vector2.ZERO, 0.0, 10.0)
	await idle(1)
	assert_eq(target.health, 90.0, "huge scaled blast still reaches targets")
	assert_eq(factory.get_active_bullet_count(), 0, "and clears bullets without error")
	expect_no_errors("huge scaled radius stays finite")


func test_explosion_pagination_keeps_excluded_targets_around_bullets() -> void:
	var targets: Array[BulletHurtbox2D] = []
	for i in 100:
		targets.append(_target(Vector2(i % 10, i / 10) * 4.0, 1, 8.0))
	# Bullet areas on layer 1 force BulletCrowd2D.intersect_shape to add bullet excludes
	# while find_targets_in_circle paginates past MAX_BLAST_HITS (64).
	var bdata := H.make_volley_data(10, 0.0, 5.0)
	bdata.collision_layer = 1
	bdata.collision_mask = 0
	var xforms: Array[Transform2D] = []
	for k in 10:
		xforms.append(Transform2D(0.0, Vector2(k * 2.0, 0.0)))
	bdata.transforms = xforms
	for _v in 8:
		factory.spawn_volley(bdata)
	await idle(3)
	factory.explode(_blast(10.0, 200.0), Vector2(20, 20), 0.0, 1.0, Color.WHITE, 1)
	await idle(1)
	assert_eq(targets.filter(func(h: BulletHurtbox2D) -> bool: return h.health == 90.0).size(), 100, "every target hit once across pages")
