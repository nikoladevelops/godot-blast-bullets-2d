extends BlastTest
## Bullet clashes (BulletClash2D): bullets touching other armed bullets and
## laser beams. Each side reacts by its own resource (its clash_mask against
## the other's clash_layer): Bounce reflects it off the other, Destroy counts
## toward durability and destroys it at it, Report only signals. A pair
## reacts once when it starts touching; nothing is armed by default and the
## pass costs nothing then; pooling drops everything a life armed.


## Two head-on bullets 200 px apart on the x axis, armed with `clash` (each
## its own resource when `other` is given).
func _head_on(clash: BulletClash2D, other: BulletClash2D = null, speed := 200.0, radius := 8.0) -> Array:
	var out := []
	for side: float in [-1.0, 1.0]:
		var d := H.make_volley_data(1, speed, 5.0)
		d.transforms = [Transform2D(0.0 if side < 0 else PI, Vector2(side * 100.0, 0))]
		d.collision_shape = H.make_circle_shape(radius)
		var v: BulletVolley2D = factory.spawn_volley(d)
		v.clash_join(clash if side < 0 or other == null else other)
		out.append(v)
	return out


func _ticks(n: int) -> void:
	for i in n:
		factory.debug_advance_time(1.0 / 60.0)


func _x(v: BulletVolley2D) -> float:
	return v.get_bullet_transform(0).origin.x


func test_nothing_clashes_by_default_and_the_pass_costs_nothing() -> void:
	var events := []
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): events.append(1))
	var out := []
	for side: float in [-1.0, 1.0]:
		var d := H.make_volley_data(1, 200.0, 5.0)
		d.transforms = [Transform2D(0.0 if side < 0 else PI, Vector2(side * 100.0, 0))]
		out.append(factory.spawn_volley(d))
	_ticks(60)
	assert_gt(_x(out[0]), 50.0, "unarmed bullets pass through each other")
	assert_eq(events.size(), 0, "and report nothing")
	assert_false(out[0].is_clashing(), "a volley is not armed by default")
	var stats: Dictionary = factory.debug_get_clash_stats()
	assert_eq(stats.armed_volleys, 0, "nothing armed")
	assert_eq(stats.bullets, 0, "the pass gathered nothing")
	assert_eq(BulletClash2D.new().response, BulletClash2D.CLASH_BOUNCE, "a new resource bounces")


## Armed bullets are looked at only while somebody is there who could clash with them.
func test_armed_bullets_without_a_partner_cost_nothing() -> void:
	var blade := BulletClash2D.new()
	blade.clash_layer = 1
	blade.clash_mask = 2
	blade.response = BulletClash2D.CLASH_REPORT
	var orb := BulletClash2D.new()
	orb.clash_layer = 2
	orb.clash_mask = 0
	var stats := func() -> int:
		_ticks(1)
		return factory.debug_get_clash_stats().bullets
	var first := quick_volley(5, 0.0)
	first.clash_join(blade)
	assert_eq(stats.call(), 0, "one volley alone")
	var second := quick_volley(3, 0.0)
	second.clash_join(blade)
	assert_eq(stats.call(), 0, "two that do not look for each other")
	var orbs := quick_volley(4, 0.0)
	orbs.clash_join(orb)
	assert_eq(stats.call(), 12, "something to cut: everybody")
	var bystander := BulletClash2D.new()
	bystander.clash_layer = 8
	bystander.clash_mask = 16
	quick_volley(7, 0.0).clash_join(bystander)
	assert_eq(stats.call(), 12, "whom nobody looks for stays out")
	orbs.clash_leave()
	assert_eq(stats.call(), 0, "the orbs are gone")
	blade.with_same_volley = true
	assert_eq(stats.call(), 0, "they are not on their own mask")
	blade.clash_mask = 3
	assert_eq(stats.call(), 8, "among themselves")
	second.clash_leave()
	assert_eq(stats.call(), 5, "one volley against itself")
	blade.with_same_volley = false
	assert_eq(stats.call(), 0)


## A volley that nobody looked for flew a way: the first partner that comes meets where it is, not that whole way.
func test_a_partner_that_comes_late_never_meets_the_past() -> void:
	var blade := BulletClash2D.new()
	blade.clash_layer = 1
	blade.clash_mask = 2
	blade.response = BulletClash2D.CLASH_REPORT
	var orb := BulletClash2D.new()
	orb.clash_layer = 2
	orb.clash_mask = 0
	var events := []
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): events.append(1))
	var d := H.make_volley_data(1, 600.0, 5.0)
	d.transforms = [Transform2D.IDENTITY]
	factory.spawn_volley(d).clash_join(blade)
	_ticks(30) # 300 px on
	var still := H.make_volley_data(1, 0.0, 5.0)
	still.transforms = [Transform2D(0.0, Vector2(150, 0))]
	factory.spawn_volley(still).clash_join(orb)
	_ticks(5)
	assert_eq(events.size(), 0)


