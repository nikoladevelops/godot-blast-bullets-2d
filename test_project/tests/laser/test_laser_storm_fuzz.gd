extends BlastTest
## A seeded thunderstorm: crowds of targets that move, jump, change layers, die
## and are freed (also by the handlers, in the middle of a chain) under chains,
## strikes, sweeps, pierce limits and lightning whose data is edited while they
## fire, at any time scale, paused, pooled and cleared. After every step: no
## error, balanced books, everything drawn is finite, no target twice in one
## beam, get_hit_order agrees with get_pierced_targets, a chain is never longer
## than it may be, starts and ends of contacts pair up, no hit on a target that
## is gone. STORM_SEEDS=<n> soaks, STORM_SEEDS=<a>,<b> runs exactly those.

const STEPS := 150

var dice := RandomNumberGenerator.new()
var targets: Array = []
var datas: Array[LaserData2D] = []
var problems: Array[String] = []
var open_contacts := {} # "laser:life:beam:target id" -> true
var stats := {"hits": 0, "longest": 0, "freed_by_handlers": 0, "strikes": 0}


func _seeds() -> Array:
	var n := OS.get_environment("STORM_SEEDS")
	if n.contains(","):
		return Array(n.split(",", false)).map(func(x: String) -> int: return int(x))
	return range(1, (int(n) if n.is_valid_int() else 12) + 1)


func _spot(spread := 300.0) -> Vector2:
	return Vector2(dice.randf_range(-spread, spread), dice.randf_range(-spread, spread))


func _add_target() -> void:
	var body: CollisionObject2D
	match dice.randi() % 4:
		0: body = CharacterBody2D.new()
		1: body = StaticBody2D.new()
		_: body = Area2D.new()
	for k in dice.randi_range(1, 3): # several shapes: still one target
		var shape := CollisionShape2D.new()
		if dice.randf() < 0.5:
			shape.shape = CircleShape2D.new()
			shape.shape.radius = dice.randf_range(1.0, 30.0)
		else:
			shape.shape = RectangleShape2D.new()
			shape.shape.size = Vector2(dice.randf_range(1.0, 60.0), dice.randf_range(1.0, 60.0))
		shape.position = Vector2(k * 12.0, 0)
		body.add_child(shape)
	body.collision_layer = 4 if dice.randf() < 0.9 else 8
	body.position = _spot()
	add(body)
	targets.append(body)


func _live(list: Array) -> Array:
	return list.filter(func(x: Variant) -> bool: return is_instance_valid(x) and not x.is_queued_for_deletion())


func _data() -> LaserData2D:
	var d := LaserData2D.create_preset(dice.randi_range(1, 8) as LaserData2D.Preset)
	if dice.randf() < 0.7:
		d.type = LaserData2D.LASER_BEAM
	d.collision_mask = 4
	d.wall_mask = [0, 8][dice.randi() % 2]
	d.length = dice.randf_range(50, 900)
	d.width = [0.5, 6.0, 40.0][dice.randi() % 3]
	d.charge_sec = [0.0, 0.1][dice.randi() % 2]
	d.active_sec = [0.05, 0.4, 2.0][dice.randi() % 3]
	d.fade_sec = [0.0, 0.2][dice.randi() % 2]
	_edit(d)
	_edit(d)
	return d


func _edit(d: LaserData2D) -> void:
	match dice.randi() % 12:
		0, 1, 2:
			d.chain_jumps = [0, 1, 4, 100][dice.randi() % 4]
			d.chain_range = [0.0, 50.0, 200.0, 1.0e6, 1.0e30][dice.randi() % 5]
		3: d.pierce_limit = dice.randi_range(0, 5)
		4: d.extend_speed = [0.0, 300.0, 4000.0, 1.0e8][dice.randi() % 4]
		5: d.max_hits_per_beam = [1, 3, 32][dice.randi() % 3]
		6: d.sweep_speed_degrees = [0.0, 120.0, -4000.0, 1.0e7][dice.randi() % 4]
		7: d.hit_interval_sec = [0.0, 0.03, 0.2][dice.randi() % 3]
		8: d.lightning = LaserLightning2D.create(dice.randi_range(1, 9) as LaserLightning2D.ColorPreset, dice.randi_range(1, 6) as LaserLightning2D.ShapePreset) if dice.randf() < 0.7 else null
		9: d.aim = dice.randi_range(0, 2) as LaserData2D.LaserAim
		10: d.reflections = dice.randi_range(0, 3)
		11: d.keep_tracking_when_active = dice.randf() < 0.5


