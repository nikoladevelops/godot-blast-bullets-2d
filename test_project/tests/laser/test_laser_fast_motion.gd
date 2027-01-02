extends BlastTest
## A laser hits everything it passes, at any speed, once per pass: a bolt or
## curvy head that flies farther in a tick than its body is long, a beam whose
## end sweeps, spins, tracks or is carried farther in a tick than it is wide.
## What stands on the way counts like at slow speed (walls shield, pierce_limit
## counts along each line, graze, clashes and zones see the same way), and a
## jump (set_beam_angle, a new target of a snapping aim, a teleport) is no way.

const TICK := 1.0 / 60.0

var hits := {}
var ends := {}


func before_each() -> void:
	await super()
	hits.clear()
	ends.clear()
	factory.laser_hit.connect(func(t: Object, _l, _i, _p) -> void: hits[str(t.name)] = hits.get(str(t.name), 0) + 1)
	factory.laser_pierce_ended.connect(func(t: Object, _l, _i) -> void: ends[str(t.name)] = ends.get(str(t.name), 0) + 1)


func _fire(data: LaserData2D, pose := Transform2D.IDENTITY, anchor: Node2D = null) -> LaserVolley2D:
	return factory.spawn_laser(data, [pose], anchor)


func _target(n: String, at: Vector2, size := Vector2(8, 8)) -> Area2D:
	var a := make_area(at, size)
	a.name = n
	return a


## `count` targets on a circle around the origin, T0 at angle 0.
func _circle(count: int, radius: float) -> void:
	for i in count:
		_target("T%d" % i, Vector2.from_angle(TAU * i / count) * radius)


func _beam(length := 700.0, width := 8.0) -> LaserData2D:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, length)
	d.width = width
	return d


## Names of `count` targets with a hit count other than `times`.
func _wrong(count: int, times := 1) -> Array:
	var out := []
	for i in count:
		if hits.get("T%d" % i, 0) != times:
			out.append("T%d: %d" % [i, hits.get("T%d" % i, 0)])
	return out


# ---- Bolts and curvy lasers ------------------------------------------------


func test_a_fast_head_hits_everything_on_its_way(type: int = use_parameters([LaserData2D.LASER_BOLT, LaserData2D.LASER_CURVY])) -> void:
	for i in 20:
		_target("T%d" % i, Vector2(60.0 + i * 97.0, 0.0))
	await idle(2)
	for speed: float in [900.0, 3000.0, 9000.0, 60000.0, 400000.0]:
		for length: float in [2.0, 20.0, 80.0]:
			hits.clear()
			ends.clear()
			var d := H.make_laser(0.0, 0.0, 0.0, 0.0, length)
			d.type = type
			d.speed = speed
			d.width = 6.0
			var l := _fire(d)
			step_factory(ceili(2100.0 / speed * 60.0) + 2)
			assert_eq(_wrong(20), [], "speed %d, length %d: each target once" % [speed, length])
			assert_eq(ends, hits, "speed %d, length %d: every pass ended" % [speed, length])
			l.end_laser(false)
			step_factory(2)


func test_a_fast_waving_head_hits_what_its_path_crosses() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 10.0)
	d.type = LaserData2D.LASER_CURVY
	d.speed = 3600.0
	d.width = 4.0
	d.wave_amplitude = 80.0
	d.wave_frequency = 3.0
	var path: Array[Vector2] = [Vector2.ZERO]
	var l := _fire(d)
	for i in 30:
		step_factory()
		path.append(l.get_beam_end(0))
	l.end_laser(false)
	step_factory(2)
	for i in 29: # in the middle of every tick's flight, 60 px long
		_target("T%d" % i, (path[i] + path[i + 1]) * 0.5)
	await idle(2)
	_fire(d)
	step_factory(30)
	assert_eq(_wrong(29), [], "each target once")


func test_a_fast_bolt_stops_at_the_wall_and_hits_what_stands_before_it() -> void:
	_target("Before", Vector2(100, 0))
	make_wall(Vector2(200, 0), Vector2(20, 200), 16)
	_target("Behind", Vector2(300, 0))
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 20.0)
	d.type = LaserData2D.LASER_BOLT
	d.speed = 30000.0
	d.wall_mask = 16
	_fire(d)
	step_factory(5)
	assert_eq(hits, {"Before": 1})


