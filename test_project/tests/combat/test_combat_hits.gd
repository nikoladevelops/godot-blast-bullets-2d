extends BlastTest
## Bullets and lasers against a BulletHurtbox2D without a line of game code:
## damage, statuses and explosions of the spawn data, what a handler may change
## before they land, modifiers, split children, the pool.


func _target(at: Vector2, health := 100.0) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.position = at
	h.max_health = health
	h.collision_layer = 8 | 4 # what the bullets and the lasers of H hit
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	add(h)
	return h


func _data(n := 1, damage := 3.0) -> BulletVolleyData2D:
	var data := H.make_volley_data(n, 600.0)
	data.damage = damage
	return data


func test_a_bullet_hurts_without_a_handler_and_without_a_warning() -> void:
	var h := _target(Vector2(100, 0))
	watch_signals(h)
	factory.spawn_volley(_data())
	await idle(30)
	assert_eq(h.health, 97.0, "once")
	expect_warning_sequence([], "a hurtbox needs no handler")
	assert_signal_emitted_with_parameters(h, "damaged", [3.0, null])


func test_the_spawner_is_the_source_and_its_signal_comes_first() -> void:
	var h := _target(Vector2(100, 0))
	var gun := make_spawner(_data(), BulletSpawner2D.PATTERN_FROM_HELPER_FAN, 1)
	var told: Array = []
	gun.area_entered.connect(func(target: Object, v: BulletVolley2D, _i: int) -> void: told.append([target, h.health, v.get_damage()]))
	watch_signals(h)
	gun.shoot_once()
	await idle(30)
	assert_eq(told, [[h, 100.0, 3.0]], "before the damage")
	assert_signal_emitted_with_parameters(h, "damaged", [3.0, gun])


func test_a_handler_may_change_what_lands() -> void:
	var h := _target(Vector2(100, 0))
	var how := [0]
	factory.area_entered.connect(func(_t: Object, v: BulletVolley2D, i: int) -> void:
		match how[0]:
			0: v.set_damage(50.0) # a critical hit
			1: v.disable_bullet(i) # it glances off
			2: h.make_invulnerable(1.0)
	)
	for k in 3:
		how[0] = k
		factory.spawn_volley(_data())
		await idle(30)
	assert_eq(h.health, 50.0, "only the critical one")
	assert_eq(factory.get_active_volleys().size(), 0, "each bullet was used up")
	how[0] = 3
	await idle(60)
	factory.spawn_volley(_data())
	await idle(30)
	assert_eq(h.health, 47.0, "a volley from the pool deals what its data says")


func test_statuses_and_piercing() -> void:
	var first := _target(Vector2(100, 0))
	var second := _target(Vector2(200, 0))
	var data := _data()
	data.bullet_max_collision_count = 2
	data.hit_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_POISONED), null]
	factory.spawn_volley(data)
	await idle(40)
	for h: BulletHurtbox2D in [first, second]:
		assert_true(h.has_status(&"poisoned"), "poisoned")
		assert_lt(h.health, 97.1, "and hit")


func test_explosions_of_bullets() -> void:
	var hit := _target(Vector2(100, 0))
	var beside := _target(Vector2(100, 60))
	var data := _data()
	var e := BulletExplosion2D.new()
	e.radius = 80.0
	e.damage = 10.0
	e.damage_falloff = 0.0
	data.explosion = e
	watch_signals(factory)
	factory.spawn_volley(data)
	await idle(30)
	assert_eq([hit.health, beside.health], [87.0, 90.0], "the hit and the blast")
	assert_signal_emit_count(factory, "exploded", 1)
	data.explosion_triggers = 1 << EffectLayerData2D.EFFECT_ON_LIFETIME_OVER
	data.max_life_time = 0.05
	factory.spawn_volley(data)
	await idle(10)
	assert_signal_emit_count(factory, "exploded", 2, "burnt out in the air")
	var v := factory.spawn_volley(_data(3))
	assert_eq(v.all_bullets_explode(), 0, "nothing to blow up with")
	expect_error("all_bullets_explode: these bullets have no explosion (BulletVolleyData2D.explosion or set_explosion), nothing changed.")
	v.set_explosion(e)
	assert_true(v.explode_bullet(1), "by hand")
	assert_eq(v.all_bullets_explode(), 2, "and the rest")
	await idle(1)
	assert_signal_emit_count(factory, "exploded", 5)


