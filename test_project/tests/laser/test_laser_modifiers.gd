extends BlastTest
## LaserSpawner2D.modifiers (LaserModifiers2D): upgrades for a laser gun.
## Contracts: a modified gun plays exactly like a plain one whose laser data
## holds the products and sums (the oracle of the twin test); nothing the user
## owns is written; the list is read at every shot; lasers in flight keep what
## they were fired with while edits of the data still reach them; the pool
## forgets everything. MOD_SEEDS=<n> soaks the twin, MOD_FROM=<n> starts there.

const DT := 1.0 / 64.0 # exact binary steps
const SCALES := ["width_scale", "length_scale", "speed_scale", "charge_time_scale", "active_time_scale"]


func _mod(values: Dictionary) -> LaserModifiers2D:
	var m := LaserModifiers2D.new()
	for key: String in values:
		assert_true(key in m, key)
		m.set(key, values[key])
	return m


func _gun(data: LaserData2D, at := Vector2.ZERO, beams := 1) -> LaserSpawner2D:
	var sp := LaserSpawner2D.new()
	sp.shooting_enabled = false
	sp.position = at
	sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_FAN
	sp.helper_bullets_amount = beams
	sp.helper_fan_spread = deg_to_rad(30.0)
	sp.laser_data = data
	add(sp)
	sp.set_bullet_factory(factory)
	return sp


