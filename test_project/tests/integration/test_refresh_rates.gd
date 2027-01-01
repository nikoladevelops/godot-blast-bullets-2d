extends BlastTest
## Smooth on every screen: with physics interpolation, whatever the ratio of
## rendered frames to physics ticks, everything is drawn exactly between its
## last two ticks, at the engine's fraction. The frames here are real ones
## (the tick rate changes, not a fraction handed to the pass), so ticks and
## frames drift against each other like on a 75, 144 or 165 Hz monitor, and a
## slow one that gets two ticks in a frame. Every way a bullet can move, its
## trail layer, its attachment and a sweeping, following laser are checked
## against poses recorded after each tick; get_bullet_drawn_transform reports
## what the MultiMesh holds, also while the factory is paused.
## own process: changes the tick rate, and Godot's frame timing keeps a remainder of it

const FRAMES := 90

## Runs after everything else in a tick, and in a frame.
class Last:
	extends Node
	var on_tick: Callable
	var on_frame: Callable

	func _init() -> void:
		process_priority = 1000000
		process_physics_priority = 1000000

	func _physics_process(_delta: float) -> void:
		on_tick.call()

	func _process(_delta: float) -> void:
		on_frame.call()


var _names := {} # volley -> what it shows
var _from := {} # "volley/bullet" -> pose one tick ago
var _to := {} # the same, this tick
var _laser_from: Array = []
var _laser_to: Array = []
var _laser: LaserVolley2D
var _path: Path2D


func before_each() -> void:
	await super()
	get_tree().physics_interpolation = true


func after_each() -> void:
	Engine.physics_ticks_per_second = 60
	get_tree().physics_interpolation = false
	await super()


func _speed_curve() -> BulletCurvesData2D:
	var curve := Curve.new()
	curve.min_value = 0.0
	curve.max_value = 1000.0
	curve.add_point(Vector2(0, 100))
	curve.add_point(Vector2(1, 900))
	var curves := BulletCurvesData2D.new()
	curves.movement_speed_curve = curve
	curves.movement_use_unit_curve = true
	return curves


## Every way to move, by name.
func _motions() -> Dictionary:
	var out := {}
	for name in ["straight", "accelerating", "spinning", "spinning texture", "curving", "wobbling", "falling", "growing in", "speed curve", "on a path", "homing", "bouncing", "trail and attachment", "coloured"]:
		var data := H.make_volley_data(3, 300.0, 30.0)
		var places: Array = []
		for i in 3:
			places.append(Transform2D(0.4 * i + 0.1, Vector2(30.0 * i, 300)))
		data.transforms = places
		data.collision_mask = 0
		out[name] = data
	out["accelerating"].all_bullet_speed_data = [H.make_speed(100.0, 3000.0, 900.0)]
	for name in ["spinning", "spinning texture", "curving", "trail and attachment"]:
		out[name].shared_bullet_rotation_data = H.make_rotation(7.0)
	out["spinning texture"].rotate_only_textures = true
	out["curving"].adjust_direction_based_on_rotation = true
	var wobble := BulletWobbleData2D.new()
	wobble.enabled = true
	wobble.amplitude = 40.0
	wobble.frequency_hz = 2.0
	wobble.face_movement_direction = true
	out["wobbling"].shared_bullet_wobble_data = wobble
	out["falling"].gravity = Vector2(0, 900)
	out["falling"].linear_drag = 0.5
	out["growing in"].scale_in_sec = 0.6
	out["growing in"].scale_in_from = 0.1
	out["speed curve"].shared_bullet_curves_data = _speed_curve()
	out["on a path"].shared_movement_pattern_path = _path.get_path()
	out["on a path"].shared_movement_pattern_face_movement_direction = true
	out["on a path"].shared_movement_pattern_repeat = true
	out["homing"].homing_smoothing = 4.0
	out["bouncing"].set_collision_mask_from_array([4])
	out["bouncing"].set_bounce_mask_from_array([4])
	out["bouncing"].bullet_max_collision_count = 0
	out["bouncing"].bounce_rotate_texture = true
	var trail := H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW)
	trail.offset = Vector2(-30, 5)
	out["trail and attachment"].effect_layers = [trail]
	out["trail and attachment"].shared_bullet_attachment = make_probe_scene()
	out["trail and attachment"].shared_bullet_attachment_offset = Vector2(20, 0)
	out["trail and attachment"].shared_bullet_attachment_stick_relative_to_bullet = true
	out["coloured"].use_bullet_colors = true
	out["coloured"].bullet_colors = PackedColorArray([Color.RED])
	out["coloured"].tile_bullet_colors = true
	return out