func test_only_its_own_triggers() -> void:
	var data := BulletVolleyData2D.new()
	assert_false(is_editor_visible(data, &"explosion_triggers"), "no explosion, no question")
	data.explosion = BulletExplosion2D.new()
	assert_true(is_editor_visible(data, &"explosion_triggers"), "now it matters")
	data.explosion_triggers = 1 << EffectLayerData2D.EFFECT_ON_SPAWN
	expect_error("BulletVolleyData2D: explosion_triggers holds an unknown trigger, keeping the old value.")
	assert_eq(data.explosion_triggers, 1 << EffectLayerData2D.EFFECT_ON_ANY_HIT, "on every hit")
	data.damage = -1.0
	expect_error("BulletVolleyData2D: damage must be finite and >= 0, keeping the old value.")
	var laser := LaserData2D.new()
	laser.explosion_triggers = 1
	expect_error("LaserData2D: explosion_triggers holds an unknown trigger, keeping the old value.")


func test_modifiers_scale_the_damage_the_statuses_and_the_blast() -> void:
	var h := _target(Vector2(100, 0))
	var data := _data()
	var e := BulletExplosion2D.new()
	e.damage = 10.0
	e.damage_falloff = 0.0
	data.explosion = e
	var burn := BulletStatus2D.new()
	burn.status_name = &"burn"
	burn.duration_sec = 0.5
	burn.damage_per_sec = 4.0
	data.hit_statuses = [burn]
	var gun := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_FAN, 1)
	var twice := BulletModifiers2D.new()
	twice.damage_scale = 2.0
	gun.modifiers = [twice]
	gun.shoot_once()
	await idle(60)
	assert_almost_eq(h.health, 100.0 - 2.0 * (3.0 + 10.0 + 2.0), 0.001, "all of it twice")
	assert_eq(data.damage, 3.0, "the game's own data is untouched")
	twice.damage_scale = 0.0
	h.health = 100.0
	gun.shoot_once()
	await idle(60)
	assert_eq(h.health, 100.0, "nothing at all")
	twice.damage_scale = -1.0
	expect_error("BulletModifiers2D: damage_scale must be finite and >= 0, keeping the old value.")


func test_a_laser_hurts_every_interval() -> void:
	var h := _target(Vector2(100, 0))
	var data := H.make_laser(0.0, 0.0, 1.0)
	data.collision_mask = 4
	data.damage = 2.0
	data.hit_interval_sec = 0.25
	data.hit_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_SHOCKED)]
	watch_signals(h)
	await idle(3)
	var laser := factory.spawn_laser(data, [Transform2D()])
	laser.damage_scale = 2.0
	await idle(40)
	assert_eq(get_signal_emit_count(h, "damaged") >= 3, true, "again and again")
	assert_true(h.has_status(&"shocked"), "shocked")
	assert_eq(get_signal_parameters(h, "damaged", 0)[0], 4.0 * h.get_damage_taken_now(), "scaled for this one")
	await idle(60)
	var plain := factory.spawn_laser(data, [Transform2D()])
	assert_eq(plain.damage_scale, 1.0, "the next one from the pool starts over")


func test_a_laser_explodes_where_it_hits() -> void:
	var h := _target(Vector2(100, 0))
	var data := H.make_laser(0.0, 0.0, 0.5)
	data.collision_mask = 4
	data.damage = 0.0
	var e := BulletExplosion2D.new()
	e.damage = 5.0
	e.damage_falloff = 0.0
	data.explosion = e
	await idle(3)
	var at: Array = []
	factory.exploded.connect(func(_e: BulletExplosion2D, where: Vector2) -> void: at.append(where))
	factory.spawn_laser(data, [Transform2D()])
	await idle(40)
	assert_eq(at.size(), 1, "one contact, one blast")
	assert_almost_eq(at[0], Vector2(100, 0), Vector2(0.01, 0.01), "at the hit, like laser_hit")
	assert_eq(h.health, 95.0)


