extends BlastTest
## BulletHurtbox2D.hit_filter: a function of the game decides what a hit does
## before it counts (critical hits, armor, shields): asked once per hit, never
## for statuses; blocked hits hurt nobody and give nothing.


func _box(health := 100.0) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.max_health = health
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	return add(h) as BulletHurtbox2D


func _ice() -> BulletStatus2D:
	return BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN)


func test_it_changes_what_a_hit_does() -> void:
	var h := _box()
	var asked: Array = []
	h.damage_taken_scale = 2.0
	h.hit_filter = func(amount: float, source: Object) -> float:
		asked.append([amount, source])
		return amount * 3.0
	watch_signals(h)
	assert_eq(h.take_damage(5.0, self), 30.0, "three times, then what it takes more anyway")
	assert_eq(asked, [[5.0, self]], "once, with the damage as it came")
	assert_signal_emitted_with_parameters(h, "damaged", [30.0, self])
	assert_signal_not_emitted(h, "blocked")
	h.hit_filter = Callable()
	assert_eq(h.take_damage(5.0), 10.0, "without one")


func test_a_blocked_hit_does_nothing_but_say_so() -> void:
	var h := _box()
	h.invulnerable_sec = 1.0
	h.hit_filter = func(_amount: float, _source: Object) -> int: return 0
	watch_signals(h)
	assert_eq(h.take_damage(5.0, self), 0.0)
	assert_signal_emitted_with_parameters(h, "blocked", [5.0, self])
	assert_signal_not_emitted(h, "damaged")
	assert_signal_not_emitted(h, "health_changed")
	assert_false(h.is_invulnerable(), "it was no hit")
	assert_eq(h.health, 100.0)


func test_a_blocked_explosion_gives_no_status() -> void:
	var h := _box()
	await idle(3)
	var e := BulletExplosion2D.new()
	e.damage = 4.0
	e.statuses = [_ice()]
	for answer: float in [0.0, 1.0]:
		h.hit_filter = func(amount: float, _source: Object) -> float: return amount * answer
		factory.explode(e, Vector2.ZERO)
		await idle(1)
		assert_eq(h.has_status(&"frozen"), answer > 0.0, "answer %s" % answer)
	assert_lt(h.health, 100.0, "the second one hurt")


func test_a_hit_without_damage_gives_its_statuses_unless_refused() -> void:
	var h := _box()
	await idle(3)
	var e := BulletExplosion2D.new()
	e.statuses = [_ice()]
	watch_signals(h)
	h.hit_filter = func(_amount: float, _source: Object) -> float: return -1.0
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_false(h.has_status(&"frozen"), "below 0 refuses even that")
	assert_signal_emitted_with_parameters(h, "blocked", [0.0, null])
	h.hit_filter = func(amount: float, _source: Object) -> float: return amount * 0.5
	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_true(h.has_status(&"frozen"), "half of nothing is no refusal")


func test_only_hits_are_asked_about() -> void:
	var h := _box()
	var asked := [0]
	h.hit_filter = func(_amount: float, _source: Object) -> float:
		asked[0] += 1
		return 0.0
	var fire := BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)
	h.add_status(fire)
	await idle(30)
	assert_lt(h.health, 100.0, "it burns all the same")
	h.make_invulnerable(1.0)
	h.take_damage(5.0)
	h.make_invulnerable(0.0)
	h.take_damage(0.0)
	h.health = 50.0
	h.kill()
	h.take_damage(5.0)
	assert_eq([asked[0], h.is_dead()], [0, true], "never asked")


func test_an_answer_that_is_no_number_counts_in_full_and_is_told_once() -> void:
	var h := _box()
	var text := "BulletHurtbox2D: hit_filter must return a finite number (how much of the damage gets through), the hit counts in full."
	for bad: Variant in [null, "no", NAN, INF, Vector2.ONE]:
		h.health = 100.0
		h.hit_filter = func(_amount: float, _source: Object) -> Variant: return bad
		assert_eq([h.take_damage(5.0), h.take_damage(5.0)], [5.0, 5.0], str(bad))
		expect_error_sequence([text])