func test_a_fast_reflected_bolt_hits_on_both_sides_of_the_corner() -> void:
	make_wall(Vector2(410, 0), Vector2(20, 2000), 16)
	var turn := Transform2D(deg_to_rad(45.0), Vector2.ZERO)
	_target("In", Vector2(300, 300))
	_target("Out", Vector2(300, 500))
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 20.0)
	d.type = LaserData2D.LASER_BOLT
	d.speed = 12000.0
	d.wall_mask = 16
	d.reflections = 1
	_fire(d, turn)
	step_factory(8)
	assert_eq(hits, {"In": 1, "Out": 1})


## It lost the rest of the tick's flight at every wall.
func test_a_reflected_head_keeps_its_speed(type: int = use_parameters([LaserData2D.LASER_BOLT, LaserData2D.LASER_CURVY])) -> void:
	make_wall(Vector2(-110, 0), Vector2(20, 9000), 16)
	make_wall(Vector2(110, 0), Vector2(20, 9000), 16)
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 40.0)
	d.type = type
	d.wall_mask = 16
	d.reflections = 100
	for speed: float in [900.0, 6000.0, 36000.0]: # 600 px a tick between walls 200 px apart
		d.speed = speed
		var l := _fire(d, Transform2D(deg_to_rad(60.0), Vector2.ZERO))
		step_factory(7)
		# Unfolded at the walls it flew straight on.
		var way := Vector2.from_angle(deg_to_rad(60.0)) * speed * 7.0 * TICK
		var x := fposmod(way.x + 100.0, 400.0)
		assert_almost_eq(l.get_beam_end(0), Vector2((x if x < 200.0 else 400.0 - x) - 100.0, way.y), Vector2(1, 1), "speed %d" % speed)
		assert_almost_eq(l.get_beam_length(0), 40.0, 0.1)
		l.end_laser(false)
		step_factory()


## Round numbers: a tick that ends on the wall's face, give or take a hair.
func test_a_head_that_lands_on_a_wall_does_not_fly_through_it(reflections: int = use_parameters([0, 1])) -> void:
	make_wall(Vector2(310, 0), Vector2(20, 4000), 16)
	await idle(2)
	var out := []
	for k in 60:
		var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 40.0)
		d.type = LaserData2D.LASER_BOLT
		d.wall_mask = 16
		d.reflections = reflections
		d.speed = 6000.0 # 100 px a tick
		var l := _fire(d, Transform2D(0.0, Vector2((k - 30) * 0.000004 * 2.0, k)))
		step_factory(5)
		if l.is_laser_active() and l.get_beam_end(0).x > 300.1:
			out.append(k)
		if l.is_laser_active():
			l.end_laser(false)
		step_factory()
	assert_eq(out, [])


func test_a_fast_bolt_spends_its_pierce_limit_in_the_order_it_flies() -> void:
	for i in 6:
		_target("T%d" % i, Vector2(100.0 + i * 60.0, 0.0))
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 20.0)
	d.type = LaserData2D.LASER_BOLT
	d.speed = 60000.0
	d.pierce_limit = 2
	var l := _fire(d)
	step_factory(3)
	assert_eq(hits, {"T0": 1, "T1": 1})
	assert_true(l.is_pooled(), "spent")


func test_a_bolt_hits_what_stands_at_the_edge_of_the_despawn_bounds() -> void:
	factory.despawn_bounds_enabled = true
	factory.despawn_bounds_rect = Rect2(-100, -100, 1100, 200)
	_target("Edge", Vector2(990, 0))
	_target("Outside", Vector2(1100, 0))
	await idle(2)
	watch_signals(factory)
	for speed: float in [6000.0, 7000.0, 50000.0]:
		hits.clear()
		var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 10.0)
		d.type = LaserData2D.LASER_BOLT
		d.speed = speed
		_fire(d)
		step_factory(ceili(1000.0 / speed * 60.0) + 2)
		assert_eq(hits, {"Edge": 1}, "speed %d" % speed)
	assert_signal_emit_count(factory, "laser_despawned", 3)


# ---- Beams that turn or are carried ----------------------------------------


func test_a_sweeping_beam_hits_every_target_it_passes(speed: float = use_parameters([60.0, 180.0, 360.0, -360.0, 1440.0, 5400.0])) -> void:
	_circle(72, 600.0)
	await idle(2)
	var d := _beam()
	d.sweep_speed_degrees = speed
	# From between two targets (the first pose is a step away) once around.
	_fire(d, Transform2D(deg_to_rad(2.5 - speed / 60.0), Vector2.ZERO))
	step_factory(1 + roundi(360.0 / absf(speed) * 60.0))
	assert_eq(_wrong(72), [], "each target once")


