extends "../tool_tree.gd"
## What a look leaves behind (tails, smoke, sparks) against real pixels: it lies
## on the way the bullet really flew, however it turned since, and does not
## move any more. Prints "TRAIL PIXELS: OK" or what is wrong.
##   godot --path test_project --rendering-method forward_plus --script <absolute path of this> -- [out_dir]

const SIZE := Vector2i(900, 640)
const LIFE := 0.8
## Half a dot, one step of a bullet, and what a pixel is wide.
const LOOSE_PX := 5.0
const TAIL_PX := 145.0 # what is bright enough to count of 12 bullet sizes of 16 px, it fades to its end
const TAIL_LOOSE_PX := 12.0
const CORNER_PX := 22.0 # a sharp corner between two noted places is cut off: the way is longer than the tail

var factory: BulletFactory2D
var out_dir := ""
var wrong := 0
var ticks := 0


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	out_dir = args[0] if not args.is_empty() else ""
	_run.call_deferred()


func _run() -> void:
	seed(1)
	root.size = SIZE
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	RenderingServer.set_default_clear_color(Color.BLACK)
	physics_interpolation = true
	physics_frame.connect(func() -> void: ticks += 1)
	await _check_path_sizes()
	for between: bool in [false, true]:
		for tail: bool in [false, true]:
			for flight: String in ["straight", "homing", "circle", "wobble", "bounce", "teleport", "slow", "gone", "brake"]:
				await _check(flight, tail, between)
	print("TRAIL PIXELS: %s (%s)" % ["OK" if wrong == 0 else "%d WRONG" % wrong, RenderingServer.get_current_rendering_method()])
	quit()


## White dots that stand still where the bullet dropped them, or a thin tail.
func _look(tail: bool) -> BulletLook2D:
	var look := BulletLook2D.new()
	var white := Gradient.new()
	white.colors = PackedColorArray([Color.WHITE, Color.WHITE])
	if tail:
		var ribbon := LookTail2D.new()
		ribbon.length = 12.0
		ribbon.width = 0.5
		ribbon.end_width = 0.5
		ribbon.pieces = 24
		ribbon.fraying = 0.0
		ribbon.gradient = white
		look.layers = [ribbon]
	else:
		var dots := LookParticles2D.new()
		dots.count = 24
		dots.life_sec = LIFE
		dots.area = 0.0
		dots.speed = 0.0
		dots.size = 0.35
		dots.end_size = 0.35
		dots.size_random = 0.0
		dots.pull = Vector2.ZERO
		dots.picture = LookLayer2D.PICTURE_ORB
		dots.gradient = white
		look.layers = [dots]
	look.bursts = []
	return look


## The headless renderer does not store the texture. Read an actual layer here:
## some GPUs pad each one up to 16 lines even when it holds a single line.
func _check_path_sizes() -> void:
	var sizes := {1: Vector2i(16, 16), 300: Vector2i(32, 16), 5000: Vector2i(128, 64)}
	for count: int in sizes:
		factory = BulletFactory2D.new()
		root.add_child(factory)
		var d := BulletVolleyData2D.new()
		var places: Array[Transform2D] = []
		places.resize(count)
		places.fill(Transform2D(0.0, Vector2(-500, -500)))
		d.transforms = places
		d.collision_shape = CircleShape2D.new()
		d.texture_size = Vector2(16, 16)
		d.max_life_time = 30.0
		d.look = _look(true)
		var volley := factory.spawn_volley(d)
		await RenderingServer.frame_post_draw
		var paths: RID = RenderingServer.material_get_param(volley.material.get_rid(), "bb_paths")
		var layer := RenderingServer.texture_2d_layer_get(paths, 0)
		if layer == null or layer.get_size() != sizes[count]:
			wrong += 1
			print("Path texture for %d bullets: expected %s, got %s" % [count, sizes[count], layer.get_size() if layer else null])
		factory.queue_free()
		await process_frame


