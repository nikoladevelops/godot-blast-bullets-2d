extends BlastTest
## Any physics rate, any display: the same game at 20, 50, 60, 144 or 240 physics
## ticks a second (distances, turns, clocks, streams, hits), and with physics
## interpolation everything the plugin draws moves by an even step per frame,
## however the two rates divide. Frames come at 60 a second here.
## own process: changes the tick rate, and Godot's frame timing keeps a remainder of it

const RATES := [20, 30, 50, 60, 100, 144, 240]
const SPEED := 600.0


func before_each() -> void:
	await super()
	get_tree().physics_frame.connect(_step)


func after_each() -> void:
	get_tree().physics_frame.disconnect(_step)
	Engine.physics_ticks_per_second = 60
	_props = [] # (freed with the test)
	await super()


## Resumes at the end of a frame: everything of it has been drawn.
func _frame_end() -> void:
	await get_tree().create_timer(0.0).timeout


func _one(speed: float, at := Vector2.ZERO) -> BulletVolleyData2D:
	var data := H.make_volley_data(1, speed, 60.0)
	var spot: Array[Transform2D] = [Transform2D(0.0, at)]
	data.transforms = spot
	return data


## What is drawn, by name: a Callable that gives its place, and its speed in px/s
## (for the turning ones: a Callable that gives an angle, and radians per second).
func _things_to_see() -> Dictionary:
	var out := {}
	var plain := _one(SPEED)
	var trail := H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW)
	var layers: Array[EffectLayerData2D] = [trail]
	plain.effect_layers = layers
	var v: BulletVolley2D = factory.spawn_volley(plain)
	v.bullet_set_attachment(0, make_probe_scene(), Vector2(0, 20), true)
	out["bullet"] = [func() -> Vector2: return _drawn(v, 0).origin, SPEED]
	out["trail"] = [func() -> Vector2: return v.debug_get_trail_transform(0, 0).origin, SPEED]
	out["attachment"] = [func() -> Vector2: return v.bullet_get_attachment(0).global_position, SPEED]

	var spinning := _one(SPEED, Vector2(0, 100))
	var spin: Array[BulletRotationData2D] = [H.make_rotation(6.0)]
	spinning.all_bullet_rotation_data = spin
	spinning.homing_take_control_of_texture_rotation = false
	var s: BulletVolley2D = factory.spawn_volley(spinning)
	out["spinning bullet"] = [func() -> Vector2: return _drawn(s, 0).origin, SPEED]
	out["spin"] = [func() -> float: return _drawn(s, 0).get_rotation(), 6.0]

	var dressed := _one(SPEED, Vector2(0, 200))
	dressed.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	var l: BulletVolley2D = factory.spawn_volley(dressed)
	out["dressed bullet"] = [func() -> Vector2:
		var b: PackedFloat32Array = l.multimesh.buffer
		return Vector2(b[3], b[7]) - float(factory.debug_get_look_stats().back) * Vector2(b[2], b[6]), SPEED]

	var bolt := H.make_laser(0.0, 0.0, 20.0, 0.0, 60.0)
	bolt.type = LaserData2D.LASER_BOLT
	bolt.speed = SPEED
	var from: Array[Transform2D] = [Transform2D(0.0, Vector2(0, 300))]
	var head: LaserVolley2D = factory.spawn_laser(bolt, from)
	out["laser bolt"] = [func() -> Vector2:
		var points: PackedVector2Array = head.debug_get_draw_state()[0].points
		return points[points.size() - 1], SPEED]

	var beam := H.make_laser(0.0, 0.0, 20.0, 0.0, 300.0)
	beam.sweep_speed_degrees = 90.0
	var pivot: Array[Transform2D] = [Transform2D(0.0, Vector2(0, 500))]
	var sweep: LaserVolley2D = factory.spawn_laser(beam, pivot)
	out["sweeping beam"] = [func() -> float:
		var points: PackedVector2Array = sweep.debug_get_draw_state()[0].points
		return (points[points.size() - 1] - points[0]).angle(), PI / 2.0]

	var ring := BulletFormation2D.new()
	ring.orbit_speed_degrees = 90.0
	ring.radius = 100.0
	ring.slot_count = 3
	ring.position = Vector2(-600, 0)
	add(ring)
	var seated: BulletVolley2D = seat_volley(ring, 3)
	out["formation"] = [func() -> float: return (_drawn(seated, 0).origin - ring.position).angle(), PI / 2.0]

	var leader: BulletVolley2D = factory.spawn_volley(_one(0.0, Vector2(-600, 400)))
	var settings := BulletEscort2D.new()
	settings.turn_with_leader = false
	settings.spin_speed_degrees = 90.0
	var escorts := escort_ring(leader, 3, 100.0, null, settings)
	out["escort"] = [func() -> float: return (_drawn(escorts, 0).origin - Vector2(-600, 400)).angle(), PI / 2.0]
	return out


