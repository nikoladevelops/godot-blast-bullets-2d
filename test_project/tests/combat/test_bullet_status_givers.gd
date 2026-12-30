extends BlastTest
## Every giver that puts BulletStatus2D on bullets in flight:
## BulletFactory2D.give_status_in_circle, BulletExplosion2D (BULLETS_GET_STATUSES),
## BulletZone2D.bullet_status (Let Through, Reflect, once per visit, inspector),
## and BulletClash2D.gives_statuses (both sides, durability, bounce, beams,
## and clash area bombs).


func _status(status_name: StringName, duration := 2.0, pace := 0.0) -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = status_name
	s.duration_sec = duration
	s.speed_scale = pace
	return s


func _still_volley(positions: Array[Vector2], mask_layer := 3) -> BulletVolley2D:
	var d := H.make_still_data(positions.size())
	d.transforms = H.transforms_at(positions)
	d.set_collision_mask_from_array([mask_layer])
	d.collision_shape = H.make_circle_shape(6.0)
	return factory.spawn_volley(d)


func _flying_volley(positions: Array[Vector2], speed := 120.0, mask_layer := 3) -> BulletVolley2D:
	var d := H.make_volley_data(positions.size(), speed, 10.0)
	d.transforms = H.transforms_at(positions)
	d.set_collision_mask_from_array([mask_layer])
	d.collision_shape = H.make_circle_shape(6.0)
	return factory.spawn_volley(d)


func test_give_status_in_circle_respects_circle_mask_and_refusals() -> void:
	assert_has_method(factory, "give_status_in_circle")
	var v1 := _still_volley([Vector2(0, 0), Vector2(50, 0), Vector2(51, 0)], 3) # layer 3 -> bit 4
	var v2 := _still_volley([Vector2(10, 0)], 4) # layer 4 -> bit 8
	var ice := _status(&"ice", 3.0, 0.0)

	# Refusals
	assert_eq(factory.give_status_in_circle(Vector2(NAN, 0), 50.0, ice), 0)
	expect_error("give_status_in_circle: center must be finite and radius a finite number >= 0.")
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, -1.0, ice), 0)
	expect_error("give_status_in_circle: center must be finite and radius a finite number >= 0.")
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, ice, -1), 0)
	expect_error("give_status_in_circle: can_hit_mask must be between 0 and 4294967295 (0 matches everything).")
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, null), 0)
	expect_error("BulletFactory2D.give_status_in_circle: status is null, nothing changed.")
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, ice, 0, INF), 0)
	expect_error("BulletFactory2D.give_status_in_circle: duration_sec and strength must be finite, strength >= 0, nothing changed.")
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, ice, 0, -1.0, -0.5), 0)
	expect_error("BulletFactory2D.give_status_in_circle: duration_sec and strength must be finite, strength >= 0, nothing changed.")
	var dead := Node2D.new()
	dead.free()
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, ice, 0, -1.0, 1.0, dead), 0)
	expect_error("BulletFactory2D.give_status_in_circle: source must be a Object or null (a freed object is neither), nothing changed.")

	# Edge-inclusive circle + mask filter (only bit 4)
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, ice, 4, 1.5), 2, "0 and 50 px included, 51 px and mask-8 skipped")
	assert_true(v1.bullet_has_status(0, &"ice"))
	assert_true(v1.bullet_has_status(1, &"ice"))
	assert_almost_eq(v1.bullet_get_status_time_left(0, &"ice"), 1.5, 0.001)
	assert_false(v1.bullet_has_status(2, &"ice"))
	assert_false(v2.bullet_has_status(0, &"ice"))

	# Mask 0 matches all
	var burn := _status(&"burn", 2.0, 0.5)
	assert_eq(factory.give_status_in_circle(Vector2.ZERO, 50.0, burn, 0), 3, "all 3 bullets in circle")
	assert_true(v2.bullet_has_status(0, &"burn"))