func test_a_swinging_beam_reaches_the_edges_of_its_arc() -> void:
	for i in 13: # -30 .. 30 degrees
		_target("T%d" % i, Vector2.from_angle(deg_to_rad(-30.0 + i * 5.0)) * 600.0)
	_target("Outside", Vector2.from_angle(deg_to_rad(-34.0)) * 600.0)
	await idle(2)
	var d := _beam()
	d.sweep_speed_degrees = 1300.0 # 21.7 degrees a tick
	d.sweep_arc_degrees = 60.0
	_fire(d)
	step_factory(7) # to one edge and to the other
	for i in 13:
		assert_gt(hits.get("T%d" % i, 0), 0, "target %d" % i)
	assert_false(hits.has("Outside"))


func test_a_beam_on_a_turning_anchor_hits_every_target_it_passes() -> void:
	_circle(72, 600.0)
	await idle(2)
	var anchor := Node2D.new()
	anchor.rotation_degrees = 2.5
	add(anchor)
	_fire(_beam(), Transform2D(deg_to_rad(2.5), Vector2.ZERO), anchor)
	step_factory()
	for i in 36:
		anchor.rotation_degrees += 10.0
		step_factory()
	assert_eq(_wrong(72), [], "each target once")


func test_a_carried_beam_hits_what_it_is_carried_over() -> void:
	for i in 20:
		_target("T%d" % i, Vector2(400.0, 50.0 + i * 41.0))
	await idle(2)
	var anchor := Node2D.new()
	add(anchor)
	_fire(_beam(), Transform2D.IDENTITY, anchor)
	step_factory()
	for i in 10: # a dash
		anchor.position.y += 90.0
		step_factory()
	assert_eq(_wrong(20), [], "each target once")


func test_a_tracking_beam_hits_what_it_turns_over(snap: bool = use_parameters([false, true])) -> void:
	var prey := Node2D.new()
	prey.position = Vector2(600, 0)
	add(prey)
	for i in 16:
		_target("T%d" % i, Vector2.from_angle(deg_to_rad(4.0 + i * 5.0)) * 600.0)
	await idle(2)
	var d := _beam()
	d.aim = LaserData2D.LASER_AIM_TRACK
	d.turn_rate_degrees = 0.0 if snap else 600.0
	var l := _fire(d)
	l.set_targets([prey])
	step_factory()
	if snap: # follows its target exactly
		for i in 9:
			prey.position = prey.position.rotated(deg_to_rad(10.0))
			step_factory()
	else:
		prey.position = prey.position.rotated(deg_to_rad(90.0))
		step_factory(12)
	assert_eq(_wrong(16), [], "each target once")


func test_a_wall_shields_a_target_from_a_sweep() -> void:
	make_wall(Vector2(300, 0).rotated(deg_to_rad(20.0)), Vector2(60, 60), 16)
	_target("Shielded", Vector2(600, 0).rotated(deg_to_rad(20.0)))
	_target("Open", Vector2(600, 0).rotated(deg_to_rad(34.0)))
	_target("Front", Vector2(200, 0).rotated(deg_to_rad(20.0)))
	await idle(2)
	var d := _beam()
	d.wall_mask = 16
	d.sweep_speed_degrees = 1080.0 # 18 degrees a tick
	_fire(d, Transform2D(deg_to_rad(-7.0), Vector2.ZERO))
	step_factory(5)
	assert_eq(hits, {"Open": 1, "Front": 1})


func test_a_reflected_beam_sweeps_with_its_mirror_image() -> void:
	make_wall(Vector2(310, 0), Vector2(20, 3000), 16)
	# Unfolded at the mirror (x = 300) these stand on a circle of 600.
	for i in 5:
		var at := Vector2.from_angle(deg_to_rad(3.0 + i * 7.0)) * 600.0
		_target("T%d" % i, Vector2(600.0 - at.x, at.y))
	await idle(2)
	var d := _beam()
	d.wall_mask = 16
	d.reflections = 1
	d.sweep_speed_degrees = 600.0
	_fire(d, Transform2D(deg_to_rad(-12.0), Vector2.ZERO))
	step_factory(6)
	assert_eq(_wrong(5), [], "each target once")