func test_laser_modifiers_scale_the_damage() -> void:
	var h := _target(Vector2(100, 0))
	var gun := LaserSpawner2D.new()
	gun.shooting_enabled = false
	gun.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_FAN
	gun.helper_bullets_amount = 1
	var data := H.make_laser(0.0, 0.0, 0.2)
	data.collision_mask = 4
	data.damage = 2.0
	gun.laser_data = data
	var more := LaserModifiers2D.new()
	more.damage_scale = 3.0
	gun.modifiers = [more]
	add(gun)
	await idle(3)
	gun.shoot_once()
	await idle(30)
	assert_eq(h.health, 94.0, "three times two")


func test_a_huge_damage_scale_of_a_laser_stays_huge() -> void:
	var h := _target(Vector2(100, 0))
	var data := H.make_laser(0.0, 0.0, 0.1)
	data.collision_mask = 4
	data.damage = 1.0
	var twice := LaserModifiers2D.new()
	twice.damage_scale = 2.0
	var huge := LaserModifiers2D.new()
	huge.damage_scale = 3.0e38
	await idle(3)
	var laser := factory.spawn_laser(data, [Transform2D()])
	laser.damage_scale = 2.0
	laser.set_modifiers([huge])
	await idle(10)
	assert_eq(h.health, 0.0, "its own scale times the modifier, past the largest number")
	h.revive()
	laser = factory.spawn_laser(data, [Transform2D()])
	laser.set_modifiers([twice, huge])
	await idle(10)
	assert_eq(h.health, 0.0, "two modifiers, past the largest number")


func test_huge_damage_modifiers_of_bullets_stay_huge() -> void:
	var h := _target(Vector2(100, 0))
	var gun := make_spawner(_data(1, 1.0), BulletSpawner2D.PATTERN_FROM_HELPER_FAN, 1)
	var twice := BulletModifiers2D.new()
	twice.damage_scale = 2.0
	var huge := BulletModifiers2D.new()
	huge.damage_scale = 3.0e38
	gun.modifiers = [twice, huge]
	await idle(3)
	gun.shoot_once()
	await idle(30)
	assert_eq(h.health, 0.0)


func test_split_children_deal_the_same() -> void:
	var h := _target(Vector2(200, 0))
	var data := _data()
	var stage := BulletSplitStage2D.new()
	stage.split_after_sec = 0.1
	stage.count = 3
	stage.spread_degrees = 0.0
	stage.split_on_hit = false
	var split := BulletSplitData2D.new()
	split.stages = [stage]
	var v := factory.spawn_volley(data)
	v.split_set_data(split, data)
	await idle(40)
	assert_eq(h.health, 91.0, "three children, three damage each")


func test_a_dead_one_lets_bullets_through() -> void:
	var h := _target(Vector2(100, 0), 3.0)
	var behind := _target(Vector2(200, 0))
	factory.spawn_volley(_data())
	await idle(30)
	assert_true(h.is_dead())
	factory.spawn_volley(_data())
	await idle(40)
	assert_eq(behind.health, 97.0, "the next one flies on")


func test_the_pool_keeps_nothing_of_it() -> void:
	var data := _data()
	var e := BulletExplosion2D.new()
	var s := BulletStatus2D.new()
	data.explosion = e
	data.hit_statuses = [s]
	var gone: WeakRef = weakref(e)
	var v := factory.spawn_volley(data)
	v.clear_all_bullets()
	await idle(2)
	data = null
	e = null
	assert_null(gone.get_ref(), "let go")
	assert_eq(v.get_damage(), 1.0, "plain again")


func test_it_is_hit_where_it_stands_now() -> void:
	var h := _target(Vector2(100, 300))
	await idle(5)
	h.position = Vector2(100, 0) # (its physics body once stayed behind)
	await idle(2)
	factory.spawn_volley(_data())
	await idle(30)
	assert_eq(h.health, 97.0, "where it went")