func test_explosion_bullets_get_statuses_applies_by_radius_and_mask() -> void:
	var v1 := _still_volley([Vector2(30, 0), Vector2(120, 0)], 3) # bit 4
	var v2 := _still_volley([Vector2(30, 0)], 4) # bit 8
	var ice := _status(&"ice", 2.0, 0.0)
	var slow := _status(&"slow", 2.0, 0.5)
	var e := BulletExplosion2D.new()
	e.radius = 80.0
	e.bullet_response = BulletExplosion2D.BULLETS_GET_STATUSES
	e.bullet_mask = 4
	e.statuses = [ice, slow]

	factory.explode(e, Vector2.ZERO)
	await idle(1)
	assert_true(v1.bullet_has_status(0, &"ice"), "inside radius and matching mask")
	assert_true(v1.bullet_has_status(0, &"slow"), "gets every status in explosion.statuses")
	assert_false(v1.bullet_has_status(1, &"ice"), "outside radius")
	assert_false(v2.bullet_has_status(0, &"ice"), "wrong bullet_mask")

	# Mask 0 hits every bullet; damage_radius and scale apply
	e.bullet_mask = 0
	e.damage_radius = 65.0
	factory.explode(e, Vector2.ZERO, 0.0, 2.0) # reach = 130
	await idle(1)
	assert_true(v1.bullet_has_status(1, &"ice"), "scaled damage_radius reaches 120 px")
	assert_true(v2.bullet_has_status(0, &"ice"), "mask 0 reaches all bullets")


func test_zone_bullet_status_let_through_once_per_visit_and_order() -> void:
	var zone := make_zone(Vector2(60, 0), 30.0, BulletZone2D.RESPONSE_LET_THROUGH)
	var slow := _status(&"zone_slow", 5.0, 0.5)
	slow.stacking = BulletStatus2D.STACKING_ADD_STACK
	slow.max_stacks = 5
	zone.bullet_status = slow

	var order: Array = []
	zone.bullets_entered.connect(func(_v: BulletVolley2D, _idx: PackedInt32Array, _pos: PackedVector2Array) -> void:
		order.append("entered"))
	factory.bullet_status_started.connect(func(_v: BulletVolley2D, _i: int, s: BulletStatus2D) -> void:
		order.append("status:" + str(s.status_name)))

	var v := _flying_volley([Vector2(0, 0)], 180.0) # 3 px/tick -> takes ~20 ticks to cross 60 px zone
	await idle(15) # enters around tick 9, still inside
	assert_true(v.bullet_has_status(0, &"zone_slow"), "got status on entering")
	assert_eq(v.bullet_get_status_stacks(0, &"zone_slow"), 1, "only once during the whole visit")
	assert_eq(order, ["entered", "status:zone_slow"], "status arrives after the zone's own signal")

	# Fly all the way through and out (exits around x=90)
	await idle(45)
	assert_eq(v.bullet_get_status_stacks(0, &"zone_slow"), 1, "still 1 after exiting")

	# Turn bullet back into the zone for a second visit
	v.set_bullet_direction(0, Vector2.LEFT)
	await idle(30)
	assert_eq(v.bullet_get_status_stacks(0, &"zone_slow"), 2, "a new visit gives it again")