func test_a_filter_whose_owner_is_gone_is_none() -> void:
	var h := _box()
	var shield := FilterOwner.new()
	h.hit_filter = shield.stop_it
	assert_eq(h.take_damage(5.0), 0.0, "it stops them")
	shield.free()
	assert_eq(h.take_damage(5.0), 5.0, "nobody does any more")
	assert_false(&"hit_filter" in h.get_property_list().filter(func(p: Dictionary) -> bool: return p.usage & PROPERTY_USAGE_STORAGE).map(func(p: Dictionary) -> StringName: return p.name), "never saved")


class FilterOwner extends Node:
	func stop_it(_amount: float, _source: Object) -> float:
		return 0.0


## What a filter may do to the one it is asked about.
func test_a_filter_may_do_anything() -> void:
	for what in 6:
		var h := _box()
		var other := _box()
		h.start_statuses = []
		h.hit_filter = func(amount: float, _source: Object) -> float:
			match what:
				0: h.free()
				1: h.queue_free()
				2: h.kill()
				3: h.take_damage(1.0) # not asked again: no endless loop
				4: h.hit_filter = Callable()
				5: h.get_parent().remove_child(h)
			return amount
		h.collision_mask = 0
		await idle(2)
		var e := BulletExplosion2D.new()
		e.damage = 4.0
		e.statuses = [_ice()]
		factory.explode(e, Vector2.ZERO)
		await idle(2)
		assert_eq(other.health, 95.0, "%d: the others are hit as ever (4, frozen a quarter more)" % what)
		match what:
			0, 1: assert_false(is_instance_valid(h), "%d: gone" % what)
			2: assert_true(h.is_dead() and not h.has_status(&"frozen"))
			3: assert_eq(h.health, 94.0)
			4: assert_eq(h.health, 95.0)
			5: h.free()
		if is_instance_valid(h):
			h.queue_free()
		other.queue_free()
		await idle(1)


func test_bullets_ask_it_too() -> void:
	var h := _box()
	h.position = Vector2(60, 0)
	handle_events(factory)
	await idle(3)
	h.hit_filter = func(amount: float, _source: Object) -> float: return amount * 10.0
	var data := H.make_volley_data(1, 600.0, 30.0)
	data.collision_mask = 1
	data.damage = 2.0
	factory.spawn_volley(data)
	await idle(20)
	assert_eq(h.health, 80.0)


func test_overflowing_damage_stays_finite_and_lethal() -> void:
	var h := _box(100.0)
	h.damage_taken_scale = 2.0
	h.hit_filter = func(_amount: float, _source: Object) -> float: return 1.0e308
	watch_signals(h)
	assert_eq(h.take_damage(5.0, self), 100.0, "filter * damage_taken_scale overflow stays lethal")
	assert_true(h.is_dead())
	assert_eq(h.health, 0.0)
	assert_signal_emitted_with_parameters(h, "damaged", [100.0, self])

	var immune := _box(50.0)
	immune.position = Vector2(-500, 0)
	immune.damage_taken_scale = 0.0
	immune.hit_filter = func(_amount: float, _source: Object) -> float: return 1.0e308
	assert_eq(immune.take_damage(5.0, self), 0.0, "zero scale still blocks huge damage")
	assert_false(immune.is_dead())

	var amp_target := _box(50.0)
	amp_target.damage_taken_scale = 1.0e38
	var amp := BulletStatus2D.new()
	amp.status_name = &"amp"
	amp.duration_sec = 0.0
	amp.max_stacks = 8
	amp.damage_taken_scale = 1.0e38
	for _i in range(8):
		amp_target.add_status(amp)
	assert_true(is_finite(amp_target.get_damage_taken_now()), "damage_taken_now stays finite on scale overflow")
	assert_eq(amp_target.take_damage(1.0e38, self), 50.0, "scale overflow still kills")
	assert_true(amp_target.is_dead())

	var bullet_target := _box(100.0)
	bullet_target.position = Vector2(60, 0)
	handle_events(factory)
	await idle(3)
	var data := H.make_volley_data(1, 600.0, 30.0)
	data.collision_mask = 1
	data.damage = 20.0
	var volley := factory.spawn_volley(data)
	volley.set_damage_scale(1.0e38)
	await idle(20)
	assert_true(bullet_target.is_dead(), "bullet damage * damage_scale past real_t max stays lethal")

	var blast_target := _box(50.0)
	blast_target.position = Vector2(500, 0)
	blast_target.damage_taken_scale = 2.0
	blast_target.hit_filter = func(_amount: float, _source: Object) -> float: return 1.0e308
	await idle(3)
	var e := BulletExplosion2D.new()
	e.damage = 1.0e38
	e.radius = 60.0
	e.damage_falloff = 0.0
	var blast_damages: Array = []
	factory.explosion_hit.connect(func(_t: Object, _e: BulletExplosion2D, _at: Vector2, dmg: float) -> void: blast_damages.append(dmg))
	factory.explode(e, Vector2(500, 0))
	await idle(1)
	assert_true(blast_target.is_dead(), "overflowing explosion stays lethal")
	assert_eq(blast_damages.size(), 1)
	assert_true(is_finite(blast_damages[0]), "explosion_hit damage stays finite")