func test_a_sweeping_beam_spends_its_pierce_limit_on_each_line() -> void:
	for i in 6:
		_target("Near%d" % i, Vector2.from_angle(deg_to_rad(5.0 + i * 10.0)) * 300.0, Vector2(24, 24))
		_target("Far%d" % i, Vector2.from_angle(deg_to_rad(5.0 + i * 10.0)) * 600.0)
		_target("Free%d" % i, Vector2.from_angle(deg_to_rad(10.0 + i * 10.0)) * 600.0)
	await idle(2)
	var d := _beam()
	d.pierce_limit = 1
	d.sweep_speed_degrees = 1800.0
	_fire(d, Transform2D(deg_to_rad(-30.0), Vector2.ZERO))
	step_factory(4)
	for i in 6:
		assert_eq([hits.get("Near%d" % i, 0), hits.get("Far%d" % i, 0), hits.get("Free%d" % i, 0)], [1, 0, 1], "line %d" % i)


# ---- What is no way --------------------------------------------------------


func test_a_jump_hits_nothing_between(how: String = use_parameters(["angle", "target", "anchor", "teleport", "first"])) -> void:
	_target("Between", Vector2.from_angle(deg_to_rad(20.0)) * 600.0)
	_target("Beside", Vector2(600, 400))
	_target("Under", Vector2(300, 75))
	await idle(2)
	var d := _beam()
	match how:
		"angle":
			var l := _fire(d)
			step_factory(2)
			l.set_beam_angle(0, deg_to_rad(40.0))
		"target": # a snapping aim is on its new target at once
			var a := Node2D.new()
			a.position = Vector2(600, 0)
			add(a)
			var b := Node2D.new()
			b.position = Vector2.from_angle(deg_to_rad(40.0)) * 600.0
			add(b)
			d.aim = LaserData2D.LASER_AIM_TRACK
			d.turn_rate_degrees = 0.0
			var l := _fire(d)
			l.set_targets([a])
			step_factory(2)
			l.set_targets([b])
		"anchor": # placed elsewhere by a script
			var anchor := Node2D.new()
			add(anchor)
			_fire(d, Transform2D.IDENTITY, anchor)
			step_factory(2)
			anchor.position.y = 800.0
		"teleport":
			var sp := LaserSpawner2D.new()
			sp.shooting_enabled = false
			sp.laser_data = d
			sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_CUSTOM
			sp.helper_custom_transforms = [Transform2D.IDENTITY]
			add(sp)
			sp.set_bullet_factory(factory)
			assert_true(sp.shoot_once())
			step_factory(2)
			sp.teleport(sp.global_position + Vector2(0, 150))
		"first": # charging aims, it does not burn
			d.charge_sec = 0.1
			d.sweep_speed_degrees = 2400.0
			_fire(d)
			step_factory(5)
			assert_eq(hits, {})
			d.sweep_speed_degrees = 0.0
	step_factory(3)
	assert_eq(hits, {})


# ---- Graze, zones, clashes -------------------------------------------------


func test_a_fast_laser_grazes_what_it_passes(how: String = use_parameters(["bolt", "sweep"])) -> void:
	var list: Array[Node2D] = []
	for i in 6:
		list.append(make_graze_target(Vector2(150.0 + i * 194.0, 20.0) if how == "bolt" else Vector2.from_angle(deg_to_rad(5.0 + i * 14.0)) * 600.0, "grazers"))
	var log := []
	factory.laser_grazed.connect(func(t: Object, _l, _i, _z, _r) -> void: log.append(list.find(t)))
	factory.laser_graze_exited.connect(func(t: Object, _l, _i, _z, _r) -> void: log.append(-list.find(t) - 1))
	var d := _beam(700.0) if how == "sweep" else _beam(10.0)
	if how == "sweep":
		d.sweep_speed_degrees = 420.0 # 7 degrees a tick
	else:
		d.type = LaserData2D.LASER_BOLT
		d.speed = 97.0 * 60.0
	var zone := H.make_graze_zone([24.0 if how == "bolt" else 6.0])
	zone.regraze = GrazeZone2D.REGRAZE_AFTER_EXIT
	var l := _fire(d, Transform2D(deg_to_rad(-7.0), Vector2.ZERO) if how == "sweep" else Transform2D.IDENTITY)
	l.graze_set_zones([zone], "grazers")
	step_factory(13)
	assert_eq(log.filter(func(i: int) -> bool: return i >= 0), [0, 1, 2, 3, 4, 5])