func _drawn(v: BulletVolley2D, i: int) -> Transform2D:
	var b: PackedFloat32Array = v.multimesh.buffer
	var k := i * (b.size() / v.multimesh.instance_count)
	return Transform2D(Vector2(b[k], b[k + 4]), Vector2(b[k + 1], b[k + 5]), Vector2(b[k + 3], b[k + 7]))


func test_everything_drawn_moves_evenly_at_any_rate(rate: int = use_parameters(RATES)) -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	Engine.physics_ticks_per_second = rate
	await idle(4)
	var things := _things_to_see()
	for k in 12: # two ticks of the slowest rate, and the frames to settle
		await _frame_end()
	var last := {}
	for thing: String in things:
		last[thing] = things[thing][0].call()
	var uneven := []
	for k in 45:
		await _frame_end()
		var frame := get_process_delta_time() # (what Godot itself moved on by)
		for thing: String in things:
			var now: Variant = things[thing][0].call()
			var want: float = things[thing][1] * frame
			var step: float = absf(angle_difference(last[thing], now)) if now is float else (now as Vector2).distance_to(last[thing])
			if absf(step - want) > want * 0.02 + 0.002:
				uneven.append("%s, frame %d: %.3f instead of %.3f" % [thing, k, step, want])
			last[thing] = now
	assert_eq(uneven.size(), 0, "%d ticks a second: %s" % [rate, "; ".join(uneven.slice(0, 8))])


# ---- The same game ----

var _clock := 0.0 # game time flown, in seconds
var _rates: Array = [] # [[from second, ticks a second], ...]
var _until := INF
var _at_end := Callable()
var _notes := {} # what happened when
var _props: Array = [] # nodes of the last game


func _step() -> void:
	if not _at_end.is_valid():
		return
	if _clock >= _until - 1e-6: # before anything of this tick moves
		var done := _at_end
		_at_end = Callable()
		done.call()
		return
	for entry: Array in _rates:
		if _clock >= entry[0] - 1e-6:
			Engine.physics_ticks_per_second = entry[1]
	_clock += get_physics_process_delta_time()


func _note(what: String) -> void:
	if not _notes.has(what):
		_notes[what] = _clock


func _count(what: String) -> void:
	_notes[what] = _notes.get(what, 0) + 1


func _curve(points: Array) -> Curve:
	var c := Curve.new()
	c.min_value = -1000.0
	c.max_value = 1000.0
	for p: Vector2 in points:
		c.add_point(p, 0, 0, Curve.TANGENT_LINEAR, Curve.TANGENT_LINEAR)
	return c


