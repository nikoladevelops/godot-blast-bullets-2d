extends BlastTest
## Chain lightning. A beam with LaserData2D.chain_jumps stops at the first
## target it meets (a Lock On beam: at the one it locked on to) and jumps on,
## each time to the nearest target within chain_range nobody of the chain is
## yet, never through a wall_mask wall. The jumps are part of the beam: they hit
## in order (get_hit_order), graze, count for pierce_limit, travel at
## extend_speed, stay on their targets while the laser fades and keep their
## order while they can. BulletFactory2D.strike_lightning fires one beam
## exactly from one point or node to another. Checked against a plain search
## (CHAIN_SEEDS=<n>).

const DT := 0.0625 # exact binary ticks

var log_entries: Array = []


func before_each() -> void:
	await super()
	log_entries = []
	factory.laser_hit.connect(func(t: Object, l: LaserVolley2D, i: int, _p: Vector2) -> void: log_entries.append([str(t.name), l.get_hit_order(i, t)]))


func _target(label: String, at: Vector2, size := 10.0) -> Area2D:
	var area := make_area(at, Vector2(size, size))
	area.name = label
	return area


func _chain(jumps: int, range_px := 100.0, length := 400.0) -> LaserData2D:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, length)
	d.chain_jumps = jumps
	d.chain_range = range_px
	return d


func _fire(d: LaserData2D, angle := 0.0, origin := Vector2.ZERO) -> LaserVolley2D:
	var t: Array[Transform2D] = [Transform2D(angle, origin)]
	var l := factory.spawn_laser(d, t)
	assert_not_null(l, "fired")
	return l


func _names(entries: Array) -> Array:
	return entries.map(func(e: Array) -> String: return e[0])


# ---- The jumps ----------------------------------------------------------------------


func test_the_beam_stops_at_the_first_target_and_jumps_to_the_nearest_ones() -> void:
	_target("a", Vector2(100, 0))
	_target("behind", Vector2(300, 0)) # on the beam's line, too far to jump
	_target("b", Vector2(120, 60))
	_target("c", Vector2(120, 120))
	_target("d", Vector2(120, 190))
	await idle(2)
	var l := _fire(_chain(2))
	step_factory(1, DT)
	assert_eq(log_entries, [["a", 0], ["b", 1], ["c", 2]], "in order, two jumps")
	assert_eq(l.get_beam_points(0), PackedVector2Array([Vector2.ZERO, Vector2(100, 0), Vector2(120, 60), Vector2(120, 120)]), "the beam goes along them")
	assert_almost_eq(l.get_beam_length(0), 100.0 + Vector2(20, 60).length() + 60.0, 0.01, "its length counts the jumps")
	assert_eq(l.get_hit_order(0, null), -1, "not hit")
	l.get_laser_data().chain_jumps = 9
	step_factory(1, DT)
	assert_eq(_names(log_entries.slice(3)), ["d"], "edited in flight: one more in range")
	l.get_laser_data().chain_jumps = 0
	step_factory(1, DT)
	assert_eq(l.get_beam_points(0), PackedVector2Array([Vector2.ZERO, Vector2(400, 0)]), "a plain beam again")


func test_a_chain_never_jumps_to_a_hurtbox_that_is_switched_off() -> void:
	var gone := _target("gone", Vector2(60, 0))
	_target("a", Vector2(100, 0))
	var down := _target("down", Vector2(120, 40))
	_target("b", Vector2(120, 80))
	gone.monitorable = false
	down.monitorable = false
	await idle(2)
	_fire(_chain(2))
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "b"], "neither the first nor a later link")


func test_nobody_met_nobody_chained() -> void:
	_target("aside", Vector2(100, 40))
	await idle(2)
	var l := _fire(_chain(3))
	step_factory(1, DT)
	assert_eq([log_entries, l.get_beam_length(0)], [[], 400.0], "a chain begins on the beam")


func test_a_wall_stops_a_jump() -> void:
	_target("a", Vector2(100, 0))
	_target("shielded", Vector2(100, 60))
	_target("free", Vector2(100, -80))
	make_wall(Vector2(100, 30), Vector2(60, 6), 16)
	await idle(2)
	var d := _chain(1)
	d.wall_mask = 16
	_fire(d)
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "free"], "the nearer one is behind a wall")