func _poses() -> Dictionary:
	var out := {}
	for v: BulletVolley2D in _names:
		for i in v.get_active_bullet_indexes():
			out["%s/%d" % [_names[v], i]] = v.get_bullet_transform(i)
	return out


func _after_tick() -> void:
	_from = _to
	_to = _poses()
	_laser_from = _laser_to
	_laser_to = _laser.debug_get_draw_state(1.0)


## In pixels: where it is, how it is turned (as seen 20 px from its middle)
## and how large it is.
func _distance(a: Transform2D, b: Transform2D) -> float:
	return a.origin.distance_to(b.origin) + absf(angle_difference(a.get_rotation(), b.get_rotation())) * 20.0 + a.get_scale().distance_to(b.get_scale()) * 20.0


func _blend(a: Transform2D, b: Transform2D, f: float) -> Transform2D:
	return Transform2D(lerp_angle(a.get_rotation(), b.get_rotation(), f), a.get_scale().lerp(b.get_scale(), f), 0.0, a.origin.lerp(b.origin, f))


## What the MultiMesh holds for a bullet (the volleys of a factory at the
## origin draw in global space).
func _held(v: BulletVolley2D, i: int) -> Transform2D:
	var b := v.multimesh.buffer
	var k := i * (b.size() / v.multimesh.instance_count)
	return Transform2D(Vector2(b[k], b[k + 4]), Vector2(b[k + 1], b[k + 5]), Vector2(b[k + 3], b[k + 7]))


## How far each thing is drawn from where it belongs in this frame, the worst
## of all frames so far.
func _measure(worst: Dictionary) -> void:
	var f := Engine.get_physics_interpolation_fraction()
	for v: BulletVolley2D in _names:
		var name: String = _names[v]
		for i in v.get_active_bullet_indexes():
			var key := "%s/%d" % [name, i]
			var want := _blend(_from[key], _to[key], f)
			_note(worst, name, _distance(_held(v, i), want))
			_note(worst, name + ", as reported", _distance(v.get_bullet_drawn_transform(i), want))
			if name == "trail and attachment":
				_note(worst, "the trail", v.debug_get_trail_transform(0, i).origin.distance_to(want * Vector2(-30, 5)))
				# Blended from its own two poses: a chord of the arc its offset turns on.
				var ride := Transform2D(0.0, Vector2(20, 0))
				var pet: Node2D = v.bullet_get_attachment(i)
				_note(worst, "the attachment", _distance(pet.global_transform, _blend(_from[key] * ride, _to[key] * ride, f)))
	var from: PackedVector2Array = _laser_from[0]["points"]
	var to: PackedVector2Array = _laser_to[0]["points"]
	var drawn: PackedVector2Array = _laser.debug_get_draw_state(f)[0]["points"]
	_note(worst, "the laser's muzzle", drawn[0].distance_to(from[0].lerp(to[0], f)))
	var aim := lerp_angle((from[-1] - from[0]).angle(), (to[-1] - to[0]).angle(), f)
	_note(worst, "the laser's aim", absf(angle_difference((drawn[-1] - drawn[0]).angle(), aim)) * 20.0)


func _note(worst: Dictionary, what: String, off: float) -> void:
	worst[what] = maxf(worst.get(what, 0.0), off)


func test_everything_is_drawn_between_its_last_two_ticks(ticks: int = use_parameters([4, 7, 11, 25, 36, 48, 60, 97])) -> void:
	_names.clear()
	make_wall(Vector2(500, 300), Vector2(40, 4000), 8)
	_path = Path2D.new()
	_path.curve = Curve2D.new()
	for i in 13:
		_path.curve.add_point(Vector2.from_angle(TAU * i / 12.0) * 120.0 - Vector2(120, 0))
	add(_path)
	var target := Node2D.new()
	target.position = Vector2(400, -300)
	add(target)
	var anchor := Node2D.new()
	add(anchor)
	var beam := H.make_laser(0.0, 0.0, 0.0, 0.0, 500.0)
	beam.sweep_speed_degrees = 90.0
	beam.follow_spawner = true
	_laser = factory.spawn_laser(beam, [Transform2D()] as Array[Transform2D], anchor)
	var motions := _motions()
	for name: String in motions:
		var v: BulletVolley2D = factory.spawn_volley(motions[name])
		_names[v] = name
		if name == "homing":
			v.all_bullets_push_back_homing_target(target)
	_to = _poses() # a new bullet flies from the pose it was spawned with
	_laser_to = _laser.debug_get_draw_state(1.0)
	var worst := {}
	var fractions := {}
	var frames: Array = [0]
	var last := Last.new()
	last.on_tick = func() -> void:
		_from = _to
		_to = _poses()
		_laser_from = _laser_to
		_laser_to = _laser.debug_get_draw_state(1.0)
		anchor.position += Vector2(4, 1)
		anchor.rotation += 0.02
	last.on_frame = func() -> void:
		if not _from.is_empty():
			frames[0] += 1
			fractions[snappedf(Engine.get_physics_interpolation_fraction(), 0.05)] = true
			_measure(worst)
	Engine.physics_ticks_per_second = ticks
	_from.clear()
	add(last)
	while frames[0] < FRAMES:
		await idle(1)
	last.free()
	for name: String in motions:
		assert_true(worst.has(name), "%s was seen" % name)
	for name: String in worst:
		assert_lt(worst[name], 0.05, "%s at %d ticks per 60 frames" % [name, ticks])
	if ticks != 60:
		assert_gt(fractions.size(), 2, "the frames fell between the ticks at several places")