func _shot(sp: LaserSpawner2D) -> LaserVolley2D:
	var fired: Array = []
	sp.laser_fired.connect(func(l: LaserVolley2D, _n: int) -> void: fired.append(l), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fires")
	return fired[0] if fired.size() > 0 else null


## Everything a laser spawner reports.
func _record(sp: LaserSpawner2D, into: Array) -> void:
	sp.laser_hit.connect(func(t: Node2D, _l, beam: int, p: Vector2) -> void: into.append(["hit", str(t.get_meta(&"slot", -1)), beam, p.snappedf(0.01)]))
	sp.laser_pierce_started.connect(func(t: Node2D, _l, beam: int, _p) -> void: into.append(["start", str(t.get_meta(&"slot", -1)), beam]))
	sp.laser_pierce_ended.connect(func(t: Node2D, _l, beam: int) -> void: into.append(["end", str(t.get_meta(&"slot", -1)), beam]))
	sp.laser_wall_hit.connect(func(_l, beam: int, p: Vector2, n: Vector2) -> void: into.append(["wall", beam, p.snappedf(0.01), n.snappedf(0.01)]))
	sp.laser_phase_changed.connect(func(_l, phase: int) -> void: into.append(["phase", phase]))
	sp.laser_finished.connect(func(_l) -> void: into.append(["finished"]))


## The same targets and walls for the same `rng`.
func _arena(rng: RandomNumberGenerator) -> Node2D:
	var arena := Node2D.new()
	add(arena)
	for i in 7:
		var t := make_area(Vector2(rng.randf_range(40, 420), rng.randf_range(-110, 110)), Vector2(24, 24))
		t.set_meta(&"slot", i)
		t.reparent(arena)
	for i in 3:
		var wall := make_wall(Vector2(rng.randf_range(150, 450), rng.randf_range(-150, 150)), Vector2(16, 160), [16, 20][i % 2])  # layer 20: a target too, if it were no wall
		wall.rotation = rng.randf_range(-0.6, 0.6)
		wall.reparent(arena)
	return arena


func test_a_modified_gun_plays_like_a_plain_one_with_the_products() -> void:
	var from := int(OS.get_environment("MOD_FROM")) if OS.has_environment("MOD_FROM") else 0
	var seeds := int(OS.get_environment("MOD_SEEDS")) if OS.has_environment("MOD_SEEDS") else 24
	var events := 0
	for s in range(from, from + seeds):
		var rng := RandomNumberGenerator.new()
		rng.seed = s * 7919 + 5
		var d := H.make_laser([0.0, 0.25][rng.randi() % 2], [0.0, 0.125][rng.randi() % 2], [0.5, 1.0][rng.randi() % 2], 0.125, rng.randf_range(80, 260))
		d.type = rng.randi_range(0, 2) as LaserData2D.LaserType
		d.width = rng.randf_range(4, 16)
		d.speed = rng.randf_range(150, 700)
		d.hit_interval_sec = [0.0, 0.125, 0.25][rng.randi() % 3]
		d.pierce_limit = [0, 1, 2][rng.randi() % 3]
		d.chain_jumps = [0, 0, 1][rng.randi() % 3]
		d.chain_range = 160.0
		d.reflections = rng.randi_range(0, 1)
		d.wall_mask = [0, 16][rng.randi() % 2]
		var list: Array[LaserModifiers2D] = []
		for i in rng.randi_range(1, 3):
			var values := {extra_pierces = rng.randi_range(-1, 2), extra_chain_jumps = rng.randi_range(0, 2), extra_reflections = rng.randi_range(0, 2), extra_beams = rng.randi_range(0, 2), hit_rate_scale = [0.5, 1.0, 2.0][rng.randi() % 3]}
			for key: String in SCALES:
				values[key] = [0.5, 1.0, 1.5, 2.0][rng.randi() % 4]
			values.reflect_mask = [0, 16][rng.randi() % 2]
			list.append(_mod(values))

		# The oracle: the same gun with the products typed into its data.
		var typed := d.duplicate() as LaserData2D
		var beams := 2
		var pierces := d.pierce_limit
		var reflect := 0
		var extra_reflections := 0
		for m in list:
			typed.width *= m.width_scale
			typed.length *= m.length_scale
			typed.speed *= m.speed_scale
			typed.charge_sec *= m.charge_time_scale
			typed.active_sec *= m.active_time_scale
			typed.hit_interval_sec /= m.hit_rate_scale
			typed.chain_jumps += m.extra_chain_jumps
			extra_reflections += m.extra_reflections
			reflect |= m.reflect_mask
			pierces += m.extra_pierces
			beams += m.extra_beams
		typed.reflections += extra_reflections
		if extra_reflections > 0:
			typed.wall_mask |= reflect
		if d.pierce_limit > 0:
			typed.pierce_limit = maxi(pierces, 1)

		# One after the other in the same place: float32 rounds alike.
		var traces: Array = []
		for k in 2:
			var same := RandomNumberGenerator.new()
			same.seed = rng.seed + 1
			var arena := _arena(same)
			var sp := _gun(typed if k == 1 else d, Vector2.ZERO, beams if k == 1 else 2)
			if k == 0:
				sp.modifiers = list
			var trace: Array = []
			_record(sp, trace)
			await idle(2)
			var laser := _shot(sp)
			for tick in 150:
				step_factory(1, DT)
				if laser.is_pooled():
					break
				for b in laser.get_beam_count():
					trace.append(["tick", tick, b, laser.get_beam_end(b).snappedf(0.01), snappedf(laser.get_beam_length(b), 0.01), snappedf(laser.get_current_width(), 0.001)])
			traces.append(trace)
			sp.free()
			arena.free()
			factory.clear_active_lasers()
			await idle(2)
		for i in maxi(traces[0].size(), traces[1].size()):
			var got: Variant = traces[0][i] if i < traces[0].size() else "nothing"
			var want: Variant = traces[1][i] if i < traces[1].size() else "nothing"
			if str(got) != str(want):
				fail_test("seed %d parts at entry %d: %s, the typed-in gun: %s" % [s, i, got, want])
				return
		events += traces[0].filter(func(e: Array) -> bool: return e[0] != "tick").size()
	assert_gt(events, seeds * 5, "something happened")


func test_defaults_change_nothing() -> void:
	var d := H.make_laser(0.25, 0.0, 0.5, 0.0, 300.0)
	var sp := _gun(d, Vector2.ZERO, 3)
	var plain := _shot(sp)
	step_factory(1, DT)
	var before := [plain.get_beam_count(), plain.get_beam_end(2), plain.get_phase()]
	plain.end_laser(false)
	step_factory(1, DT)
	sp.modifiers = [LaserModifiers2D.new(), null]
	var same := _shot(sp)
	step_factory(1, DT)
	assert_eq([same.get_beam_count(), same.get_beam_end(2), same.get_phase()], before, "the same laser")
	assert_true(Array(sp.get_setup_warnings()).has("modifiers[1] is empty."), "an empty slot is named")


## Power-ups come and go: added, edited, switched off, appended in place.
func test_every_way_to_change_the_list_reaches_the_next_shot() -> void:
	var sp := _gun(H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0))
	var longer := _mod({length_scale = 2.0})
	sp.modifiers = [longer]
	var first := _shot(sp)
	assert_almost_eq(first.get_beam_length(0), 200.0, 0.01, "longer")
	longer.length_scale = 3.0
	assert_almost_eq(_shot(sp).get_beam_length(0), 300.0, 0.01, "edited")
	var list := sp.modifiers
	list.append(_mod({length_scale = 2.0, extra_beams = 1}))
	var stacked := _shot(sp)
	assert_almost_eq(stacked.get_beam_length(0), 600.0, 0.01, "appended in place: the products")
	assert_eq(stacked.get_beam_count(), 2, "and one more beam")
	longer.enabled = false
	assert_almost_eq(_shot(sp).get_beam_length(0), 200.0, 0.01, "switched off")
	sp.modifiers = []
	assert_almost_eq(_shot(sp).get_beam_length(0), 100.0, 0.01, "the plain gun")
	step_factory(1, DT)
	assert_almost_eq(first.get_beam_length(0), 200.0, 0.01, "the first one keeps what it was fired with")
	sp.laser_data.length = 150.0
	step_factory(1, DT)
	assert_almost_eq(first.get_beam_length(0), 300.0, 0.01, "and still follows its data")