func test_zone_bullet_status_works_without_signal_connections_and_on_reflect() -> void:
	# Let Through with NO signal connected still gives bullet_status
	var z_pass := make_zone(Vector2(20, 0), 30.0, BulletZone2D.RESPONSE_LET_THROUGH)
	z_pass.bullet_status = _status(&"chill", 5.0, 0.5)
	var v_pass := _flying_volley([Vector2(0, 0)], 120.0)
	await idle(2)
	assert_true(v_pass.bullet_has_status(0, &"chill"), "Let Through gives status with no signals connected")

	# Reflect in place: status arrives after bullets_reflected
	var z_ref := make_zone(Vector2(300, 0), 30.0, BulletZone2D.RESPONSE_REFLECT)
	z_ref.reflect_mode = BulletZone2D.REFLECT_BACK
	var burn := _status(&"reflect_burn", 5.0, 1.0)
	z_ref.bullet_status = burn
	var order: Array = []
	z_ref.bullets_reflected.connect(func(_v: BulletVolley2D, _idx: PackedInt32Array) -> void: order.append("reflected"))
	factory.bullet_status_started.connect(func(_v: BulletVolley2D, _i: int, s: BulletStatus2D) -> void:
		if s == burn:
			order.append("status"))
	var v_ref := _flying_volley([Vector2(250, 0)], 180.0)
	await idle(12)
	assert_true(v_ref.bullet_has_status(0, &"reflect_burn"), "reflected bullet got status")
	assert_eq(order, ["reflected", "status"], "after bullets_reflected")

	# Reflect with reflected_data: replacement volley gets the status
	var z_rep := make_zone(Vector2(300, 200), 30.0, BulletZone2D.RESPONSE_REFLECT)
	z_rep.reflect_mode = BulletZone2D.REFLECT_BACK
	z_rep.reflected_data = H.make_volley_data(1, 180.0, 10.0)
	var shock := _status(&"shock", 5.0, 1.0)
	z_rep.bullet_status = shock
	var spawned_ref: Array = []
	z_rep.bullets_reflected.connect(func(rv: BulletVolley2D, _idx: PackedInt32Array) -> void: spawned_ref.append(rv))
	_flying_volley([Vector2(250, 200)], 180.0)
	await idle(12)
	assert_eq(spawned_ref.size(), 1, "replacement spawned")
	assert_true((spawned_ref[0] as BulletVolley2D).bullet_has_status(0, &"shock"), "replacement bullet got status")

	# Inspector visibility
	z_pass.response = BulletZone2D.RESPONSE_LET_THROUGH
	assert_true(is_editor_visible(z_pass, "bullet_status"))
	z_pass.response = BulletZone2D.RESPONSE_REFLECT
	assert_true(is_editor_visible(z_pass, "bullet_status"))
	z_pass.response = BulletZone2D.RESPONSE_CLEAR
	assert_false(is_editor_visible(z_pass, "bullet_status"))
	z_pass.response = BulletZone2D.RESPONSE_PICKUPS
	assert_false(is_editor_visible(z_pass, "bullet_status"))