## Two seconds of a game in which every clock, turn and force of the plugin has a
## part, in a world of its own. Returns what came of it: numbers by name.
func _play(rates: Array) -> Dictionary:
	_rates = rates
	_notes = {}
	Engine.physics_ticks_per_second = rates[0][1]
	factory.queue_free()
	for prop in _props:
		prop.queue_free()
	_props = []
	await idle(3)
	factory = add(BulletFactory2D.new())
	handle_events(factory)
	await idle(3)
	var f := factory
	var read := {}

	var straight: BulletVolley2D = f.spawn_volley(_one(600.0))
	read["straight, px"] = func() -> float: return straight.get_bullet_transform(0).origin.x
	var faster := _one(100.0, Vector2(0, 50))
	var speeds: Array[BulletSpeedData2D] = [H.make_speed(100.0, 400.0, 200.0)]
	faster.all_bullet_speed_data = speeds
	var fast: BulletVolley2D = f.spawn_volley(faster)
	read["accelerated, px"] = func() -> float: return fast.get_bullet_transform(0).origin.x
	read["accelerated, px/s"] = func() -> float: return fast.get_bullet_velocity(0).x
	var falling: BulletVolley2D = f.spawn_volley(_one(100.0, Vector2(0, 100)))
	falling.bullet_set_gravity(0, Vector2(0, 300))
	read["fallen, px"] = func() -> float: return falling.get_bullet_transform(0).origin.y - 100.0
	read["falling, px/s"] = func() -> float: return falling.get_bullet_velocity(0).y

	var spinning := _one(0.0, Vector2(0, 200))
	spinning.homing_take_control_of_texture_rotation = false
	var spin: Array[BulletRotationData2D] = [H.make_rotation(1.0)]
	spinning.all_bullet_rotation_data = spin
	var top: BulletVolley2D = f.spawn_volley(spinning)
	read["spun, rad"] = func() -> float: return top.get_bullet_transform(0).get_rotation()

	var homing: BulletVolley2D = f.spawn_volley(_one(200.0, Vector2(0, 300)))
	homing.homing_smoothing = 1.0
	homing.bullet_homing_push_back_global_position_target(0, Vector2(0, 100000))
	read["homing heading, rad"] = func() -> float: return homing.get_bullet_velocity(0).angle()
	read["homing, px"] = func() -> Vector2: return homing.get_bullet_transform(0).origin

	var circling: BulletVolley2D = f.spawn_volley(_one(200.0, Vector2(-100, 2000)))
	circling.homing_smoothing = 0.0
	circling.bullet_homing_push_back_global_position_target(0, Vector2(0, 2000))
	circling.bullet_enable_orbiting(0, 100.0, BulletVolley2D.OrbitLeft)
	read["orbit, rad"] = func() -> float: return (circling.get_bullet_transform(0).origin - Vector2(0, 2000)).angle()

	var steered := _one(200.0, Vector2(0, 3000))
	var curves := BulletCurvesData2D.new()
	curves.y_direction_curve = _curve([Vector2(0, 0.01), Vector2(1, 0.01)])
	curves.y_direction_curve_strength = 1.0
	steered.shared_bullet_curves_data = curves
	var bent: BulletVolley2D = f.spawn_volley(steered)
	read["direction curve, rad"] = func() -> float: return bent.get_bullet_velocity(0).angle()
	var paced := _one(200.0, Vector2(0, 3500))
	var pace := BulletCurvesData2D.new()
	pace.movement_speed_curve = _curve([Vector2(0, 100), Vector2(1, 500)])
	paced.shared_bullet_curves_data = pace
	var pacing: BulletVolley2D = f.spawn_volley(paced)
	read["speed curve, px"] = func() -> float: return pacing.get_bullet_transform(0).origin.x

	var weaving := _one(200.0, Vector2(0, 4000))
	var wobble := BulletWobbleData2D.new()
	wobble.enabled = true
	wobble.amplitude = 40.0
	wobble.frequency_hz = 0.6
	weaving.shared_bullet_wobble_data = wobble
	var weave: BulletVolley2D = f.spawn_volley(weaving)
	read["wobble, px"] = func() -> Vector2: return weave.get_bullet_transform(0).origin

	var brief := _one(100.0, Vector2(0, 5000))
	brief.max_life_time = 1.3
	brief.is_life_time_over_signal_enabled = true
	var short_lived: BulletVolley2D = f.spawn_volley(brief)
	f.life_time_over.connect(func(v: BulletVolley2D, _i: Variant) -> void: if v == short_lived: _note("life ended, s"))

	var flock := H.make_flock(0.0, 2.0, 0.0, 400.0)
	var birds := H.make_volley_data(2, 100.0, 60.0)
	var perches: Array[Transform2D] = [Transform2D(0.0, Vector2(0, 6000)), Transform2D(1.0, Vector2(50, 6000))]
	birds.transforms = perches
	var pair: BulletVolley2D = f.spawn_volley(birds)
	pair.flock_join(flock)
	read["flock heading, rad"] = func() -> float: return pair.get_bullet_velocity(0).angle()

	var ring := BulletFormation2D.new()
	ring.orbit_speed_degrees = 60.0
	ring.radius = 100.0
	ring.slot_count = 3
	ring.travel_speed = 400.0
	ring.position = Vector2(0, 7000)
	_props.append(add(ring))
	var seated_data := H.make_volley_data(3, 100.0, 60.0)
	var seats: Array[Transform2D] = [Transform2D(0.0, Vector2(0, 7000)), Transform2D(0.0, Vector2(0, 7000)), Transform2D(0.0, Vector2(0, 7000))]
	seated_data.transforms = seats
	var seated: BulletVolley2D = f.spawn_volley(seated_data)
	ring.join(seated)
	read["formation, rad"] = func() -> float: return (seated.get_bullet_transform(0).origin - ring.position).angle()

	var leader: BulletVolley2D = f.spawn_volley(_one(100.0, Vector2(0, 8000)))
	var settings := BulletEscort2D.new()
	settings.spin_speed_degrees = 60.0
	settings.turn_with_leader = false
	var escorts := escort_ring(leader, 3, 100.0, null, settings)
	read["escort, rad"] = func() -> float: return (escorts.get_bullet_transform(0).origin - leader.get_bullet_transform(0).origin).angle()

	var sp := make_spawner(_one(300.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.position = Vector2(0, 9000)
	_props.append(sp)
	sp.process_callback = BulletSpawner2D.PROCESS_PHYSICS
	sp.shoot_initial_delay_sec = 0.0
	sp.shoot_interval_sec = 0.07
	sp.spin_enabled = true
	sp.spin_speed_deg_per_sec = 30.0
	var stream: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: stream.append(v))
	sp.set_shooting_enabled(true)
	read["shots"] = func() -> int: return stream.size()
	read["spawner spin, deg"] = func() -> float: return sp.get_spin_angle_deg()
	read["first shot, px"] = func() -> float: return (stream[0].get_bullet_transform(0).origin - sp.position).length()
	read["shot 11, px"] = func() -> float: return (stream[10].get_bullet_transform(0).origin - sp.position).length()

	var laser := H.make_laser(0.25, 0.25, 1.0, 0.25, 300.0)
	laser.sweep_speed_degrees = 40.0
	laser.hit_interval_sec = 0.2
	var pivot: Array[Transform2D] = [Transform2D(0.0, Vector2(0, 10000))]
	_props.append(make_area(Vector2(60, 10000), Vector2(60, 400)))
	var beam: LaserVolley2D = f.spawn_laser(laser, pivot)
	f.laser_hit.connect(func(_target: Object, l: LaserVolley2D, _beam: int, _at: Vector2) -> void: if l == beam: _count("laser hits"))
	f.laser_finished.connect(func(l: LaserVolley2D) -> void: if l == beam: _note("laser finished, s"))

	var bouncing := _one(400.0, Vector2(0, 11000))
	bouncing.bounce_mask = 16
	bouncing.collision_mask = 16
	bouncing.bounce_mode = BulletVolleyData2D.BOUNCE_PRECISE_SHAPE
	_props.append(make_wall(Vector2(450, 11000), Vector2(100, 400), 16))
	bouncing.monitorable = true
	var ball: BulletVolley2D = f.spawn_volley(bouncing)
	read["bounced, px"] = func() -> float: return ball.get_bullet_transform(0).origin.x

	var pushed: BulletVolley2D = f.spawn_volley(_one(200.0, Vector2(0, 12000)))
	var wind := make_zone(Vector2(200, 12000), 100.0, BulletZone2D.RESPONSE_LET_THROUGH)
	wind.wind = Vector2(0, 200)
	_props.append(wind)
	read["zone field, px/s"] = func() -> float: return pushed.get_bullet_velocity(0).y

	var out := {}
	_clock = 0.0
	_until = 2.0
	_at_end = func() -> void:
		for what: String in read:
			out[what] = read[what].call()
		out.merge(_notes)
	while _at_end.is_valid():
		await get_tree().process_frame
	return out


## How far a number may be off: [always, more per second of the longest tick]. A
## tick moves a bullet by the speed it had at its start, and what happens inside a
## tick is noticed at its end: both shrink with the tick.
const MAY_DIFFER := {
	"straight, px": [0.01, 0.0],
	"accelerated, px": [0.01, 150.0],
	"accelerated, px/s": [0.01, 0.0],
	"fallen, px": [0.01, 300.0],
	"falling, px/s": [0.01, 0.0],
	"spun, rad": [0.0001, 0.0],
	"homing heading, rad": [0.001, 0.0],
	"homing, px": [0.01, 200.0],
	"orbit, rad": [0.001, 0.0],
	"direction curve, rad": [0.001, 0.1],
	"speed curve, px": [0.1, 20.0],
	"wobble, px": [0.01, 40.0],
	"flock heading, rad": [0.001, 0.0],
	"formation, rad": [0.0001, 0.0],
	"escort, rad": [0.0001, 0.0],
	"shots": [0, 0],
	"spawner spin, deg": [0.001, 0.0],
	"first shot, px": [0.01, 0.0],
	"shot 11, px": [0.05, 0.0],
	"bounced, px": [0.01, 800.0],
	"zone field, px/s": [0.01, 400.0],
	"laser hits": [0, 0],
	"life ended, s": [0.001, 1.0],
	"laser finished, s": [0.001, 1.0],
}


func test_every_rate_plays_the_same_game(rates: Array = use_parameters([
		[[0.0, 20]], [[0.0, 30]], [[0.0, 50]], [[0.0, 100]], [[0.0, 144]], [[0.0, 240]],
		[[0.0, 60], [0.5, 144], [1.0, 30], [1.5, 240]], # changed in flight
		[[0.0, 50], [0.4, 20], [0.8, 60], [1.3, 100]]])) -> void:
	var at_60: Dictionary = await _play([[0.0, 60]])
	var here: Dictionary = await _play(rates)
	assert_eq(here.keys(), MAY_DIFFER.keys(), "everything was measured")
	assert_ne(at_60["wobble, px"].y, 4000.0, "(the wobble weaves)")
	var slowest := 1.0 / 60.0
	for entry: Array in rates:
		slowest = maxf(slowest, 1.0 / entry[1])
	var wrong := []
	for what: String in MAY_DIFFER:
		var want: Variant = at_60[what]
		var got: Variant = here.get(what)
		var off: float = (got as Vector2).distance_to(want) if got is Vector2 else absf(got - want)
		if off > MAY_DIFFER[what][0] + MAY_DIFFER[what][1] * slowest:
			wrong.append("%s: %s instead of %s" % [what, got, want])
	assert_eq(wrong, [], "%s ticks a second" % [rates])
