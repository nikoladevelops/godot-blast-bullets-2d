extends BlastTest
## Bodies with several hurtboxes, guns, lasers, explosions and scripts' statuses
## fight for two minutes while handlers free, revive, move and re-equip them at
## the worst moments. Nothing breaks, nothing is left over, and whoever is
## healthy in the end looks and shoots as at the start.

const FRAMES := 7200

var rng := RandomNumberGenerator.new()
var bodies: Array[Sprite2D] = []
var statuses: Array[BulletStatus2D] = []
var explosions: Array[BulletExplosion2D] = []
var materials: Array[Material] = [] # bare, a shader that calls bb_status(), another one
var calm := false # nobody meddles any more
var done := {} # what the handlers did, to see that they did it
var problems: Array[String] = []


func before_each() -> void:
	await super()
	rng.seed = 20261230
	seed(1)
	factory.debug_seed_cosmetic_rng(1)
	bodies.clear()
	problems.clear()
	done.clear()
	calm = false
	statuses.clear()
	for preset in [BulletStatus2D.PRESET_BURNING, BulletStatus2D.PRESET_FROZEN, BulletStatus2D.PRESET_SHOCKED, BulletStatus2D.PRESET_POISONED]:
		var s := BulletStatus2D.create_preset(preset)
		s.duration_sec = 0.4
		statuses.append(s)
	explosions.clear()
	for preset in [BulletExplosion2D.PRESET_FIREBALL, BulletExplosion2D.PRESET_SHOCKWAVE, BulletExplosion2D.PRESET_FROST_NOVA]:
		explosions.append(BulletExplosion2D.create_preset(preset))
	var calling := ShaderMaterial.new()
	calling.shader = Shader.new()
	calling.shader.code = "shader_type canvas_item;\n#include \"res://addons/blastbullets2d/shaders/status_surface.gdshaderinc\"\nvoid fragment() { COLOR = bb_status(COLOR, UV); }\n"
	materials = [null, calling, CanvasItemMaterial.new()]


func _any(list: Array) -> Variant:
	return list[rng.randi() % list.size()]


## Its own material, shared with others.
func _dress(body: Sprite2D) -> void:
	body.material = _any(materials)
	body.set_meta("own", [body.material])


## A picture with two weak points and a gun.
func _make_body() -> Sprite2D:
	var body := Sprite2D.new()
	body.texture = PlaceholderTexture2D.new()
	body.position = Vector2(rng.randf_range(0, 500), rng.randf_range(0, 300))
	_dress(body)
	for k in 2:
		var h := BulletHurtbox2D.new()
		h.name = "Part%d" % k
		h.time_scale = [0.5, 1.5][k]
		h.position = Vector2(20 * k, 0)
		h.max_health = 12.0
		h.collision_layer = 8
		h.collision_mask = 8 if k == 0 else 0
		h.touch_damage = 1.0
		h.health_bar_enabled = true
		h.invulnerable_sec = 0.05
		h.on_death = _any([BulletHurtbox2D.DEATH_NOTHING, BulletHurtbox2D.DEATH_FREE_BODY, BulletHurtbox2D.DEATH_HIDE_BODY])
		h.death_explosion = _any(explosions)
		if k == 0:
			h.start_statuses = [_any(statuses)]
		body.add_child(h)
		h.blocked.connect(func(_a: float, _s: Object) -> void: _meddle(body))
		h.damaged.connect(func(_a: float, _s: Object) -> void: _meddle(body))
		h.died.connect(func(_s: Object) -> void: _meddle(body))
		h.status_started.connect(func(_s: BulletStatus2D) -> void: _meddle(body))
		h.status_ended.connect(func(_s: BulletStatus2D) -> void: _meddle(body))
		h.touched.connect(func(_o: BulletHurtbox2D) -> void: _meddle(body))
	var data := H.make_volley_data(1, 220.0, 1.5)
	data.collision_mask = 8
	data.hit_statuses = [_any(statuses)]
	data.explosion = _any(explosions)
	var gun := BulletSpawner2D.new()
	gun.name = "Gun"
	gun.spawn_data = data
	gun.helper_bullets_amount = 5
	gun.helper_ring_radius = 40.0
	gun.shoot_interval_sec = 0.35
	body.add_child(gun)
	add(body)
	bodies.append(body)
	return body