func test_null_only_statuses_count_as_nothing() -> void:
	var h := _box(100.0)
	h.position = Vector2(80, 0)
	h.collision_layer = 8 | 4 | 1
	var filter_calls := [0]
	h.hit_filter = func(amount: float, _source: Object) -> float:
		filter_calls[0] += 1
		return amount + 10.0
	watch_signals(h)
	handle_events(factory)
	await idle(3)

	# 1. Bullet with 0 damage and [null] statuses.
	var data := H.make_volley_data(1, 600.0, 30.0)
	data.collision_mask = 1
	data.damage = 0.0
	data.hit_statuses = [null]
	factory.spawn_volley(data)
	await idle(15)
	assert_eq(filter_calls[0], 0, "bullet [null] statuses must not invoke hit_filter")
	assert_eq(h.health, 100.0)

	# 2. Laser with 0 damage and [null] statuses.
	var laser_data := H.make_laser(0.0, 0.0, 0.2)
	laser_data.collision_mask = 4
	laser_data.damage = 0.0
	laser_data.hit_statuses = [null]
	factory.spawn_laser(laser_data, [Transform2D()])
	await idle(15)
	assert_eq(filter_calls[0], 0, "laser [null] statuses must not invoke hit_filter")
	assert_eq(h.health, 100.0)

	# 3. Explosion with 0 damage and [null] statuses.
	var e := BulletExplosion2D.new()
	e.damage = 0.0
	e.radius = 60.0
	e.statuses = [null]
	var blast_hits := [0]
	factory.explosion_hit.connect(func(_t: Object, _e: BulletExplosion2D, _at: Vector2, _dmg: float) -> void: blast_hits[0] += 1)
	factory.explode(e, Vector2(80, 0))
	await idle(2)
	assert_eq(blast_hits[0], 0, "explosion [null] statuses must not emit explosion_hit")
	assert_eq(filter_calls[0], 0, "explosion [null] statuses must not invoke hit_filter")

	# 4. Touch hurtbox with 0 touch_damage and [null] touch_statuses.
	var toucher := _box(100.0)
	toucher.position = Vector2(80, 0)
	toucher.collision_mask = 1
	toucher.touch_damage = 0.0
	toucher.touch_statuses = [null]
	toucher.touch_interval_sec = 0.05
	watch_signals(toucher)
	await idle(10)
	assert_signal_emit_count(toucher, "touched", 0, "touch [null] statuses must not emit touched")
	assert_eq(filter_calls[0], 0, "touch [null] statuses must not invoke hit_filter")

	# 5. Setup warning for death_explosion with 0 damage and [null] statuses.
	var warned := _box(100.0)
	warned.collision_mask = 0
	var de := BulletExplosion2D.new()
	de.damage = 0.0
	de.statuses = [null]
	de.collision_mask = 0
	warned.death_explosion = de
	var warnings := warned.get_setup_warnings()
	var has_blast_warning := false
	for w: String in warnings:
		if "death_explosion hurts nobody" in w:
			has_blast_warning = true
	assert_false(has_blast_warning, "death_explosion with only [null] statuses needs no target warning")
