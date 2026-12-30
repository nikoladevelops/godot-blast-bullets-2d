extends "tool_tree.gd"
## The README's "versus one node per bullet" numbers, reproducible.
##
## Godot's standard way (one Area2D + CollisionShape2D + Sprite2D per bullet,
## all moved by ONE manager script, the cheapest GDScript form) against one
## BlastBullets2D volley: same bullet count, same shape, same speed, same
## engine, headless (so neither side pays for drawing; with a window the node
## approach also draws one canvas item per bullet, the volley one MultiMesh).
##
##   cd test_project
##   godot --headless --fixed-fps 60 --path . --script ../tools/compare_nodes_vs_plugin.gd -- nodes 10000
##   godot --headless --fixed-fps 60 --path . --script ../tools/compare_nodes_vs_plugin.gd -- plugin 10000
##
## Prints one COMPARE line: the spawn time, the mean wall time of a frame
## (physics + scene tree + the plugin's tick) over 300 frames after a 30-frame
## warm-up, the node count and Godot's static memory.

const WARM := 30
const MEASURE := 300

var mode := "nodes"
var count := 10000
var bullets: Array[Area2D] = []
var velocities := PackedVector2Array()
var frames := 0
var spawn_usec := 0
var start_usec := 0
var factory: Node
var plugin_data: Resource


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	if args.size() < 2 or not (args[0] in ["nodes", "plugin"]):
		printerr("usage: -- <nodes|plugin> <bullet count>")
		quit(1)
		return
	mode = args[0]
	count = int(args[1])
	seed(1)
	var image := Image.create_empty(16, 16, false, Image.FORMAT_RGBA8)
	image.fill(Color.WHITE)
	var texture := ImageTexture.create_from_image(image)
	var shape := CircleShape2D.new()
	shape.radius = 6.0
	var level := Node2D.new()
	root.add_child(level)
	if mode == "nodes":
		var t0 := Time.get_ticks_usec()
		for i in count:
			var area := Area2D.new()
			var collision := CollisionShape2D.new()
			collision.shape = shape
			area.add_child(collision)
			var sprite := Sprite2D.new()
			sprite.texture = texture
			area.add_child(sprite)
			area.position = Vector2(randf() * 4000.0, randf() * 4000.0)
			area.collision_layer = 2
			area.collision_mask = 1
			level.add_child(area)
			bullets.append(area)
			velocities.append(Vector2.from_angle(randf() * TAU) * 100.0)
		spawn_usec = Time.get_ticks_usec() - t0
	else:
		factory = ClassDB.instantiate("BulletFactory2D")
		level.add_child(factory)
		var data: Resource = ClassDB.instantiate("BulletVolleyData2D")
		var transforms: Array = []
		for i in count:
			transforms.append(Transform2D(randf() * TAU, Vector2(randf() * 4000.0, randf() * 4000.0)))
		data.set("transforms", transforms)
		data.set("texture", texture)
		data.set("collision_shape", shape)
		data.set("collision_layer", 2)
		data.set("collision_mask", 1)
		var speed: Resource = ClassDB.instantiate("BulletSpeedData2D")
		speed.set("speed", 100.0)
		speed.set("max_speed", 100.0)
		data.set("shared_bullet_speed_data", speed)
		data.set("is_life_time_infinite", true) # nothing expires during the run
		plugin_data = data # spawned in the first physics frame (the factory is ready then)
	physics_frame.connect(_on_physics_frame)


func _on_physics_frame() -> void:
	if mode == "plugin" and frames == 0:
		var t0 := Time.get_ticks_usec()
		factory.call("spawn_volley", plugin_data)
		spawn_usec = Time.get_ticks_usec() - t0
	elif mode == "nodes":
		var step := 1.0 / 60.0
		for i in count:
			bullets[i].position += velocities[i] * step
	frames += 1
	if frames == WARM:
		start_usec = Time.get_ticks_usec()
	elif frames == WARM + MEASURE:
		var frame_ms := float(Time.get_ticks_usec() - start_usec) / MEASURE / 1000.0
		print("COMPARE mode=%s bullets=%d spawn_ms=%.1f frame_ms=%.3f nodes=%d static_memory_mb=%.1f" % [
				mode, count, spawn_usec / 1000.0, frame_ms,
				Performance.get_monitor(Performance.OBJECT_NODE_COUNT),
				Performance.get_monitor(Performance.MEMORY_STATIC) / 1048576.0])
		quit()