func test_pierce_limit_counts_the_whole_chain() -> void:
	for i in 4:
		_target("t%d" % i, Vector2(100 + 50 * i, 0))
	await idle(2)
	var d := _chain(3)
	d.pierce_limit = 2
	_fire(d)
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["t0", "t1"], "two at most")


func test_a_locked_on_chain_begins_at_its_target() -> void:
	_target("before", Vector2(80, 0))
	var wanted := _target("wanted", Vector2(200, 0))
	_target("next", Vector2(230, 40))
	await idle(2)
	var d := _chain(1)
	d.aim = LaserData2D.LASER_AIM_LOCK_ON
	var l := _fire(d)
	l.set_beam_target(0, wanted)
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["wanted", "next"], "whoever stands before it")


func test_the_chain_keeps_its_order_while_it_can() -> void:
	_target("a", Vector2(100, 0))
	var b := _target("b", Vector2(100, 50))
	var c := _target("c", Vector2(100, -60))
	await idle(2)
	var l := _fire(_chain(1))
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "b"])
	b.position.y = 80 # c is nearer now
	await idle(2)
	assert_eq(l.get_hit_order(0, b), 1, "still b")
	b.position.y = 300
	await idle(2)
	assert_eq([l.get_hit_order(0, b), l.get_hit_order(0, c)], [-1, 1], "out of range: on to c")


func test_the_arc_travels_from_target_to_target() -> void:
	_target("a", Vector2(100, 0))
	_target("b", Vector2(100, 80))
	_target("c", Vector2(100, 160))
	await idle(2)
	var d := _chain(2)
	d.extend_speed = 640.0 # 40 px a tick
	var l := _fire(d)
	var seen := []
	for i in 9:
		step_factory(1, DT)
		seen.append([roundi(l.get_beam_length(0)), log_entries.size()])
	assert_eq(seen, [[40, 0], [80, 0], [100, 1], [140, 1], [180, 2], [220, 2], [260, 3], [260, 3], [260, 3]], "40 px a tick, hits on arrival")


func test_the_chain_hits_again_on_the_interval_and_ends_with_the_laser() -> void:
	_target("a", Vector2(100, 0))
	_target("b", Vector2(100, 80))
	await idle(2)
	var ended := []
	factory.laser_pierce_ended.connect(func(t: Object, _l: LaserVolley2D, _i: int) -> void: ended.append(str(t.name)))
	var d := _chain(2)
	d.hit_interval_sec = 0.125
	d.active_sec = 0.25
	d.fade_sec = 0.25
	_fire(d)
	step_factory(9, DT)
	assert_eq(_names(log_entries), ["a", "b", "a", "b"], "every second tick")
	assert_eq(ended, ["a", "b"], "each contact ends once")


func test_the_chain_stays_on_its_targets_while_it_fades() -> void:
	_target("a", Vector2(100, 0))
	var b := _target("b", Vector2(100, 80))
	var c := _target("c", Vector2(100, 160))
	await idle(2)
	var d := _chain(2)
	d.active_sec = 0.1
	d.fade_sec = 1.0
	var l := _fire(d)
	step_factory(3, DT)
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_FADING)
	b.position = Vector2(130, 80)
	c.queue_free()
	await idle(1)
	step_factory(1, DT)
	assert_eq(l.get_beam_points(0), PackedVector2Array([Vector2.ZERO, Vector2(100, 0), Vector2(130, 80), Vector2(100, 160)]), "on b, and where c died")


func test_a_full_answer_of_the_physics_server_never_hides_the_nearest() -> void:
	_target("a", Vector2(100, 0), 4.0)
	for i in 400: # a crowd at the edge of the range
		if i == 200:
			_target("near", Vector2(100, 40), 4.0)
		_target("far%d" % i, Vector2(100, 0) + Vector2.from_angle(0.2 + i * 2.7 / 400.0) * 95.0, 4.0)
	await idle(2)
	var d := _chain(1)
	d.max_hits_per_beam = 4
	d.length = 120.0
	_fire(d)
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "near"], "401 targets around")


func test_a_boss_that_reaches_closer_is_not_nearer_than_its_minion() -> void:
	_target("a", Vector2(100, 0), 4.0)
	_target("boss", Vector2(100, 160), 300.0) # its edge is 10 px away, its middle 160
	_target("minion", Vector2(100, -40), 4.0)
	for i in 100: # and so many around that the search has to narrow
		_target("far%d" % i, Vector2(100, 0) + Vector2.from_angle(PI + 0.3 + i * 2.5 / 100.0) * 45.0, 3.0)
	await idle(2)
	var d := _chain(1, 200.0, 120.0)
	d.aim = LaserData2D.LASER_AIM_LOCK_ON
	_fire(d).set_beam_target(0, get_tree().root.find_child("a", true, false))
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "minion"], "by the middle, like every nearest target")