func test_clash_gives_statuses_both_sides_durability_and_beam() -> void:
	# Both sides clash (Report) and give each other statuses on fresh contact
	var ice := _status(&"ice", 2.0, 0.5)
	ice.stacking = BulletStatus2D.STACKING_ADD_STACK
	var fire := _status(&"fire", 2.0, 1.0)
	var c_a := BulletClash2D.new()
	c_a.response = BulletClash2D.CLASH_REPORT
	c_a.clash_layer = 1
	c_a.clash_mask = 2
	c_a.gives_statuses = [ice]
	var c_b := BulletClash2D.new()
	c_b.response = BulletClash2D.CLASH_REPORT
	c_b.clash_layer = 2
	c_b.clash_mask = 1
	c_b.gives_statuses = [fire]

	var va := _still_volley([Vector2(0, 0)])
	var vb := _still_volley([Vector2(4, 0)])
	va.clash_join(c_a)
	vb.clash_join(c_b)
	await idle(3) # stay overlapping: only 1 fresh contact
	assert_true(va.bullet_has_status(0, &"fire"), "A got B's status")
	assert_true(vb.bullet_has_status(0, &"ice"), "B got A's status")
	assert_eq(vb.bullet_get_status_stacks(0, &"ice"), 1, "once per fresh contact")

	# Durability: destroyed on hit 1 gets no status; durability 2 gets status on hit 1, death_explosion on hit 2
	var blast := BulletExplosion2D.new()
	blast.radius = 40.0
	var frost := _status(&"frost", 5.0, 1.0)
	frost.death_explosion = blast
	var cutter := BulletClash2D.new()
	cutter.clash_layer = 4
	cutter.clash_mask = 0
	cutter.gives_statuses = [frost]
	var fragile := BulletClash2D.new()
	fragile.response = BulletClash2D.CLASH_DESTROY
	fragile.durability = 1
	fragile.clash_layer = 8
	fragile.clash_mask = 4
	var tough := BulletClash2D.new()
	tough.response = BulletClash2D.CLASH_DESTROY
	tough.durability = 2
	tough.clash_layer = 8
	tough.clash_mask = 4

	var started_for: Array = []
	factory.bullet_status_started.connect(func(v: BulletVolley2D, _i: int, s: BulletStatus2D) -> void:
		if s == frost:
			started_for.append(v))
	var exploded_at: Array = []
	factory.exploded.connect(func(ex: BulletExplosion2D, at: Vector2) -> void:
		if ex == blast:
			exploded_at.append(at))

	var vc := _still_volley([Vector2(200, 0)])
	vc.clash_join(cutter)
	var vf := _still_volley([Vector2(200, 0)])
	vf.clash_join(fragile)
	var vt := _still_volley([Vector2(200, 0)])
	vt.clash_join(tough)
	await idle(1)
	assert_false(vf.is_bullet_status_enabled(0), "fragile died on hit 1")
	assert_true(vt.is_bullet_status_enabled(0), "tough survived hit 1")
	assert_true(vt.bullet_has_status(0, &"frost"), "tough got status on surviving hit 1")
	assert_eq(started_for, [vt], "fragile never got status because it did not survive")

	# Second cutter kills tough -> frost.death_explosion fires!
	var vc2 := _still_volley([Vector2(200, 0)])
	vc2.clash_join(cutter)
	await idle(2) # tick 1: clash kills tough & queues explosion; tick 2: flush_combat / same sweep
	assert_false(vt.is_bullet_status_enabled(0), "tough died on hit 2")
	assert_eq(exploded_at.size(), 1, "death_explosion went off on clash kill")

	# Freezing laser beam sweeps over flying bullets
	var freeze := _status(&"beam_freeze", 5.0, 0.0)
	var beam_clash := BulletClash2D.new()
	beam_clash.clash_layer = 16
	beam_clash.clash_mask = 0
	beam_clash.gives_statuses = [freeze]
	var bullet_clash := BulletClash2D.new()
	bullet_clash.response = BulletClash2D.CLASH_REPORT
	bullet_clash.clash_layer = 32
	bullet_clash.clash_mask = 16

	var laser_data := H.make_laser(0.0, 0.0, 1.0, 0.0, 200.0)
	laser_data.width = 16.0
	laser_data.sweep_speed_degrees = 360.0
	var laser := factory.spawn_laser(laser_data, [Transform2D(0.0, Vector2(0, 300))] as Array[Transform2D])
	laser.clash_join(beam_clash)

	var orbs := _flying_volley([Vector2(80, 340), Vector2(80, 380)], 60.0)
	orbs.clash_join(bullet_clash)
	await idle(15) # beam sweeps through both orbs
	assert_true(orbs.bullet_has_status(0, &"beam_freeze"), "orb 0 frozen by sweeping beam")
	assert_true(orbs.bullet_has_status(1, &"beam_freeze"), "orb 1 frozen by sweeping beam")
	var p0 := orbs.get_bullet_transform(0).origin
	await idle(5)
	assert_eq(orbs.get_bullet_transform(0).origin, p0, "frozen orb stands still")


