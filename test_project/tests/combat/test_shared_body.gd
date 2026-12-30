extends BlastTest
## Several hurtboxes (weak points) and scripts' statuses on one body: whose
## flash and surface it wears, and that its guns follow what everybody's
## statuses say together, at every moment.


func _body(at := Vector2.ZERO) -> Sprite2D:
	var sprite := Sprite2D.new()
	sprite.texture = PlaceholderTexture2D.new()
	sprite.position = at
	add(sprite)
	return sprite


func _hurtbox(body: Node) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.max_health = 100.0
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	body.add_child(h)
	return h


func _slow(rate: float, duration := 0.0) -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = &"slow"
	s.duration_sec = duration
	s.fire_rate_scale = rate
	s.fade_sec = 0.0
	return s


## A gun that shoots ten times a second.
func _gun(body: Node) -> BulletSpawner2D:
	var gun := make_spawner(H.make_volley_data(1))
	gun.reparent(body)
	gun.shoot_interval_sec = 0.1
	watch_signals(gun)
	gun.set_shooting_enabled(true)
	return gun


## How often it shoots in the next second.
func _shots(gun: BulletSpawner2D) -> int:
	var before: int = get_signal_emit_count(gun, "volley_fired")
	await idle(60)
	return get_signal_emit_count(gun, "volley_fired") - before


func test_the_dead_no_longer_slow_the_guns() -> void:
	var body := _body()
	var h := _hurtbox(body)
	var gun := _gun(body)
	h.add_status(_slow(0.0))
	await idle(2)
	assert_eq(await _shots(gun), 0, "frozen")
	h.kill()
	assert_eq(h.get_fire_rate_scale(), 1.0, "it has no status any more")
	assert_between(await _shots(gun), 9, 11, "its guns neither")


func test_another_body_takes_the_slowness_along() -> void:
	var body := _body()
	var other := _body(Vector2(300, 0))
	var h := _hurtbox(body)
	var gun := _gun(body)
	var other_gun := _gun(other)
	h.add_status(_slow(0.0))
	await idle(2)
	h.body_path = h.get_path_to(other)
	await idle(2)
	assert_between(await _shots(gun), 9, 11, "the old body shoots again")
	assert_eq(await _shots(other_gun), 0, "the new one is frozen")


func test_a_gun_that_joins_or_leaves_a_frozen_body() -> void:
	var body := _body()
	var h := _hurtbox(body)
	h.add_status(_slow(0.0))
	await idle(2)
	var gun := _gun(body)
	await idle(2)
	assert_eq(await _shots(gun), 0, "it came later and is frozen too")
	gun.reparent(_body(Vector2(300, 0)))
	await idle(2)
	assert_between(await _shots(gun), 9, 11, "it left")


func test_all_statuses_of_a_body_count_for_its_guns() -> void:
	var body := _body()
	var head := _hurtbox(body)
	var tail := _hurtbox(body)
	var gun := _gun(body)
	head.add_status(_slow(0.5))
	tail.add_status(_slow(0.0, 0.5))
	await idle(2)
	assert_between(await _shots(gun), 1, 4, "half a second frozen, then half as fast")
	assert_between(await _shots(gun), 4, 6, "the head is still slow")
	factory.give_status(body, _slow(0.0))
	await idle(2)
	assert_eq(await _shots(gun), 0, "a script's status counts as well")
	factory.clear_status(body)
	head.clear_statuses()
	await idle(2)
	assert_between(await _shots(gun), 9, 11, "as before")


func test_a_burning_body_still_flashes() -> void:
	var body := _body()
	var head := _hurtbox(body)
	var tail := _hurtbox(body)
	var burning := BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)
	burning.duration_sec = 0.0
	head.add_status(burning)
	await idle(2)
	var fire := body.material
	assert_not_null(fire, "on fire")
	tail.take_damage(1.0)
	await idle(2)
	assert_ne(body.material, fire, "the newest is seen: the flash")
	assert_eq(tail.debug_get_painted_count(), 1, "painted")
	await idle(20)
	assert_eq(body.material, fire, "then the fire again")
	factory.give_status(body, BulletStatus2D.create_preset(BulletStatus2D.PRESET_FROZEN), 0.1)
	await idle(2)
	assert_ne(body.material, fire, "a script's status as well")
	head.clear_statuses()
	await idle(60)
	assert_null(body.material, "all gone, whoever went first")
	expect_warning_sequence([])