func test_a_chain_without_limits_among_hundreds_stays_fast() -> void:
	for i in 500:
		_target("t%d" % i, Vector2(100 + (i % 25) * 12, floori(i / 25.0) * 12), 4.0)
	await idle(2)
	var d := _chain(1_000_000, 10_000.0)
	_fire(d)
	var start := work_msec()
	step_factory(5, DT)
	assert_lt(work_msec() - start, time_budget_ms(400), "5 ticks (0.6 s each once: every jump asked for everybody)")
	assert_eq(log_entries.size(), 500, "everybody is hit")


func test_thousands_of_bullets_never_hide_a_target() -> void:
	handle_events(factory)
	_target("a", Vector2(100, 0))
	_target("b", Vector2(100, 90))
	var still := H.make_still_data(6000)
	still.collision_layer = 4
	still.monitorable = true
	still.max_life_time = 60.0
	var rows: Array[Transform2D] = []
	for i in 6000:
		rows.append(Transform2D(0.0, Vector2(20 + (i % 100) * 1.6, 20 + (i / 100) * 1.3)))
	still.transforms = rows
	factory.spawn_volley(still)
	await idle(3)
	_fire(_chain(1))
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "b"], "through the crowd")


func test_a_sweeping_chain_hits_what_it_passes_once() -> void:
	for i in 12:
		_target("t%d" % i, Vector2.from_angle(deg_to_rad(50 + i * 10)) * 200.0, 8.0)
	await idle(2)
	var d := _chain(1, 20.0, 300.0) # nobody within a jump
	d.sweep_speed_degrees = 720.0 # 45 degrees a tick
	_fire(d)
	step_factory(5, DT) # the first tick only stands where it began
	var hits := _names(log_entries)
	hits.sort()
	var all := range(12).map(func(i: int) -> String: return "t%d" % i)
	all.sort()
	assert_eq(hits, all, "everybody, once")


func test_a_handler_may_free_the_next_ones() -> void:
	var targets := []
	for i in 5:
		targets.append(_target("t%d" % i, Vector2(100 + 40 * i, 0)))
	await idle(2)
	factory.laser_hit.connect(func(t: Object, l: LaserVolley2D, i: int, _p: Vector2) -> void:
		var order := l.get_hit_order(i, t)
		if order == 1:
			targets[2].free()
			targets[3].queue_free())
	var l := _fire(_chain(4))
	step_factory(2, DT)
	assert_eq(_names(log_entries), ["t0", "t1", "t4"], "the gone ones are skipped")
	assert_true(l.is_laser_active(), "and the laser goes on")


func test_every_beam_and_every_laser_chains_on_its_own() -> void:
	_target("a", Vector2(100, 0))
	_target("b", Vector2(100, 60))
	_target("c", Vector2(100, 120))
	await idle(2)
	var two: Array[Transform2D] = [Transform2D(), Transform2D(0.0, Vector2(0, 120))]
	factory.spawn_laser(_chain(1), two)
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["a", "b", "c", "b"], "b is hit by both")


func test_only_beams_chain_and_the_inspector_says_so() -> void:
	var d := _chain(3)
	var shown := func(property: String) -> bool:
		for p in d.get_property_list():
			if p.name == property:
				return p.usage & PROPERTY_USAGE_EDITOR != 0
		return false
	assert_eq([shown.call("chain_jumps"), shown.call("chain_range")], [true, true])
	d.chain_jumps = 0
	assert_eq([shown.call("chain_jumps"), shown.call("chain_range")], [true, false], "off")
	d.chain_jumps = 3
	d.type = LaserData2D.LASER_BOLT
	assert_eq([shown.call("chain_jumps"), shown.call("chain_range")], [false, false], "a bolt")
	_target("a", Vector2(100, 0))
	_target("b", Vector2(100, 60))
	await idle(2)
	d.length = 60.0
	_fire(d)
	step_factory(4, DT)
	assert_eq(_names(log_entries), ["a"], "flies on")
	d.chain_jumps = -1
	d.chain_range = -5.0
	expect_error_sequence([
		"LaserData2D: chain_jumps must be >= 0 (0 = the beam does not jump), keeping the old value.",
		"LaserData2D: chain_range must be finite and >= 0, keeping the old value.",
	])