func test_zone_capacity_and_pulse_and_clash_area_givers() -> void:
	# Reflect zone with capacity 1 still gives bullet_status to the bullet that uses it up
	var shield := make_zone(Vector2(60, 0), 30.0, BulletZone2D.RESPONSE_REFLECT)
	shield.reflect_mode = BulletZone2D.REFLECT_BACK
	shield.capacity = 1
	shield.bullet_status = _status(&"parried", 5.0, 1.0)
	var vp := _flying_volley([Vector2(0, 0)], 180.0)
	await idle(15)
	assert_true(shield.is_used_up(), "capacity 1 used up")
	assert_true(vp.bullet_has_status(0, &"parried"), "parried bullet got status even though it used up capacity")

	# Pulse gives bullet_status even when zone is disabled
	var bomb_zone := make_zone(Vector2(400, 0), 60.0, BulletZone2D.RESPONSE_LET_THROUGH)
	bomb_zone.enabled = false
	bomb_zone.bullet_status = _status(&"pulsed", 5.0, 0.0)
	var vz := _still_volley([Vector2(410, 0)])
	assert_eq(bomb_zone.pulse(), 1)
	assert_true(vz.bullet_has_status(0, &"pulsed"), "pulse gave status")

	# clash_bullets_in_circle and clash_bullets_in_rect with gives_statuses
	var bomb_clash := BulletClash2D.new()
	bomb_clash.clash_layer = 64
	bomb_clash.gives_statuses = [_status(&"shocked", 5.0, 0.0)]
	var victim_rules := BulletClash2D.new()
	victim_rules.response = BulletClash2D.CLASH_REPORT
	victim_rules.clash_layer = 128
	victim_rules.clash_mask = 64
	var vc := _still_volley([Vector2(600, 0), Vector2(700, 0)])
	vc.clash_join(victim_rules)
	assert_eq(factory.clash_bullets_in_circle(Vector2(600, 0), 30.0, bomb_clash), 1)
	assert_true(vc.bullet_has_status(0, &"shocked"), "clash_bullets_in_circle gave status")
	assert_false(vc.bullet_has_status(1, &"shocked"))
	assert_eq(factory.clash_bullets_in_rect(Rect2(680, -20, 40, 40), bomb_clash), 1)
	assert_true(vc.bullet_has_status(1, &"shocked"), "clash_bullets_in_rect gave status")


func _make_farewell_status(script: GDScript, status_name: StringName, victim: Object) -> BulletStatus2D:
	var s: BulletStatus2D = script.new()
	s.status_name = status_name
	s.duration_sec = 5.0
	s.fade_sec = 0.0
	s.speed_scale = 1.0
	s.set("victim", victim)
	return s