func test_bounce_reflects_both_bullets_away_from_each_other() -> void:
	var clash := BulletClash2D.new()
	var events := []
	factory.bullet_clashed.connect(func(v: BulletVolley2D, i: int, o: Object, oi: int, at: Vector2): events.append([v, i, o, oi, at]))
	var pair := _head_on(clash)
	_ticks(30)
	assert_lt(_x(pair[0]), -10.0, "the left bullet came back left")
	assert_gt(_x(pair[1]), 10.0, "the right bullet came back right")
	assert_almost_eq(pair[0].get_bullet_direction(0).x, -1.0, 0.001, "heading reflected")
	assert_almost_eq(pair[1].get_bullet_direction(0).x, 1.0, 0.001, "heading reflected")
	assert_almost_eq(pair[0].get_bullet_speed(0), 200.0, 0.01, "bounce_strength 1 keeps the speed")
	assert_eq(events.size(), 2, "each side reports its clash once")
	assert_eq(events[0][2], pair[1] if events[0][0] == pair[0] else pair[0], "naming the other volley")
	assert_almost_eq(absf((events[0][4] as Vector2).x), 0.0, 9.0, "where they touched (between them)")


func test_bounce_strength_scales_the_rebound() -> void:
	var clash := BulletClash2D.new()
	clash.bounce_strength = 0.5
	var pair := _head_on(clash)
	_ticks(40)
	assert_almost_eq(pair[0].get_bullet_speed(0), 100.0, 0.01, "half the speed after the clash")


func test_destroy_destroys_at_durability_with_the_death_triggers() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_DESTROY
	factory.debug_set_bullet_event_log_enabled(true)
	var pair := _head_on(clash)
	_ticks(40)
	assert_eq(factory.get_active_bullet_count(), 0, "both destroyed at their first clash (durability 1)")
	var causes := []
	for e: Dictionary in factory.debug_get_bullet_event_log():
		if e.get("kind", "") == "disable":
			causes.append(e.get("cause", ""))
	assert_eq(causes, ["clash", "clash"], "the death cause is clash")
	assert_eq(factory.get_clash_armed_volleys(), 0, "pooled volleys are disarmed")
	assert_false(pair[0].is_clashing(), "the stale handle reads disarmed")


func test_durability_counts_separate_clashes() -> void:
	var tough := BulletClash2D.new()
	tough.response = BulletClash2D.CLASH_DESTROY
	tough.durability = 2
	tough.clash_mask = 2
	var hitter := BulletClash2D.new()
	hitter.clash_layer = 2
	hitter.clash_mask = 0 # hitters never react
	var d := H.make_still_data(1)
	d.collision_shape = H.make_circle_shape(8.0)
	var target: BulletVolley2D = factory.spawn_volley(d)
	target.clash_join(tough)
	for n in 2:
		var shot := H.make_volley_data(1, 300.0, 1.0)
		shot.transforms = [Transform2D(0.0, Vector2(-120, 0))]
		shot.collision_shape = H.make_circle_shape(8.0)
		var hit: BulletVolley2D = factory.spawn_volley(shot)
		hit.clash_join(hitter)
		_ticks(40)
		if n == 0:
			assert_true(target.is_bullet_status_enabled(0), "the first clash only counts")
			assert_eq(target.bullet_get_clash_count(0), 1, "one clash taken")
			assert_gt(_x(hit), 50.0, "the hitter flew through (it reacts to nothing)")
	assert_false(target.is_bullet_status_enabled(0), "the second separate clash destroyed it")


func test_a_long_overlap_counts_once() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_REPORT
	var events := []
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): events.append(1))
	for x: float in [0.0, 6.0]:
		var d := H.make_still_data(1)
		d.transforms = [Transform2D(0.0, Vector2(x, 0))]
		d.collision_shape = H.make_circle_shape(8.0)
		factory.spawn_volley(d).clash_join(clash)
	_ticks(30)
	assert_eq(events.size(), 2, "one report per side while they keep touching")
	assert_eq(factory.debug_get_clash_stats().contacts, 2, "still touching")