func test_the_preset_is_ready_to_fire() -> void:
	var d := LaserData2D.create_preset(LaserData2D.PRESET_CHAIN_LIGHTNING)
	assert_eq([d.chain_jumps, d.aim, d.get_matching_preset()], [3, LaserData2D.LASER_AIM_LOCK_ON, LaserData2D.PRESET_CHAIN_LIGHTNING], "a chain")
	assert_not_null(d.lightning, "drawn as lightning")
	var mine := LaserLightning2D.create(LaserLightning2D.COLOR_RED)
	d.lightning = mine
	d.apply_preset(LaserData2D.PRESET_LOCK_ON)
	assert_eq(d.chain_jumps, 0, "another preset ends the chain")
	d.apply_preset(LaserData2D.PRESET_CHAIN_LIGHTNING)
	assert_eq(d.lightning, mine, "never the user's own look")


# ---- Against a plain search -----------------------------------------------------------


## What the chain must be: from the first target on the beam always to the
## nearest unused one whose square the circle around the last one touches and no
## wall stands before.
func _search(targets: Array, first: Area2D, jumps: int, range_px: float, half: float, walls: Array) -> Array:
	var chain := [first]
	while chain.size() <= jumps:
		var from: Vector2 = chain[-1].position if chain.size() > 1 else Vector2(first.position.x, 0)
		var best: Area2D = null
		for t: Area2D in targets:
			if t in chain:
				continue
			var closest := from.clamp(t.position - Vector2(half, half), t.position + Vector2(half, half))
			if closest.distance_to(from) > range_px:
				continue
			var walled := false
			for w: Rect2 in walls:
				walled = walled or _crosses(from, t.position, w)
			if walled:
				continue
			if best == null or t.position.distance_to(from) < best.position.distance_to(from):
				best = t
		if best == null:
			break
		chain.append(best)
	return chain.map(func(t: Area2D) -> String: return str(t.name))


func _crosses(a: Vector2, b: Vector2, box: Rect2) -> bool:
	if box.has_point(a): # Godot's ray starts inside it: no hit
		return false
	if box.has_point(b):
		return true
	var c := [box.position, box.position + Vector2(box.size.x, 0), box.end, box.position + Vector2(0, box.size.y)]
	for i in 4:
		if Geometry2D.segment_intersects_segment(a, b, c[i], c[(i + 1) % 4]) != null:
			return true
	return false


func test_random_battles_chain_like_a_plain_search() -> void:
	var seeds := int(OS.get_environment("CHAIN_SEEDS")) if OS.has_environment("CHAIN_SEEDS") else 40
	var problems: Array[String] = []
	var longest := 0
	for n in seeds:
		var dice := RandomNumberGenerator.new()
		dice.seed = n + 1
		var targets := []
		var nodes := []
		var half := 5.0
		var crowd := n % 10 == 9 # more than one answer of the physics server
		for i in dice.randi_range(1, 40) if not crowd else 250:
			var t := _target("t%d" % i, Vector2(dice.randf_range(60, 460), dice.randf_range(-200, 200)), half * 2.0)
			targets.append(t)
			nodes.append(t)
		var walls := []
		for i in dice.randi_range(0, 4):
			var size := Vector2(dice.randf_range(4, 60), dice.randf_range(4, 60))
			var at := Vector2(dice.randf_range(60, 460), dice.randf_range(30, 200) * (1 if dice.randf() < 0.5 else -1))
			if absf(at.y) - size.y * 0.5 < 10.0:
				continue # the beam itself stays free
			walls.append(Rect2(at - size * 0.5, size))
			nodes.append(make_wall(at, size, 16))
		await idle(2)
		var d := _chain(dice.randi_range(1, 12), dice.randf_range(20, 220), 500.0)
		if crowd:
			d.chain_jumps = dice.randi_range(10, 80)
			d.chain_range = dice.randf_range(20, 2000)
		d.width = 4.0
		d.wall_mask = 16
		d.max_hits_per_beam = [2, 8, 32][dice.randi() % 3]
		log_entries.clear()
		var first: Area2D = null
		var close_call := false # at the very edge of the beam: the physics server decides
		for t: Area2D in targets:
			close_call = close_call or absf(absf(t.position.y) - half - 2.0) < 0.1
			if absf(t.position.y) < half + 2.0 - 0.01 and (first == null or t.position.x < first.position.x):
				first = t
		var l := _fire(d)
		step_factory(1, DT)
		var expected := _search(targets, first, d.chain_jumps, d.chain_range, half, walls) if first != null else []
		if _names(log_entries) != expected and not close_call:
			problems.append("seed %d: %s instead of %s" % [n, _names(log_entries), expected])
		longest = maxi(longest, log_entries.size())
		l.end_laser(true)
		step_factory(1, DT)
		for node in nodes:
			node.free()
	assert_eq("\n".join(problems.slice(0, 6)), "", "%d battles" % seeds)
	assert_gt(longest, 6, "long chains happened")