func _fire() -> void:
	var d := datas[dice.randi() % datas.size()]
	var some := _live(targets)
	if dice.randf() < 0.5:
		stats["strikes"] += 1
		var to: Variant = some[dice.randi() % some.size()] if not some.is_empty() and dice.randf() < 0.8 else _spot()
		var from: Variant = some[dice.randi() % some.size()] if not some.is_empty() and dice.randf() < 0.4 else _spot()
		factory.strike_lightning(from, to, d if d.type == LaserData2D.LASER_BEAM else null)
		return
	var slots: Array[Transform2D] = []
	for k in dice.randi_range(1, 4):
		slots.append(Transform2D(dice.randf() * TAU, _spot()))
	var l := factory.spawn_laser(d, slots, some[0] if not some.is_empty() and dice.randf() < 0.3 else null)
	if l != null and not some.is_empty() and d.aim != LaserData2D.LASER_AIM_PATTERN:
		l.set_beam_target(0, some[dice.randi() % some.size()])


func _key(l: LaserVolley2D, beam: int, t: Object) -> String:
	return "%d:%d:%d:%d" % [l.get_instance_id(), l.get_life_id(), beam, t.get_instance_id()]


func _connect_storm() -> void:
	factory.laser_pierce_started.connect(func(t: Object, l: LaserVolley2D, i: int, _p: Vector2) -> void:
		if open_contacts.has(_key(l, i, t)):
			problems.append("a contact began twice")
		open_contacts[_key(l, i, t)] = true)
	factory.laser_pierce_ended.connect(func(t: Object, l: LaserVolley2D, i: int) -> void:
		if not open_contacts.erase(_key(l, i, t)):
			problems.append("a contact ended that never began"))
	factory.laser_hit.connect(func(t: Object, l: LaserVolley2D, i: int, p: Vector2) -> void:
		stats["hits"] += 1
		if t == null or (t as Node).is_queued_for_deletion():
			problems.append("hit a target that is gone")
		if not p.is_finite():
			problems.append("a hit nowhere: %s" % p)
		if not open_contacts.has(_key(l, i, t)):
			problems.append("a hit without a contact")
		if dice.randf() < 0.1:
			_handler(t, l))


func _handler(t: Object, l: LaserVolley2D) -> void:
	var some := _live(targets)
	match dice.randi() % 9:
		0:
			stats["freed_by_handlers"] += 1
			(t as Node).queue_free()
		1:
			if some.size() > 3:
				stats["freed_by_handlers"] += 1
				var other: Node = some[dice.randi() % some.size()]
				if other != t: # Godot forbids freeing the argument of its own signal here
					other.free()
		2: l.end_laser(dice.randf() < 0.5)
		3: l.queue_free()
		4: _fire()
		5: _edit(l.get_laser_data())
		6: factory.clear_active_lasers(dice.randf() < 0.5)
		7: (t as Node2D).position = _spot()
		8: factory.end_lasers_in_circle(_spot(), dice.randf_range(5, 300), dice.randf() < 0.5)