func test_a_zone_ends_the_laser_that_flies_through_it(how: String = use_parameters(["bolt", "sweep"])) -> void:
	var zone := make_zone(Vector2(600, 0), 8.0)
	zone.ends_lasers = true
	var d := _beam(700.0) if how == "sweep" else _beam(10.0)
	d.fade_sec = 0.5
	if how == "sweep":
		d.sweep_speed_degrees = 600.0
	else:
		d.type = LaserData2D.LASER_BOLT
		d.speed = 9000.0
	var l := _fire(d, Transform2D(deg_to_rad(-25.0), Vector2.ZERO) if how == "sweep" else Transform2D(0.0, Vector2(30, 0)))
	step_factory(8)
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_FADING)


func test_a_fast_laser_cuts_the_bullets_it_passes(how: String = use_parameters(["bolt", "sweep", "thin sweep"])) -> void:
	var points := []
	for i in 40:
		points.append(Vector2(60.0 + i * 23.0, 0.0) if how == "bolt" else Vector2.from_angle(deg_to_rad(1.0 + i * 4.1)) * (150.0 + i * 12.0))
	var bullets := H.make_flight_data(H.transforms_at(points), 0.0)
	bullets.collision_shape = H.make_circle_shape(3.0)
	var volley: BulletVolley2D = factory.spawn_volley(bullets)
	var cut := BulletClash2D.new()
	cut.clash_mask = 4
	cut.response = BulletClash2D.CLASH_DESTROY
	volley.clash_join(cut)
	var d := _beam(10.0 if how == "bolt" else 700.0, 1.0 if how == "thin sweep" else 8.0)
	if how == "bolt":
		d.type = LaserData2D.LASER_BOLT
		d.speed = 9000.0
	else:
		d.sweep_speed_degrees = 720.0
	var beam := BulletClash2D.new()
	beam.clash_layer = 4
	_fire(d, Transform2D.IDENTITY if how == "bolt" else Transform2D(deg_to_rad(-12.0), Vector2.ZERO)).clash_join(beam)
	watch_signals(factory)
	step_factory(16)
	assert_signal_emit_count(factory, "bullet_clashed", 40)
	assert_eq(volley.get_active_bullet_count(), 0)


# ---- Costs nothing while slow ----------------------------------------------


func test_a_slow_laser_is_tested_where_it_is() -> void:
	factory.is_debugger_enabled = true
	var slow := _beam()
	slow.sweep_speed_degrees = 30.0
	var bolt := _beam(80.0)
	bolt.type = LaserData2D.LASER_BOLT
	bolt.speed = 600.0
	var beam := _fire(slow)
	var head := _fire(bolt)
	step_factory(10)
	var segments := beam.get_beam_points(0).size() + head.get_beam_points(0).size() - 2
	assert_eq(factory.debug_get_laser_debug_boxes()["boxes"].size(), segments, "its body, nothing more")
	bolt.speed = 9000.0
	step_factory()
	var flight := Vector2.INF
	for box: Dictionary in factory.debug_get_laser_debug_boxes()["boxes"]:
		if box["beam"] == 0 and box["laser"] == head.get_instance_id():
			flight = (box["extents"] as Vector2) * 2.0
	assert_almost_eq(flight.x, 150.0, 0.01, "a fast head: the whole flight")


# ---- Against the same laser in slow motion ---------------------------------


const FINE := 48


## Whom `data` hits in ticks cut into `parts`, following `path` (one
## Transform2D per tick, straight from one to the next), and in how many of the
## parts.
func _whom(data: LaserData2D, path: Array[Transform2D], parts: int) -> Dictionary:
	var anchor := Node2D.new()
	anchor.transform = path[0]
	add(anchor)
	hits.clear()
	data.hit_interval_sec = TICK / parts * 0.5
	var l := factory.spawn_laser(data, [path[0]], anchor)
	factory.debug_advance_time(0.0)
	for i in path.size() - 1:
		for k in parts:
			var t := (k + 1.0) / parts
			anchor.position = path[i].origin.lerp(path[i + 1].origin, t)
			anchor.rotation = path[i].get_rotation() + wrapf(path[i + 1].get_rotation() - path[i].get_rotation(), -PI, PI) * t
			factory.debug_advance_time(TICK / parts)
	if l.is_laser_active():
		l.end_laser(false)
	factory.debug_advance_time(TICK)
	anchor.free()
	return hits.duplicate()