func test_nothing_of_the_user_is_written() -> void:
	var d := H.make_laser(0.25, 0.0, 0.5, 0.0, 300.0)
	var sp := _gun(d, Vector2.ZERO, 3)
	var state := func() -> Array:
		var out: Array = [sp.helper_bullets_amount, sp.helper_fan_spread, sp.shoot_interval_sec]
		for p in d.get_property_list():
			if p["usage"] & PROPERTY_USAGE_STORAGE:
				out.append(d.get(p["name"]))
		return out
	var before: Array = state.call()
	sp.modifiers = [_mod({width_scale = 2.0, length_scale = 2.0, speed_scale = 2.0, charge_time_scale = 0.0, active_time_scale = 3.0, hit_rate_scale = 4.0, extra_beams = 4, fire_rate_scale = 2.0, extra_pierces = 2, extra_chain_jumps = 1, extra_reflections = 2, reflect_mask = 16, custom_data = Resource.new()})]
	_shot(sp)
	step_factory(20, DT)
	assert_eq(state.call(), before, "untouched")


func test_the_trigger() -> void:
	var sp := _gun(H.make_laser(0.0, 0.0, 0.1, 0.0))
	sp.shoot_interval_sec = 1.0
	sp.modifiers = [_mod({fire_rate_scale = 4.0})]
	watch_signals(sp)
	sp.shooting_enabled = true
	await idle(61)
	assert_between(get_signal_emit_count(sp, "laser_fired"), 4, 5, "four shots a second")


func test_a_charge_time_of_zero_fires_at_once() -> void:
	var sp := _gun(H.make_laser(0.5, 0.0, 0.0, 0.0))
	sp.modifiers = [_mod({charge_time_scale = 0.0}), _mod({charge_time_scale = 4.0})]
	var l := _shot(sp)
	step_factory(1, DT)
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_ACTIVE, "no warning, whatever the others say")


func test_custom_data() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0)
	d.custom_data = Resource.new()
	var sp := _gun(d)
	assert_same(_shot(sp).custom_data, d.custom_data, "the data's")
	var hot := Resource.new()
	var hotter := Resource.new()
	sp.modifiers = [_mod({custom_data = hot}), _mod({custom_data = hotter}), _mod({})]
	var seen: Array = []
	sp.laser_fired.connect(func(l: LaserVolley2D, _n) -> void: seen.append(l.custom_data))
	_shot(sp)
	assert_same(seen[0], hotter, "the last one that has some, from the first signal on")


func test_one_laser_takes_upgrades_of_its_own() -> void:
	var t: Array[Transform2D] = [Transform2D()]
	var l := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0), t)
	step_factory(1, DT)
	var mark := Resource.new()
	l.set_modifiers([_mod({length_scale = 2.0, width_scale = 3.0, custom_data = mark}), null])
	step_factory(1, DT)
	assert_almost_eq(l.get_beam_length(0), 200.0, 0.01, "longer")
	assert_almost_eq(l.get_current_width(), l.get_laser_data().width * 3.0, 0.01, "wider")
	assert_same(l.custom_data, mark, "marked")
	l.set_modifiers([Resource.new()])
	expect_error_sequence(["set_modifiers: every entry must be a LaserModifiers2D or null, keeping the old ones."])
	l.set_modifiers([])
	step_factory(1, DT)
	assert_almost_eq(l.get_beam_length(0), 100.0, 0.01, "plain again")
	l.set_modifiers([_mod({length_scale = 5.0})])
	l.end_laser(false)
	step_factory(2, DT)
	assert_true(l.is_pooled(), "pooled")
	var again := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0), t)
	assert_same(again, l, "the same node")
	assert_almost_eq(again.get_beam_length(0), 100.0, 0.01, "the pool forgets them")
	assert_null(again.custom_data, "and the mark")


func test_the_preview_draws_the_modified_beams() -> void:
	var sp := _gun(H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0), Vector2.ZERO, 3)
	sp.show_pattern_preview = true
	sp.show_preview_during_runtime = true
	await idle(6)
	assert_eq(sp.debug_get_preview_arrows()["dirs"].size(), 3, "plain")
	assert_almost_eq(float(sp.debug_get_preview_arrows()["beam_length"]), 100.0, 0.01, "100 px")
	sp.modifiers = [_mod({extra_beams = 2, length_scale = 2.0})]
	await idle(6)
	var arrows: Dictionary = sp.debug_get_preview_arrows()
	assert_eq(arrows["dirs"].size(), 5, "five beams")
	assert_almost_eq(float(arrows["beam_length"]), 200.0, 0.01, "twice as long")
	sp.modifiers.append(_mod({length_scale = 2.0, width_scale = 2.0}))
	_shot(sp)
	await idle(6)
	arrows = sp.debug_get_preview_arrows()
	assert_almost_eq(float(arrows["beam_length"]), 400.0, 0.01, "an array edited in place shows with the next shot")
	assert_almost_eq(float(arrows["beam_width"]), sp.laser_data.width * 2.0, 0.01, "as wide as it fires")