func test_scripted_status_predelete_freeing_factory_is_guarded_in_every_giver() -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletStatus2D\nvar victim: Object\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and is_instance_valid(victim): BulletFactory2D.debug_free_like_release(victim)\n"
	script.reload()

	# 1. BulletFactory2D.give_status_in_circle
	var f1 := BulletFactory2D.new()
	add(f1)
	var v1 := f1.spawn_volley(H.make_still_data(1))
	f1.bullet_status_started.connect(func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		v.disable_bullet(i))
	var give_circle := func() -> void:
		var s := _make_farewell_status(script, &"c", f1)
		f1.give_status_in_circle(Vector2.ZERO, 50.0, s)
	give_circle.call()
	await idle(1)
	assert_true(freed_or_going(f1), "give_status_in_circle guarded farewell PREDELETE")

	# 2. BulletExplosion2D (BULLETS_GET_STATUSES)
	var f2 := BulletFactory2D.new()
	add(f2)
	f2.spawn_volley(H.make_still_data(1))
	var ex := BulletExplosion2D.new()
	ex.radius = 80.0
	ex.bullet_response = BulletExplosion2D.BULLETS_GET_STATUSES
	ex.statuses = [_make_farewell_status(script, &"ex", f2)]
	f2.bullet_status_started.connect(func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		ex.statuses = [] as Array[BulletStatus2D]
		v.disable_bullet(i))
	f2.explode(ex, Vector2.ZERO)
	await idle(2)
	assert_true(freed_or_going(f2), "explosion BULLETS_GET_STATUSES guarded farewell PREDELETE")

	# 3. BulletZone2D (RESPONSE_LET_THROUGH)
	var f3 := BulletFactory2D.new()
	add(f3)
	var z3 := BulletZone2D.new()
	z3.position = Vector2(200, 0)
	z3.radius = 40.0
	z3.response = BulletZone2D.RESPONSE_LET_THROUGH
	z3.bullet_status = _make_farewell_status(script, &"z3", f3)
	add(z3)
	var d3 := H.make_volley_data(1, 120.0, 10.0)
	d3.transforms = H.transforms_at([Vector2(165, 0)])
	f3.spawn_volley(d3)
	f3.bullet_status_started.connect(func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		z3.bullet_status = null
		v.disable_bullet(i))
	await idle(4)
	assert_true(freed_or_going(f3), "zone Let Through guarded farewell PREDELETE")
	z3.queue_free()

	# 4. BulletZone2D (RESPONSE_REFLECT)
	var f4 := BulletFactory2D.new()
	add(f4)
	var z4 := BulletZone2D.new()
	z4.position = Vector2(500, 0)
	z4.radius = 40.0
	z4.response = BulletZone2D.RESPONSE_REFLECT
	z4.reflect_mode = BulletZone2D.REFLECT_BACK
	z4.bullet_status = _make_farewell_status(script, &"z4", f4)
	add(z4)
	var d4 := H.make_volley_data(1, 120.0, 10.0)
	d4.transforms = H.transforms_at([Vector2(455, 0)])
	f4.spawn_volley(d4)
	f4.bullet_status_started.connect(func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		z4.bullet_status = null
		v.disable_bullet(i))
	await idle(6)
	assert_true(freed_or_going(f4), "zone Reflect guarded farewell PREDELETE")
	z4.queue_free()

	# 5. BulletClash2D (bullet clash pass)
	var f5 := BulletFactory2D.new()
	add(f5)
	var c5a := BulletClash2D.new()
	c5a.response = BulletClash2D.CLASH_REPORT
	c5a.clash_layer = 1
	c5a.clash_mask = 2
	var c5b := BulletClash2D.new()
	c5b.response = BulletClash2D.CLASH_REPORT
	c5b.clash_layer = 2
	c5b.clash_mask = 1
	c5b.gives_statuses = [_make_farewell_status(script, &"c5", f5)]
	var va := f5.spawn_volley(H.make_still_data(1))
	var vb := f5.spawn_volley(H.make_still_data(1))
	va.clash_join(c5a)
	vb.clash_join(c5b)
	f5.bullet_status_started.connect(func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		c5b.gives_statuses = [] as Array[BulletStatus2D]
		v.disable_bullet(i))
	await idle(3)
	assert_true(freed_or_going(f5), "clash pass guarded farewell PREDELETE")

	# 6. BulletFactory2D.clash_bullets_in_circle
	var f6 := BulletFactory2D.new()
	add(f6)
	var c6_vic := BulletClash2D.new()
	c6_vic.response = BulletClash2D.CLASH_REPORT
	c6_vic.clash_layer = 4
	c6_vic.clash_mask = 8
	var c6_bomb := BulletClash2D.new()
	c6_bomb.clash_layer = 8
	c6_bomb.gives_statuses = [_make_farewell_status(script, &"c6", f6)]
	var v6 := f6.spawn_volley(H.make_still_data(1))
	v6.clash_join(c6_vic)
	f6.bullet_status_started.connect(func(v: BulletVolley2D, i: int, _s: BulletStatus2D) -> void:
		c6_bomb.gives_statuses = [] as Array[BulletStatus2D]
		v.disable_bullet(i))
	f6.clash_bullets_in_circle(Vector2.ZERO, 40.0, c6_bomb)
	await idle(1)
	assert_true(freed_or_going(f6), "clash_bullets_in_circle guarded farewell PREDELETE")


func test_switching_a_shield_to_let_through_only_paints_new_arrivals() -> void:
	# A solid shield also collects contacts that never left. Its answer
	# can change after collection, in a different bullet's entry signal.
	var zone := make_zone(Vector2.ZERO, 80.0, BulletZone2D.RESPONSE_REFLECT)
	var resident := _flying_volley([Vector2.ZERO], 60.0)
	await idle(2)
	zone.bullet_status = _status(&"chill")
	zone.bullets_entered.connect(func(_v, _idx, _pos):
		zone.response = BulletZone2D.RESPONSE_LET_THROUGH)
	var arrival := _flying_volley([Vector2(0, 30)], 60.0)
	await idle(1)
	assert_true(arrival.bullet_has_status(0, &"chill"))
	assert_false(resident.bullet_has_status(0, &"chill"), "no new visit")