## Random lasers among random targets and walls hit what they hit in slow
## motion: all that a slightly thinner one touches there for at least as long
## as it takes to move by its own width, nothing that a slightly wider one never
## touches. `LASER_SEEDS=<n>` soaks, `LASER_FROM` starts elsewhere.
func test_random_lasers_hit_what_they_hit_in_slow_motion() -> void:
	var from := int(OS.get_environment("LASER_FROM")) if OS.has_environment("LASER_FROM") else 1
	var count := int(OS.get_environment("LASER_SEEDS")) if OS.has_environment("LASER_SEEDS") else 25
	var seen := 0
	var wrong: Array[String] = []
	for s in range(from, from + count):
		var rng := RandomNumberGenerator.new()
		rng.seed = s
		var things: Array[Node] = []
		for i in rng.randi_range(5, 40):
			var size := Vector2(rng.randf_range(2, 40), rng.randf_range(2, 40))
			things.append(_target("S%d_%d" % [s, i], Vector2(rng.randf_range(-800, 800), rng.randf_range(-800, 800)), size))
		var d := _beam(rng.randf_range(20, 900), rng.randf_range(4, 24))
		d.type = rng.randi_range(0, 1) as LaserData2D.LaserType
		if rng.randf() < 0.5: # a box around everything, and blocks in it
			d.wall_mask = 16
			d.reflections = rng.randi_range(0, 3)
			for side: Vector2 in [Vector2.LEFT, Vector2.RIGHT, Vector2.UP, Vector2.DOWN]:
				things.append(make_wall(side * 950.0, Vector2(60, 2000) if side.x != 0.0 else Vector2(2000, 60), 16))
			for i in rng.randi_range(0, 3):
				things.append(make_wall(Vector2(rng.randf_range(300, 700), 0).rotated(i * 2.0), Vector2(120, 120), 16))
		var path: Array[Transform2D] = [Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-100, 100), rng.randf_range(-100, 100)))]
		var ticks := rng.randi_range(4, 16)
		var spin := rng.randf_range(-0.4, 0.4) if rng.randf() < 0.5 else 0.0
		var dash := Vector2(rng.randf_range(-60, 60), rng.randf_range(-60, 60)) if rng.randf() < 0.5 else Vector2.ZERO
		if d.type == LaserData2D.LASER_BOLT:
			d.speed = rng.randf_range(300, 30000)
			spin = 0.0
			dash = Vector2.ZERO
		elif rng.randf() < 0.7:
			d.sweep_speed_degrees = rng.randf_range(-2000, 2000)
			d.sweep_arc_degrees = rng.randf_range(20, 300) if rng.randf() < 0.5 else 0.0
		for i in ticks:
			path.append(Transform2D(path[-1].get_rotation() + spin, path[-1].origin + dash))
		await idle(2)
		var width := d.width
		d.width = width - 1.0
		var must := _whom(d, path, FINE)
		if d.type == LaserData2D.LASER_BEAM:
			var travel := dash.length() + (absf(spin) + absf(deg_to_rad(d.sweep_speed_degrees)) * TICK) * d.length
			for n: String in must.keys():
				if must[n] < FINE * minf(width / maxf(travel, 1.0), 1.0):
					must.erase(n)
		d.width = width + 1.0
		var may := _whom(d, path, FINE)
		d.width = width
		var got := _whom(d, path, 1)
		if got.keys().any(func(n: String) -> bool: return not may.has(n)):
			d.width = width + 1.0 # (a fast sweep steps over a small target even in slow motion)
			may = _whom(d, path, FINE * 20)
			d.width = width
		var bad := must.keys().filter(func(n: String) -> bool: return not got.has(n)).map(func(n: String) -> String: return "missed " + n)
		bad.append_array(got.keys().filter(func(n: String) -> bool: return not may.has(n)).map(func(n: String) -> String: return "never touched " + n))
		if not bad.is_empty():
			wrong.append("seed %d (%s): %s" % [s, "bolt" if d.type == LaserData2D.LASER_BOLT else "beam", ", ".join(bad)])
		seen += must.size()
		for t in things:
			t.free()
	assert_eq("\n".join(wrong), "")
	assert_gt(seen, count, "the lasers meet something")