# ---- strike_lightning -----------------------------------------------------------------


func test_a_strike_goes_exactly_from_here_to_there() -> void:
	var l := factory.strike_lightning(Vector2(50, 50), Vector2(5000, 700))
	assert_not_null(l, "fired")
	assert_eq(l.get_beam_points(0)[0], Vector2(50, 50), "drawn there before its first tick")
	step_factory(1, DT)
	assert_almost_eq(l.get_beam_points(0)[1], Vector2(5000, 700), Vector2(0.01, 0.01), "however far")
	assert_eq(l.get_laser_data(), factory.get_default_strike(), "the factory's own flash")
	assert_eq([l.get_laser_data().collision_mask, l.get_laser_data().lightning.get_matching_color_preset()], [0, LaserLightning2D.COLOR_BLUE], "blue and harmless")
	step_factory(8, DT)
	assert_false(l.is_laser_active(), "gone by itself")


## One data for flashes of every color and size: they belong to one strike.
## The core keeps its own color, or a red bolt would lose its white heat.
func test_a_strike_has_its_own_color_and_width() -> void:
	var plain := factory.strike_lightning(Vector2.ZERO, Vector2(400, 0))
	var red := factory.strike_lightning(Vector2.ZERO, Vector2(400, 0), null, Color(2.0, 0.1, 0.1), 3.0)
	step_factory(2, DT)
	assert_eq([red.lightning_color, red.width_scale], [Color(2.0, 0.1, 0.1), 3.0])
	assert_eq([plain.get_current_width(), red.get_current_width()], [8.0, 24.0])
	var colors := []
	for l: LaserVolley2D in [plain, red]:
		var arcs: PackedColorArray = l.debug_get_lightning(1.0)["arcs"]["colors"]
		var glow: PackedColorArray = l.debug_get_lightning(1.0)["glow"]["colors"]
		colors.append([arcs[0].r > arcs[0].b, glow[0].r > glow[0].b, arcs[-1].b > 0.5])
	assert_eq(colors, [[false, false, true], [true, true, true]], "arc and glow are red, the core stays")
	assert_eq(factory.get_default_strike().lightning.get_matching_color_preset(), LaserLightning2D.COLOR_BLUE, "the data stays")
	red.lightning_color = Color(0, 0, 0, 0)
	assert_eq(red.debug_get_lightning(1.0)["arcs"]["colors"][0].r > 0.5, false, "transparent = the data's color")
	red.lightning_color = Color(NAN, 0, 0)
	assert_null(factory.strike_lightning(Vector2.ZERO, Vector2.ONE, null, Color(INF, 0, 0)))
	assert_null(factory.strike_lightning(Vector2.ZERO, Vector2.ONE, null, Color.RED, -1.0))
	expect_error_sequence([
		"set_lightning_color: lightning_color must be finite, keeping the old value.",
		"strike_lightning: color must be finite, nothing fired.",
		"strike_lightning: width_scale must be finite and >= 0, nothing fired.",
	])


func test_a_strike_stays_on_its_nodes_and_where_the_target_died() -> void:
	var tower := Node2D.new()
	add(tower)
	tower.rotation = 1.0
	tower.position = Vector2(10, 10)
	var enemy := _target("enemy", Vector2(300, 0))
	await idle(2)
	var d := LaserData2D.create_preset(LaserData2D.PRESET_INSTANT_BEAM)
	d.length = 5.0 # a strike does not care
	d.collision_mask = 4
	d.active_sec = 5.0
	var l := factory.strike_lightning(tower, enemy, d)
	step_factory(1, DT)
	assert_eq(_names(log_entries), ["enemy"], "it hits")
	tower.position = Vector2(20, -10)
	enemy.position = Vector2(320, 40)
	step_factory(1, DT)
	assert_almost_eq(l.get_beam_points(0)[0], Vector2(20, -10), Vector2(0.01, 0.01), "from the tower")
	assert_almost_eq(l.get_beam_points(0)[1], Vector2(320, 40), Vector2(0.01, 0.01), "to the enemy")
	enemy.queue_free()
	await idle(1)
	step_factory(1, DT)
	assert_almost_eq(l.get_beam_points(0)[1], Vector2(320, 40), Vector2(0.01, 0.01), "where it died")
	tower.free()
	step_factory(1, DT)
	assert_almost_eq(l.get_beam_points(0)[0], Vector2(20, -10), Vector2(0.01, 0.01), "from where the tower stood")