## A turret aims ahead by what its bolts really fly at.
func test_a_turret_leads_with_the_modified_speed() -> void:
	var aimed: Array = []
	for k in 2:
		var target := make_area(Vector2(0, -300), Vector2(20, 20))
		target.add_to_group(&"led")
		var turret := BulletTurret2D.new()
		turret.target_group = &"led"
		turret.lead_target = true
		var d := H.make_laser(0.0, 0.0, 0.0, 0.0)
		d.type = LaserData2D.LASER_BOLT
		d.speed = [200.0, 300.0][k]
		var sp := LaserSpawner2D.new()
		sp.shooting_enabled = false
		sp.pattern_source = LaserSpawner2D.PATTERN_FROM_SELF
		sp.laser_data = d
		sp.modifiers = [_mod({speed_scale = [1.5, 1.0][k]})]
		turret.add_child(sp)
		add(turret)
		sp.set_bullet_factory(factory)
		for i in 60:
			target.position.x += 1.5
			await idle(1)
		aimed.append(turret.rotation)
		turret.free()
		target.free()
	assert_almost_eq(aimed[0], aimed[1], 0.0001, "like a gun with that speed")


func test_broken_values_are_refused() -> void:
	var m := _mod({width_scale = 2.0, extra_pierces = 3, min_beam_angle_degrees = 5.0})
	m.width_scale = 0.0
	m.width_scale = NAN
	m.charge_time_scale = -1.0
	m.min_beam_angle_degrees = 361.0
	m.extra_chain_jumps = -1
	m.extra_reflections = -1
	m.reflect_mask = -1
	m.extra_pierces = 1 << 40
	m.custom_data = m
	expect_error_sequence([
		"LaserModifiers2D: width_scale must be finite and > 0, keeping the old value.",
		"LaserModifiers2D: width_scale must be finite and > 0, keeping the old value.",
		"LaserModifiers2D: charge_time_scale must be finite and >= 0, keeping the old value.",
		"LaserModifiers2D: min_beam_angle_degrees must be between 0 and 360 (0 = off), keeping the old value.",
		"LaserModifiers2D: extra_chain_jumps must be >= 0, keeping the old value.",
		"LaserModifiers2D: extra_reflections must be >= 0, keeping the old value.",
		"LaserModifiers2D: reflect_mask must be between 0 and 4294967295, keeping the old value.",
		"LaserModifiers2D: extra_pierces must fit an int, keeping the old value.",
		"LaserModifiers2D: custom_data can't be the modifiers themselves, keeping the old value.",
	])
	assert_eq([m.width_scale, m.extra_pierces, m.min_beam_angle_degrees], [2.0, 3, 5.0], "kept")
	var sp := _gun(H.make_laser())
	sp.modifiers = [m]
	sp.set("modifiers", [BulletModifiers2D.new()])
	for err in get_errors(): # Godot's own typed-array refusal, or the plugin's
		err.handled = true
	assert_eq(sp.modifiers, [m] as Array[LaserModifiers2D], "kept")


## Stacked past what float32 holds: a value stops growing, a shot still fires.
func test_absurd_stacks_still_fire_finite_lasers(type: int = use_parameters([0, 1, 2])) -> void:
	make_wall(Vector2(200, 0), Vector2(20, 200), 16)
	make_wall(Vector2(-200, 0), Vector2(20, 200), 16)
	make_area(Vector2(100, 0), Vector2(20, 60))
	await idle(2)
	var d := H.make_laser(0.1, 0.0, 0.1, 0.0)
	d.type = type as LaserData2D.LaserType
	var sp := _gun(d)
	var huge := _mod({width_scale = 1e30, length_scale = 1e30, speed_scale = 1e30, active_time_scale = 1e30, hit_rate_scale = 1e30, extra_beams = 3, spread_scale = 1e30, extra_reflections = 2147483647, reflect_mask = 16, extra_chain_jumps = 2147483647, extra_pierces = 2147483647})
	sp.modifiers = [huge, huge, huge]
	var l := _shot(sp)
	var started := Time.get_ticks_msec()
	for i in 12:
		step_factory(1, DT)
		for b in l.get_beam_count():
			assert_true(l.get_beam_end(b).is_finite() and is_finite(l.get_beam_length(b)), "finite")
	assert_lt(Time.get_ticks_msec() - started, 4000, "and in no time")
	expect_no_errors()