func test_the_drawn_transform_without_interpolation_is_the_physics_one() -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_OFF
	var v := quick_volley(2, 600.0)
	Engine.physics_ticks_per_second = 25
	for i in 7:
		await idle(1)
		assert_eq(v.get_bullet_drawn_transform(1), v.get_bullet_transform(1), "frame %d" % i)


## A paused factory (or tree) draws nothing new: the picture stands still
## although the engine's fraction runs on.
func test_the_drawn_transform_stands_still_in_a_pause(whole_tree: bool = use_parameters([false, true])) -> void:
	Engine.physics_ticks_per_second = 25
	var v := quick_volley(2, 600.0)
	await idle(12)
	var before := v.get_bullet_drawn_transform(1)
	assert_gt(before.origin.x, 24.0, "it flies")
	if whole_tree:
		process_mode = Node.PROCESS_MODE_ALWAYS
		factory.process_mode = Node.PROCESS_MODE_PAUSABLE
		get_tree().paused = true
	else:
		factory.set_is_factory_processing_bullets(false)
	await idle(1)
	var stood := v.get_bullet_drawn_transform(1)
	for i in 6:
		await idle(1)
		assert_eq(v.get_bullet_drawn_transform(1), stood, "frame %d of the pause" % i)
	get_tree().paused = false
	process_mode = Node.PROCESS_MODE_INHERIT
	factory.set_is_factory_processing_bullets(true)
	await idle(6)
	assert_gt(v.get_bullet_drawn_transform(1).origin.x, stood.origin.x, "and flies on")


func test_a_wrong_index_is_refused() -> void:
	var v := quick_volley(2)
	assert_eq(v.get_bullet_drawn_transform(2), Transform2D(), "nothing there")
	expect_error("get_bullet_drawn_transform")


## Seven pictures to a tick, and a bullet that is born between two ticks, also
## in a volley that flew before: it is never seen where the last one was, waits
## at its own place for its first tick and then moves exactly as far as Godot's clock between two pictures.
func test_a_bullet_born_between_two_ticks_starts_at_its_own_place() -> void:
	Engine.physics_ticks_per_second = 8
	var data := H.make_volley_data(1, 160.0, 30.0)
	data.collision_mask = 0
	var per_tick := 160.0 / 8.0
	for life in 5:
		var start := Vector2(50 * life, 30 * life)
		data.transforms = [Transform2D(0.0, start)] as Array[Transform2D]
		await idle(3 + life)
		var v := factory.spawn_volley(data)
		var before := 0.0
		var clock := 0.0
		for i in 20:
			var now := Engine.get_physics_frames() + Engine.get_physics_interpolation_fraction()
			var step := (now - clock) * per_tick
			clock = now
			var at := v.get_bullet_drawn_transform(0).origin - start
			assert_almost_eq(at.y, 0.0, 0.01, "life %d, picture %d" % [life, i])
			if i == 0:
				assert_almost_eq(at.x, 0.0, 0.01, "life %d starts at its own place" % life)
			elif before > 0.01:
				assert_almost_eq(at.x - before, step, 0.05, "life %d, picture %d" % [life, i])
			else:
				assert_between(at.x, -0.01, step + 0.05, "life %d, picture %d, its first tick" % [life, i])
			before = at.x
			await idle(1)
		assert_gt(before, 20.0, "life %d flew" % life)
		factory.clear_active_bullets()