func _check(flight: String, tail: bool, between: bool) -> void:
	factory = BulletFactory2D.new()
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON if between else BulletFactory2D.INTERPOLATION_OFF
	root.add_child(factory)
	var d := BulletVolleyData2D.new()
	d.transforms = [Transform2D(0.0, Vector2(200, 320))]
	var shape := CircleShape2D.new()
	shape.radius = 4.0
	d.collision_shape = shape
	d.texture_size = Vector2(16, 16)
	d.max_life_time = 30.0
	var speed := BulletSpeedData2D.new()
	speed.speed = 300.0
	speed.max_speed = 300.0
	d.all_bullet_speed_data = [speed]
	d.look = _look(tail)
	var target := Node2D.new()
	root.add_child(target)
	if flight == "circle":
		var turn := BulletRotationData2D.new()
		turn.rotation_speed = 4.0
		turn.max_rotation_speed = 4.0
		d.all_bullet_rotation_data = [turn]
		d.adjust_direction_based_on_rotation = true
	elif flight == "wobble":
		var weave := BulletWobbleData2D.new()
		weave.enabled = true
		weave.amplitude = 40.0
		weave.frequency_hz = 2.0
		d.shared_bullet_wobble_data = weave
	elif flight == "homing":
		d.homing_smoothing = 6.0
		d.homing_take_control_of_texture_rotation = true
	var v := factory.spawn_volley(d)
	if flight == "homing":
		target.position = Vector2(260, 100)
		v.bullet_homing_push_back_node2d_target(0, target)
	if flight == "slow":
		v.time_scale = 0.3
	var way: Array[Vector2] = [v.get_bullet_transform(0).origin]
	var moments: Array[float] = [0.0] # on the bullet's own clock
	var gone_at := -1
	var last_tick := ticks
	for frame in 100000:
		await physics_frame
		await process_frame
		var alive := gone_at < 0 and v.is_bullet_status_enabled(0)
		if alive:
			var here := v.get_bullet_transform(0).origin
			if here != way.back():
				way.append(here)
				moments.append(v.debug_get_bullet_look_info(0)["clock_sec"])
		var age := ticks - last_tick
		if flight == "homing" and age % 25 == 24:
			target.position = Vector2(randf_range(100, 700), randf_range(80, 560))
		elif flight == "bounce" and age % 30 == 29:
			v.set_bullet_direction(0, Vector2.from_angle(randf() * TAU))
		elif flight == "teleport" and age == 60:
			v.teleport_bullet(0, Vector2(300, 500))
			way.append(Vector2.INF)
			moments.append(moments.back())
		elif flight == "brake" and age == 60:
			v.set_bullet_speed(0, 8.0) # almost still: its tail is no longer than before
		elif flight == "gone" and age == 60:
			v.disable_bullet(0)
			gone_at = age
		if age > 30 and age % 9 == 0:
			await RenderingServer.frame_post_draw
			_compare(way, "%s%s%s, tick %d" % [flight, ", tail" if tail else "", ", between ticks" if between else "", age], tail)
		if age >= (100 if flight != "slow" else 200):
			break
	factory.queue_free()
	target.queue_free()
	await process_frame
	await process_frame


## Every bright pixel is on the way.
func _compare(way: Array[Vector2], what: String, tail: bool) -> void:
	var img := root.get_texture().get_image()
	if out_dir != "":
		img.save_png("%s/%s.png" % [out_dir, what.replace(", ", "_").replace(" ", "_")])
	var worst := 0.0
	var painted := 0
	var at := Vector2.ZERO
	var back: Array[float] = [] # px along the way from there to the bullet
	back.resize(way.size())
	back[way.size() - 1] = 0.0
	for i in range(way.size() - 1, 0, -1):
		back[i - 1] = back[i] + (way[i].distance_to(way[i - 1]) if way[i].is_finite() and way[i - 1].is_finite() else 0.0)
	var longest := 0.0
	for y in range(0, SIZE.y, 2):
		for x in range(0, SIZE.x, 2):
			if img.get_pixel(x, y).r < 0.4:
				continue
			painted += 1
			var p := Vector2(x, y) + Vector2(0.5, 0.5)
			var near := INF
			var along := 0.0
			for i in range(way.size() - 1, 0, -1):
				if way[i].is_finite() and way[i - 1].is_finite():
					var spot := Geometry2D.get_closest_point_to_segment(p, way[i - 1], way[i])
					if p.distance_to(spot) < near:
						near = p.distance_to(spot)
						along = back[i] + way[i].distance_to(spot)
					if near < LOOSE_PX:
						break
			longest = maxf(longest, along)
			if near > worst:
				worst = near
				at = p
	if worst > LOOSE_PX or (painted < 3 and not what.begins_with("gone")):
		wrong += 1
		print("%s: %d painted, one of them %.1f px beside the way, at %s" % [what, painted, worst, at])
	var steady := what.begins_with("straight") and way.size() > 45
	var most := TAIL_PX + TAIL_LOOSE_PX + (CORNER_PX if what.begins_with("bounce") else 0.0)
	if tail and (longest > most or (steady and longest < TAIL_PX - TAIL_LOOSE_PX)):
		wrong += 1
		print("%s: the tail is %.0f px long, not %.0f" % [what, longest, TAIL_PX])