## What a game's handler may do, now and then.
func _meddle(body: Sprite2D) -> void:
	if calm or rng.randf() > 0.12 or not is_instance_valid(body) or body.is_queued_for_deletion():
		return
	var part := body.get_node_or_null("Part%d" % (rng.randi() % 2)) as BulletHurtbox2D
	if part == null:
		return
	var what := rng.randi() % 14
	done[what] = done.get(what, 0) + 1
	match what:
		0: body.queue_free()
		1: part.kill()
		2: part.revive()
		3: part.clear_statuses()
		4: part.max_health = rng.randf_range(2.0, 20.0)
		5: part.body_path = NodePath("") if part.body_path != NodePath("") else part.get_path()
		6: factory.give_status(body, _any(statuses), rng.randf_range(0.0, 0.5))
		7: factory.clear_status(body)
		8: factory.explode(_any(explosions), body.global_position, 0.0, 1.0, Color.WHITE, 0, part)
		9: factory.give_status_in_circle(body.global_position, 80.0, _any(statuses))
		10: factory.debug_free_like_release(part)
		12: _dress(body)
		13:
			part.hit_filter = Callable() if part.hit_filter.is_valid() else func(amount: float, _source: Object) -> float:
				_meddle(body)
				return amount * _any([0.0, 0.5, 1.0, 3.0])
		11:
			var other: Variant = _any(bodies)
			if is_instance_valid(other) and other != body and not other.has_node("Guest"):
				var guest := body.get_node_or_null("Gun")
				if guest != null:
					guest.name = "Guest"
					guest.reparent.call_deferred(other)


func _check() -> void:
	for v in factory.find_children("*", "BulletVolley2D", true, false):
		var bad: String = v.debug_check_invariants()
		if bad != "" and problems.size() < 10:
			problems.append(bad)
	for body in bodies:
		if is_instance_valid(body):
			for h in body.find_children("Part*", "BulletHurtbox2D", true, false):
				if (h.health < 0.0 or h.health > h.max_health or h.is_dead() != (h.health <= 0.0)) and problems.size() < 10:
					problems.append("health %s of %s, dead %s" % [h.health, h.max_health, h.is_dead()])


func test_two_minutes_of_meddling() -> void:
	var crowd: Array[BulletActor2D] = []
	for i in 6:
		var actor := BulletActor2D.new()
		actor.separation_radius = 12.0
		actor.separation_strength = 180.0 + i * 10
		actor.collision_layer = 0
		actor.time_scale = 0.5 + 0.25 * i
		crowd.append(actor)
		add(actor)
	for frame in FRAMES:
		if frame % 20 == 0:
			bodies = bodies.filter(func(b: Variant) -> bool: return is_instance_valid(b) and not b.is_queued_for_deletion())
			if bodies.size() < 8:
				_make_body()
			if frame % 1200 == 1180: # a level is left: nothing of it may be missed
				factory.reset()
		if frame % 60 == 0:
			for actor in crowd:
				if not actor.position.is_finite():
					problems.append("non-finite crowd position")
				actor.position = Vector2.ZERO
			_check()
		await idle(1)
	expect_no_errors("meddling")
	assert_eq(problems, [] as Array[String], "invariants")
	assert_eq(done.size(), 14, "every kind of meddling happened: %s" % str(done))
	# Whoever is left gets well.
	calm = true
	for body in bodies:
		if is_instance_valid(body):
			for part in body.find_children("Part*", "BulletHurtbox2D", true, false):
				part.start_statuses = []
				part.revive()
				part.clear_statuses()
				part.touch_damage = 0.0
				part.collision_layer = 0
			for gun in body.find_children("*", "BulletSpawner2D", true, false):
				gun.spawn_data = H.make_volley_data(1, 100.0, 0.5)
			factory.clear_status(body)
	factory.clear_active_bullets()
	await idle(90)
	var looked_at := 0
	for body in bodies:
		if is_instance_valid(body) and not body.is_queued_for_deletion():
			looked_at += 1
			if body.material != body.get_meta("own")[0]:
				problems.append("%s still wears a status" % body.name)
			var head: Variant = RenderingServer.canvas_item_get_instance_shader_parameter(body.get_canvas_item(), "bb_status_head")
			if head is Vector4 and head != Vector4.ZERO:
				problems.append("%s still has the numbers of one" % body.name)
			for part in body.find_children("Part*", "BulletHurtbox2D", true, false):
				if not part.debug_get_paint().is_empty():
					problems.append("%s is still painted" % body.name)
			for gun in body.find_children("*", "BulletSpawner2D", true, false):
				var shots := [0]
				gun.volley_fired.connect(func(_v: BulletVolley2D, _n: int) -> void: shots[0] += 1)
				await idle(70)
				if shots[0] < 3:
					problems.append("%s of %s still slow: %d shots" % [gun.name, body.name, shots[0]])
	assert_eq(problems, [] as Array[String], "all well again")
	assert_gt(looked_at, 2, "somebody was left")
	expect_no_errors("the end")