func test_each_side_reacts_by_its_own_rules() -> void:
	var shots := BulletClash2D.new() # the player's shots: layer 1, react to nothing
	shots.clash_mask = 0
	var enemy := BulletClash2D.new() # enemy bullets: layer 2, destroyed by layer 1
	enemy.clash_layer = 2
	enemy.clash_mask = 1
	enemy.response = BulletClash2D.CLASH_DESTROY
	var pair := _head_on(shots, enemy)
	_ticks(60)
	assert_true(pair[0].is_bullet_status_enabled(0), "the shot flies on")
	assert_gt(_x(pair[0]), 100.0, "untouched")
	assert_false(pair[1].is_bullet_status_enabled(0), "the enemy bullet was destroyed")
	# Masks that do not meet: no contact at all.
	var a := BulletClash2D.new()
	a.clash_layer = 4
	a.clash_mask = 4
	var b := BulletClash2D.new()
	b.clash_layer = 8
	b.clash_mask = 8
	var apart := _head_on(a, b)
	_ticks(60)
	assert_gt(_x(apart[0]), 100.0, "different layers pass through each other")


func test_own_volley_and_own_spawner_switches() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_REPORT
	var events := []
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): events.append(1))
	var d := H.make_still_data(2)
	d.transforms = [Transform2D(0.0, Vector2.ZERO), Transform2D(0.0, Vector2(4, 0))]
	d.collision_shape = H.make_circle_shape(8.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.clash_join(clash)
	_ticks(3)
	assert_eq(events.size(), 0, "bullets of one volley ignore each other by default")
	clash.with_same_volley = true
	_ticks(3)
	assert_eq(events.size(), 2, "with_same_volley: they clash")
	# Two volleys of one spawner.
	events.clear()
	var own := BulletClash2D.new()
	own.response = BulletClash2D.CLASH_REPORT
	own.with_same_spawner = false
	var sp := make_spawner(H.make_still_data(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.spawn_data.collision_shape = H.make_circle_shape(8.0)
	sp.clash = own
	sp.clash_enabled = true
	sp.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): events.append(1))
	sp.shoot_once()
	sp.shoot_once()
	await idle(3)
	assert_eq(events.size(), 0, "with_same_spawner off: one spawner's volleys ignore each other")
	own.with_same_spawner = true
	await idle(3)
	assert_eq(events.size(), 2, "switched on: the touching pair starts clashing (once per side)")
	await idle(3)
	assert_eq(events.size(), 2, "and keeps quiet while it keeps touching")


func test_spawner_group_arms_and_switches_bullets_in_flight() -> void:
	var clash := BulletClash2D.new()
	var sp := make_spawner(H.make_volley_data(1, 200.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	assert_false(sp.clash_enabled, "off by default")
	sp.shoot_once()
	var plain: BulletVolley2D = sp.get_live_volleys()[0]
	assert_false(plain.is_clashing(), "fired while off: not armed")
	sp.clash = clash
	sp.clash_enabled = true
	sp.shoot_once()
	var armed: BulletVolley2D = sp.get_live_volleys()[1]
	assert_true(armed.is_clashing(), "fired while on: armed")
	assert_eq(armed.get_clash(), clash, "with the spawner's resource")
	sp.clash_enabled = false
	assert_false(armed.is_clashing(), "switching off reaches bullets in flight")
	sp.clash_enabled = true
	assert_true(armed.is_clashing(), "and on again")
	assert_false(plain.is_clashing(), "the one fired while off stays plain")
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_CLASH)
	assert_true(plain.is_clashing(), "LIVE_CLASH arms it")
	var other := BulletClash2D.new()
	sp.clash = other
	assert_eq(armed.get_clash(), other, "a new resource reaches bullets in flight")


func test_lasers_cut_and_deflect_bullets() -> void:
	var beam_rules := BulletClash2D.new()
	beam_rules.clash_layer = 4
	var data := LaserData2D.new()
	data.length = 400.0
	data.width = 12.0
	data.charge_sec = 0.0
	data.grow_sec = 0.0
	data.active_sec = 5.0
	var laser: LaserVolley2D = factory.spawn_laser(data, [Transform2D(PI / 2, Vector2(0, -200))])
	assert_true(laser.clash_join(beam_rules), "a laser joins")
	assert_true(laser.is_clashing(), "and is armed")
	var cut := BulletClash2D.new()
	cut.clash_mask = 4
	cut.response = BulletClash2D.CLASH_DESTROY
	var events := []
	factory.bullet_clashed.connect(func(v, i, o, oi, at): events.append([o, oi]))
	var d := H.make_volley_data(1, 200.0, 5.0)
	d.transforms = [Transform2D(0.0, Vector2(-100, 0))]
	d.collision_shape = H.make_circle_shape(6.0)
	var shot: BulletVolley2D = factory.spawn_volley(d)
	shot.clash_join(cut)
	_ticks(60)
	assert_false(shot.is_bullet_status_enabled(0), "the beam cut the bullet")
	assert_eq(events.size(), 1, "reported once")
	assert_eq(events[0][0], laser, "naming the laser")
	assert_eq(events[0][1], 0, "and its beam")
	var deflect := BulletClash2D.new()
	deflect.clash_mask = 4
	var d2 := H.make_volley_data(1, 200.0, 5.0)
	d2.transforms = [Transform2D(0.0, Vector2(-100, 0))]
	d2.collision_shape = H.make_circle_shape(6.0)
	var bounced: BulletVolley2D = factory.spawn_volley(d2)
	bounced.clash_join(deflect)
	_ticks(60)
	assert_lt(_x(bounced), -20.0, "it bounced off the beam")
	laser.clash_leave()
	assert_false(laser.is_clashing(), "a laser leaves")


func test_a_charging_beam_touches_nothing() -> void:
	var beam_rules := BulletClash2D.new()
	var data := LaserData2D.new()
	data.length = 400.0
	data.charge_sec = 10.0
	var laser: LaserVolley2D = factory.spawn_laser(data, [Transform2D(PI / 2, Vector2(0, -200))])
	laser.clash_join(beam_rules)
	var d := H.make_volley_data(1, 200.0, 5.0)
	d.transforms = [Transform2D(0.0, Vector2(-100, 0))]
	var shot: BulletVolley2D = factory.spawn_volley(d)
	var cut := BulletClash2D.new()
	cut.response = BulletClash2D.CLASH_DESTROY
	shot.clash_join(cut)
	_ticks(60)
	assert_true(shot.is_bullet_status_enabled(0), "the warning line never cuts")


func test_laser_spawner_group_arms_its_lasers() -> void:
	var data := LaserData2D.new()
	data.charge_sec = 0.0
	data.grow_sec = 0.0
	data.active_sec = 2.0
	var ls := LaserSpawner2D.new()
	ls.shooting_enabled = false
	ls.laser_data = data
	var clash := BulletClash2D.new()
	ls.clash = clash
	ls.clash_enabled = true
	add(ls)
	await idle(1)
	assert_true(ls.shoot_once(), "fires")
	var laser: LaserVolley2D = ls.get_live_lasers()[0]
	assert_eq(laser.get_clash(), clash, "the laser carries the spawner's rules")
	ls.clash_enabled = false
	assert_false(laser.is_clashing(), "the switch reaches beams in flight")
	ls.clash_enabled = true
	laser.end_laser(false)
	await idle(3)
	assert_true(laser.is_pooled(), "pooled")
	assert_false(laser.is_clashing(), "a pooled laser holds no rules")


func test_a_clash_kill_splits_like_a_killing_hit() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_DESTROY
	var stage := BulletSplitStage2D.new()
	stage.count = 3
	var split := BulletSplitData2D.new()
	split.stages = [stage]
	var splits := [0]
	factory.bullet_split.connect(func(_p, _c, _ch, _d): splits[0] += 1)
	var pair := _head_on(clash)
	pair[0].split_set_data(split, H.make_volley_data(1, 100.0, 1.0))
	_ticks(40)
	assert_eq(splits[0], 1, "the destroyed bullet split (split_on_hit)")


func test_handlers_may_free_clear_and_reset_inside_the_signal() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_REPORT
	var seen := [0]
	factory.bullet_clashed.connect(func(v: BulletVolley2D, _i: int, o: Object, _oi: int, _at: Vector2):
		seen[0] += 1
		if is_instance_valid(o) and o is BulletVolley2D:
			o.clear_all_bullets()
		v.queue_free()
		factory.reset_deferred())
	_head_on(clash)
	_ticks(40)
	await idle(3)
	assert_gt(seen[0], 0, "the handler ran")
	assert_eq(factory.get_clash_armed_volleys(), 0, "books exact after the frees")
	expect_no_errors()


func test_pooled_volleys_start_plain() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_DESTROY
	clash.durability = 5
	var d := H.make_volley_data(1, 0.0, 0.05)
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.clash_join(clash)
	await idle(10)
	assert_true(v.is_pooled(), "expired into the pool")
	var again: BulletVolley2D = factory.spawn_volley(d)
	assert_eq(again, v, "the pool hands it back")
	assert_false(again.is_clashing(), "without the old rules")
	assert_eq(again.bullet_get_clash_count(0), 0, "and a clean count")
	assert_true(again.clash_join(clash), "it can be armed again")


func test_setters_refuse_bad_values() -> void:
	var c := BulletClash2D.new()
	@warning_ignore("int_as_enum_without_match")
	c.response = 7 as BulletClash2D.ClashResponse
	expect_error_sequence(["BulletClash2D: response must be 0 (Bounce), 1 (Destroy) or 2 (Report), keeping the old value."])
	c.clash_layer = -1
	expect_error_sequence(["BulletClash2D: clash_layer must be between 0 and 4294967295 (layers 1..32), keeping the old value."])
	c.clash_mask = 4294967296
	expect_error_sequence(["BulletClash2D: clash_mask must be between 0 and 4294967295 (layers 1..32), keeping the old value."])
	c.clash_mask = 4294967295
	assert_eq(c.clash_mask, 4294967295, "layer 32 included")
	c.durability = 0
	expect_error_sequence(["BulletClash2D: durability must be at least 1, keeping the old value."])
	c.bounce_strength = NAN
	expect_error_sequence(["BulletClash2D: bounce_strength must be finite and >= 0, keeping the old value."])
	c.radius_scale = 0.0
	expect_error_sequence(["BulletClash2D: radius_scale must be finite, > 0 and at most 1000, keeping the old value."])
	assert_eq([c.response, c.clash_layer, c.durability, c.bounce_strength, c.radius_scale], [BulletClash2D.CLASH_BOUNCE, 1, 1, 1.0, 1.0], "every old value kept")


func test_a_frozen_world_starts_no_contact() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_DESTROY
	var pair := _head_on(clash, null, 200.0, 120.0) # they already overlap
	factory.time_scale = 0.0
	_ticks(10)
	assert_true(pair[0].is_bullet_status_enabled(0), "time_scale 0: nothing clashes")
	factory.time_scale = 1.0
	_ticks(2)
	assert_false(pair[0].is_bullet_status_enabled(0), "resumed: they clash")


func test_spawner_volleys_report_on_their_spawner_first() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_REPORT
	var on_spawner := []
	var on_factory := []
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): on_factory.append(1))
	var sp := make_spawner(H.make_still_data(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.spawn_data.collision_shape = H.make_circle_shape(80.0) # wide: wherever the ring puts it, they touch
	sp.clash = clash
	sp.clash_enabled = true
	sp.bullet_clashed.connect(func(_v, _i, _o, _oi, _at): on_spawner.append(1))
	var d := H.make_still_data(1)
	d.collision_shape = H.make_circle_shape(80.0)
	factory.spawn_volley(d).clash_join(clash)
	sp.shoot_once()
	await idle(3)
	assert_eq(on_spawner.size(), 1, "the spawner's bullet reports on its spawner")
	assert_eq(on_factory.size(), 1, "the factory volley's on the factory")


## A spawner with nothing connected lets the factory hear its bullets' clashes.
func test_an_unhandled_spawner_clash_falls_through_to_the_factory() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_REPORT
	var on_factory := []
	factory.bullet_clashed.connect(func(v, _i, _o, _oi, _at): on_factory.append(v))
	var sp := make_spawner(H.make_still_data(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.spawn_data.collision_shape = H.make_circle_shape(80.0)
	sp.clash = clash
	sp.clash_enabled = true
	sp.shoot_once()
	var d := H.make_still_data(1)
	d.collision_shape = H.make_circle_shape(80.0)
	factory.spawn_volley(d).clash_join(clash)
	await idle(3)
	assert_eq(on_factory.size(), 2, "both sides on the factory")
	assert_true(on_factory.has(sp.get_live_volleys()[0]), "the spawner's bullet among them")


# ---- Clash-aware bombs and shields (clash_bullets_in_circle / _rect).

## A still bullet at `pos` armed with `rules` (8 px radius).
## Bounce pushes every pass while a pair keeps overlapping, not only when it
## starts: a bullet squeezed between two others is pushed off the deepest one,
## then (the same contacts, no longer fresh) off the other.
func test_bounce_keeps_pushing_while_an_overlap_lasts() -> void:
	var wall := BulletClash2D.new()
	wall.response = BulletClash2D.CLASH_REPORT
	var squeezed := BulletClash2D.new() # Bounce, reacts to layer 1 like the walls
	handle_events(factory)
	_still(Vector2(-10, 0), wall) # 6 px deep
	_still(Vector2(13, 0), wall) # 3 px deep
	var a := _still(Vector2(0, 0), squeezed)
	_ticks(1)
	var x1 := _x(a)
	assert_gt(x1, 1.0, "the first pass pushes it off the deeper left bullet")
	_ticks(1)
	assert_lt(_x(a), x1 - 1.0, "the next pass pushes it back off the right one it now overlaps deeper")


func _still(pos: Vector2, rules: BulletClash2D, speed := 0.0) -> BulletVolley2D:
	var d := H.make_volley_data(1, speed, 30.0)
	d.transforms = [Transform2D(0.0, pos)]
	d.collision_shape = H.make_circle_shape(8.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.clash_join(rules)
	return v


func _bomb_layer(layer: int) -> BulletClash2D:
	var b := BulletClash2D.new()
	b.clash_layer = layer
	return b


func test_a_clash_bomb_destroys_what_reacts_to_it_and_nothing_else() -> void:
	var cancel := BulletClash2D.new()
	cancel.response = BulletClash2D.CLASH_DESTROY
	cancel.clash_mask = 4 # reacts to the bomb's layer
	var deaf := BulletClash2D.new()
	deaf.response = BulletClash2D.CLASH_DESTROY
	deaf.clash_mask = 1 # not the bomb's layer
	var inside := _still(Vector2(50, 0), cancel)
	var edge := _still(Vector2(107, 0), cancel) # 100 + 8: touching the edge counts
	var outside := _still(Vector2(130, 0), cancel)
	var spared := _still(Vector2(-50, 0), deaf)
	var plain := factory.spawn_volley(H.make_still_data(1)) # not armed at all
	var seen := []
	var bomb := _bomb_layer(4)
	factory.bullet_clashed.connect(func(v, i, other, other_index, at): seen.append([v, i, other, other_index, at]))
	assert_eq(factory.clash_bullets_in_circle(Vector2.ZERO, 100.0, bomb), 2, "two bullets reacted")
	assert_false(inside.is_volley_active(), "inside: destroyed")
	assert_false(edge.is_volley_active(), "touching the edge: destroyed")
	assert_true(outside.is_volley_active(), "outside: untouched")
	assert_true(spared.is_volley_active(), "its mask lacks the bomb's layer: untouched")
	assert_true(plain.is_volley_active(), "an unarmed volley: untouched")
	assert_eq(seen.size(), 2, "one signal per reacting bullet")
	assert_eq(seen[0][2], bomb, "other = the bomb's BulletClash2D")
	assert_eq(seen[0][3], -1, "other_index -1")


func test_a_clash_bomb_counts_durability_per_call() -> void:
	var tough := BulletClash2D.new()
	tough.response = BulletClash2D.CLASH_DESTROY
	tough.clash_mask = 4
	tough.durability = 2
	var v := _still(Vector2(10, 0), tough)
	var bomb := _bomb_layer(4)
	factory.clash_bullets_in_circle(Vector2.ZERO, 50.0, bomb)
	assert_true(v.is_volley_active(), "the first pulse is one clash")
	assert_eq(v.bullet_get_clash_count(0), 1, "counted")
	factory.clash_bullets_in_circle(Vector2.ZERO, 50.0, bomb)
	assert_false(v.is_volley_active(), "the second destroys it")


func test_a_clash_shield_pushes_bouncing_bullets_out_and_back() -> void:
	var bouncy := BulletClash2D.new()
	bouncy.clash_mask = 4 # Bounce by default
	var v := _still(Vector2(-60, 0), bouncy, 200.0) # flies +x, into the shield
	factory.clash_bullets_in_circle(Vector2.ZERO, 80.0, _bomb_layer(4))
	assert_almost_eq(v.get_bullet_transform(0).origin.distance_to(Vector2.ZERO), 88.0, 1.0, "out to the edge, just touching")
	assert_lt(v.get_bullet_direction(0).x, -0.99, "reflected off the shield")
	assert_true(v.is_volley_active(), "a bounce destroys nothing")


func test_a_rect_bomb_pushes_inside_bullets_through_the_nearest_edge() -> void:
	var bouncy := BulletClash2D.new()
	bouncy.clash_mask = 4
	var v := _still(Vector2(90, 0), bouncy, 0.0)
	assert_eq(factory.clash_bullets_in_rect(Rect2(-100, -100, 200, 200), _bomb_layer(4)), 1, "reacted")
	assert_almost_eq(v.get_bullet_transform(0).origin.x, 108.0, 1.0, "out through the right edge (10 px away) plus its radius")


func test_clash_bombs_refuse_bad_arguments() -> void:
	assert_eq(factory.clash_bullets_in_circle(Vector2.ZERO, 50.0, null), 0, "no clash")
	expect_error_sequence(["clash_bullets_in_circle: clash must be a BulletClash2D (its clash_layer is what the bullets react to), nothing changed."])
	assert_eq(factory.clash_bullets_in_circle(Vector2(NAN, 0), 50.0, BulletClash2D.new()), 0, "a NaN center")
	assert_eq(get_errors().filter(func(e): return not e.handled).size(), 1, "one error")
	for e in get_errors():
		e.handled = true


func test_clash_bomb_handlers_may_free_everything() -> void:
	var cancel := BulletClash2D.new()
	cancel.response = BulletClash2D.CLASH_DESTROY
	cancel.clash_mask = 4
	for i in 6:
		_still(Vector2(i * 5, 0), cancel)
	var calls := [0]
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at):
		calls[0] += 1
		if calls[0] == 2:
			factory.clear_active_bullets())
	factory.clash_bullets_in_circle(Vector2.ZERO, 100.0, _bomb_layer(4))
	assert_eq(calls[0], 2, "the clear took the rest: no signal for bullets already gone")
	var books: Dictionary = factory.debug_assert_no_dangling()
	assert_true(books["ok"], books["error"])


## A handler of a post-tick stage (the clash pass) cannot start another sweep
## of the same factory: debug_advance_time is refused for the whole sweep
## (the nested pass would clear the contacts the outer one walks).
func test_a_clash_handler_cannot_nest_a_sweep() -> void:
	var clash := BulletClash2D.new()
	clash.response = BulletClash2D.CLASH_REPORT
	var pair := _head_on(clash)
	var nested := []
	factory.bullet_clashed.connect(func(_v, _i, _o, _oi, _at) -> void: nested.append(factory.debug_advance_time(1.0 / 60.0)))
	_ticks(40)
	assert_eq(nested, [false, false], "both nested calls refused")
	expect_error_sequence(["BulletFactory2D::debug_advance_time: called from inside a factory tick, nothing advanced.", "BulletFactory2D::debug_advance_time: called from inside a factory tick, nothing advanced."])
	assert_true(is_instance_valid(pair[0]), "alive")


## Pairs that can never react are never distance-tested: one dense volley that
## ignores itself, or two whose layers and masks never meet, cost nothing (a
## 20000-bullet volley at radius_scale 100 once froze a tick for a second).
func test_pairs_that_cannot_react_are_never_tested() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var dense := func(n: int, rules: BulletClash2D) -> BulletVolley2D:
		var t: Array = []
		for i in n:
			t.append(Transform2D(0.0, Vector2(rng.randf_range(0, 400), rng.randf_range(0, 400))))
		var d := H.make_still_data(1)
		d.transforms = t
		d.collision_shape = H.make_circle_shape(4.0)
		var v: BulletVolley2D = factory.spawn_volley(d)
		v.clash_join(rules)
		return v
	var wide := BulletClash2D.new()
	wide.radius_scale = 100.0 # every bullet touches every other one
	dense.call(20000, wide)
	var t0 := work_msec()
	factory.debug_advance_time(1.0 / 60.0)
	assert_eq(factory.debug_get_clash_stats()["pairs_tested"], 0, "a volley that ignores itself tests no pair")
	assert_lt(work_msec() - t0, time_budget_ms(200.0), "and costs no time")
	factory.free_active_bullets()
	await idle(1)
	var shots := BulletClash2D.new()
	shots.clash_layer = 1
	shots.clash_mask = 0
	var enemy := BulletClash2D.new()
	enemy.clash_layer = 2
	enemy.clash_mask = 4 # reacts to beams only, never to the shots
	dense.call(2000, shots)
	dense.call(2000, enemy)
	factory.debug_advance_time(1.0 / 60.0)
	assert_eq(factory.debug_get_clash_stats()["pairs_tested"], 0, "layers and masks that never meet: no pair tested")


## A handler that replaces the spawner's clash resource mid-pass (it may be
## freed) never changes this pass: the rules are copied at gather time, the
## new ones apply from the next tick.
func test_replacing_the_rules_in_a_handler_applies_from_the_next_tick() -> void:
	var sp := make_spawner(H.make_still_data(1), BulletSpawner2D.PATTERN_FROM_CHILDREN, 1)
	sp.spawn_data.collision_shape = H.make_circle_shape(8.0)
	for y in [0.0, 60.0]:
		var m := Marker2D.new()
		m.position = Vector2(0, y)
		sp.add_child(m)
	var rules := BulletClash2D.new()
	rules.response = BulletClash2D.CLASH_DESTROY
	sp.clash = rules
	rules = null # the shared config holds the only reference
	sp.clash_enabled = true
	await idle(1)
	var state := {"done": false}
	sp.bullet_clashed.connect(func(_v, _i, _o, _oi, _at) -> void:
		if state["done"]:
			return
		state["done"] = true
		var report := BulletClash2D.new()
		report.response = BulletClash2D.CLASH_REPORT
		sp.clash = report) # the old resource dies here
	sp.shoot_once()
	sp.shoot_once()
	var volleys: Array = sp.get_live_volleys()
	factory.debug_advance_time(1.0 / 60.0)
	assert_eq(factory.debug_get_clash_stats()["destroyed"], 4, "every contact of this pass used the rules it started with")
	for v in volleys:
		assert_false((v as BulletVolley2D).is_volley_active(), "destroyed")


## bullet_reset_state and a wake give a bullet its full durability again.
func test_a_reset_or_a_wake_restores_the_durability() -> void:
	var tough := BulletClash2D.new()
	tough.response = BulletClash2D.CLASH_DESTROY
	tough.clash_mask = 4
	tough.durability = 2
	var bomb := BulletClash2D.new()
	bomb.clash_layer = 4
	var d := H.make_still_data(1)
	d.collision_shape = H.make_circle_shape(8.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.clash_join(tough)
	factory.clash_bullets_in_circle(Vector2.ZERO, 20.0, bomb)
	assert_eq(v.bullet_get_clash_count(0), 1, "one clash")
	v.bullet_reset_state(0)
	assert_eq(v.bullet_get_clash_count(0), 0, "reset clears it")
	factory.clash_bullets_in_circle(Vector2.ZERO, 20.0, bomb)
	assert_true(v.is_bullet_status_enabled(0), "fresh durability: it survives the next one")
	v.set_is_auto_pooling_enabled(false)
	v.disable_bullet(0)
	v.enable_bullet(0)
	assert_eq(v.bullet_get_clash_count(0), 0, "a wake starts a fresh count")


## clash_enabled on with an empty clash slot clashes nothing: the editor
## warning names it (like split, graze and sound), on both spawner types.
func test_an_empty_clash_slot_is_a_setup_warning() -> void:
	var bullets := make_spawner(H.make_volley_data(2, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	var lasers := LaserSpawner2D.new()
	lasers.shooting_enabled = false
	add(lasers)
	var texts := {
		bullets: "clash_enabled is on but clash is empty: no bullet of this spawner clashes. Assign a BulletClash2D.",
		lasers: "clash_enabled is on but clash is empty: no laser of this spawner clashes. Assign a BulletClash2D.",
	}
	for sp in [bullets, lasers]:
		assert_false(Array(sp.get_setup_warnings()).has(texts[sp]), "off: nothing to warn about")
		sp.clash_enabled = true
		assert_true(Array(sp.get_setup_warnings()).has(texts[sp]), "%s: on with an empty slot warns" % sp.get_class())
		sp.clash = BulletClash2D.new()
		assert_false(Array(sp.get_setup_warnings()).has(texts[sp]), "a resource ends it")


## Regression (chaos seed 87): thousands of bullets on one spot touch each other
## n * n times. 23000 of them asked for 16 GB and never came back.
func test_a_pile_of_bullets_stops_at_the_contact_limit() -> void:
	assert_eq(factory.clash_max_contacts, 100000, "the default")
	var rules := BulletClash2D.new()
	rules.response = BulletClash2D.CLASH_REPORT
	handle_events(factory)
	var piles: Array[BulletVolley2D] = []
	for k in 2:
		var d := H.make_volley_data(3000, 0.0, 30.0)
		var spots: Array[Transform2D] = []
		spots.resize(3000)
		spots.fill(Transform2D.IDENTITY)
		d.transforms = spots
		var v: BulletVolley2D = factory.spawn_volley(d)
		v.clash_join(rules)
		piles.append(v)
	var before := work_msec()
	_ticks(1)
	assert_lt(work_msec() - before, time_budget_ms(1500), "18 million contacts would take seconds")
	expect_warning_sequence(["BulletFactory2D: clash_max_contacts (100000) reached, too many bullets overlap each other: the rest of this frame's clashes between bullets are skipped (smaller clash radius_scale, with_same_volley off, or raise it, 0 = no cap)."])
	var stats: Dictionary = factory.debug_get_clash_stats()
	assert_true(stats["full"], "it says so")
	assert_eq(stats["contacts"], 100000, "and stopped exactly there: both sides of a pair or none")
	_ticks(3)
	expect_warning_sequence([]) # one warning for as long as the pile lasts
	factory.clear_active_bullets()
	_ticks(1)
	assert_false(factory.debug_get_clash_stats()["full"], "the pile is gone")


func test_the_contact_limit_is_exact_and_can_be_off() -> void:
	var rules := BulletClash2D.new()
	rules.response = BulletClash2D.CLASH_REPORT
	watch_signals(factory)
	handle_events(factory)
	for k in 4:
		_still(Vector2.ZERO, rules) # 6 pairs, 12 contacts
	factory.clash_max_contacts = 5
	_ticks(1)
	expect_warning_sequence(["BulletFactory2D: clash_max_contacts (5) reached, too many bullets overlap each other: the rest of this frame's clashes between bullets are skipped (smaller clash radius_scale, with_same_volley off, or raise it, 0 = no cap)."])
	assert_signal_emit_count(factory, "bullet_clashed", 4, "two whole pairs")
	factory.clash_max_contacts = -1
	expect_error_sequence(["BulletFactory2D: clash_max_contacts must be >= 0 (0 = no cap), keeping the old value."])
	for limit: int in [12, 0]: # exactly enough, then no limit at all
		factory.clash_max_contacts = limit
		_ticks(1)
		expect_warning_sequence([])
		assert_eq(factory.debug_get_clash_stats()["contacts"], 12, "limit %d: every pair" % limit)
	assert_signal_emit_count(factory, "bullet_clashed", 12, "the pairs told before are not told again")