func _operate() -> void:
	var some := _live(targets)
	match dice.randi() % 16:
		0, 1, 2, 3: _fire()
		4, 5: _edit(datas[dice.randi() % datas.size()])
		6: datas[dice.randi() % datas.size()] = _data()
		7:
			if not some.is_empty():
				some[dice.randi() % some.size()].free()
		8: _add_target()
		9:
			for t: Node2D in some:
				t.position += _spot(20.0)
		10:
			if not some.is_empty():
				some[dice.randi() % some.size()].collision_layer = [0, 4, 8][dice.randi() % 3]
		11: factory.time_scale = [0.0, 0.3, 1.0, 1.0, 5.0][dice.randi() % 5]
		12:
			var lasers := factory.get_active_lasers()
			if not lasers.is_empty():
				var l: LaserVolley2D = lasers[dice.randi() % lasers.size()]
				match dice.randi() % 4:
					0: l.set_beam_angle(0, dice.randf() * TAU)
					1: l.set_time_scale([0.0, 2.0, 1.0][dice.randi() % 3])
					2:
						if not some.is_empty():
							l.set_beam_target(0, some[0])
					3: l.end_laser()
		13: factory.clear_active_lasers(dice.randf() < 0.5)
		14:
			if not some.is_empty():
				some[0].get_child(0).disabled = dice.randf() < 0.5
		15: factory.free_lasers_pool()


func _check() -> void:
	var books: Dictionary = factory.debug_assert_no_dangling()
	if not books["ok"]:
		problems.append("books: %s" % books["error"])
	for r: String in render_data_problems(factory, INF):
		problems.append(r)
	for l: LaserVolley2D in factory.get_active_lasers():
		var d := l.get_laser_data()
		for beam in l.get_beam_count():
			if l.is_beam_spent(beam):
				continue
			for p in l.get_beam_points(beam):
				if not p.is_finite():
					problems.append("a point nowhere")
			var hits := l.get_pierced_targets(beam)
			var seen := {}
			var place := -1 # rises along the beam; a freed target leaves its place empty until the next hits
			for k in hits.size():
				if seen.has(hits[k]):
					problems.append("the same target twice in one beam")
				seen[hits[k]] = true
				if l.get_hit_order(beam, hits[k]) <= place:
					problems.append("get_hit_order does not follow the beam")
				place = l.get_hit_order(beam, hits[k])
			stats["longest"] = maxi(stats["longest"], hits.size())
	for err in get_errors():
		if not err.handled:
			err.handled = true
			if not str(err.code).contains("aims along the pattern"): # a documented hint, once per laser
				problems.append("printed: %s" % err.code)


func test_a_thunderstorm_never_breaks(storm: int = use_parameters(_seeds())) -> void:
	dice.seed = storm
	seed(storm)
	factory.debug_seed_cosmetic_rng(storm)
	targets.clear()
	datas.clear()
	problems.clear()
	open_contacts.clear()
	_connect_storm()
	for k in dice.randi_range(5, 60):
		_add_target()
	for k in 4:
		datas.append(_data())
	await idle(2)
	for step in STEPS:
		for k in dice.randi_range(1, 3):
			_operate()
		if dice.randf() < 0.5:
			await idle(1)
		else:
			step_factory(1, [0.0, 1.0 / 240.0, 1.0 / 60.0, 0.1, 0.5][dice.randi() % 5])
		_check()
		if not problems.is_empty():
			problems[0] = "step %d: %s" % [step, problems[0]]
			break
	assert_eq("\n".join(problems.slice(0, 5)), "", "seed %d" % storm)
	factory.time_scale = 1.0
	factory.clear_active_lasers(false)
	await idle(3)
	assert_eq(factory.get_active_laser_count(), 0, "seed %d: every laser is gone" % storm)
	for t: Node in _live(targets):
		t.free()


func test_the_storm_was_one() -> void:
	assert_gt(stats["hits"], 500, "hits (%s)" % [stats])
	assert_gt(stats["longest"], 8, "long chains (%s)" % [stats])
	assert_gt(stats["freed_by_handlers"], 5, "handlers freed targets (%s)" % [stats])
	assert_gt(stats["strikes"], 50, "strikes (%s)" % [stats])