func test_a_strike_chains_from_its_target() -> void:
	_target("before", Vector2(100, 0))
	var boss := _target("boss", Vector2(200, 0))
	_target("minion", Vector2(240, 30))
	await idle(2)
	factory.strike_lightning(Vector2.ZERO, boss, _strike_chain())
	step_factory(1, DT)
	assert_eq(log_entries, [["boss", 0], ["minion", 1]], "the boss first, then its minion")


func _strike_chain() -> LaserData2D:
	var d := LaserData2D.create_preset(LaserData2D.PRESET_CHAIN_LIGHTNING)
	d.collision_mask = 4
	d.chain_range = 60.0
	return d


func test_bad_strikes_are_refused() -> void:
	var gone := Node2D.new()
	var loose := Node2D.new() # never in the tree
	add(gone)
	gone.free()
	var bolt := LaserData2D.create_preset(LaserData2D.PRESET_BOLT)
	assert_null(factory.strike_lightning(null, Vector2.ZERO))
	assert_null(factory.strike_lightning(Vector2.ZERO, gone))
	assert_null(factory.strike_lightning(Vector2.ZERO, loose))
	assert_null(factory.strike_lightning(Vector2(NAN, 0), Vector2.ZERO))
	assert_null(factory.strike_lightning(Vector2.ZERO, Vector2.ONE, bolt))
	expect_error_sequence([
		"strike_lightning: from must be a Vector2 or a Node2D in the scene tree, nothing fired.",
		"strike_lightning: to must be a Vector2 or a Node2D in the scene tree, nothing fired.",
		"strike_lightning: to must be a Vector2 or a Node2D in the scene tree, nothing fired.",
		"strike_lightning: from must be at a finite position, nothing fired.",
		"strike_lightning: data must be a Beam (LaserData2D.type), nothing fired.",
	])
	loose.free()
	var l := factory.strike_lightning(Vector2(7, 7), Vector2(7, 7))
	step_factory(2, DT)
	assert_almost_eq(l.get_beam_length(0), 0.0, 0.01, "from a point to itself: nothing to draw, nothing to fear")


func test_a_pooled_strike_is_a_plain_laser_again() -> void:
	var strike := factory.strike_lightning(Vector2.ZERO, Vector2(900, 0))
	step_factory(8, DT)
	var l := _fire(H.make_laser(0.0, 0.0, 0.0))
	assert_eq(l, strike, "the same laser")
	step_factory(1, DT)
	assert_eq(l.get_beam_points(0)[1], Vector2(400, 0), "its own length and aim")


func test_a_factory_that_is_paused_or_frozen_keeps_its_chain() -> void:
	_target("a", Vector2(100, 0))
	_target("b", Vector2(100, 60))
	await idle(2)
	var l := _fire(_chain(1))
	step_factory(1, DT)
	var line := l.get_beam_points(0)
	factory.time_scale = 0.0
	step_factory(3, DT)
	assert_eq(l.get_beam_points(0), line, "time stands still")
	assert_eq(_names(log_entries), ["a", "b"], "no second hit")


func test_freeing_the_first_target_keeps_the_next_hit_order_until_rescan() -> void:
	var first := _target("first", Vector2(100, 0))
	var next := _target("next", Vector2(140, 0))
	await idle(2)
	var beam := _fire(_chain(1))
	step_factory(1, DT)
	assert_eq(beam.get_pierced_targets(0), [first, next])
	first.free()
	assert_eq(beam.get_pierced_targets(0), [next])
	assert_eq(beam.get_hit_order(0, next), 1, "the freed target keeps its place")
	step_factory(1, DT)
	assert_eq(beam.get_hit_order(0, next), 0, "the next scan closes the gap")
