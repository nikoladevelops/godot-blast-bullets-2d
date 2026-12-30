extends "../tool_tree.gd"
## Runs a scene in a real window and saves screenshots (a look check for the
## examples and games; the headless renderer draws nothing).
##   godot --path test_project --script ../tools/showcase/shot.gd -- <scene> <out_prefix> <frame,frame,...> [held keys] [script]
## Frames count PHYSICS frames. Held keys ("Space,Shift") go down at frame 20.
## The optional script is a GDScript with `func step(tree, scene, frame)` called every physics frame.

var _frames: Array = []
var _n := 0
var _prefix := ""
var _hold: Array = []
var _driver: Object
var _scene: Node


func _initialize() -> void:
	var a := OS.get_cmdline_user_args()
	_prefix = a[1]
	for f in a[2].split(","):
		_frames.append(int(f))
	if a.size() > 3 and a[3] != "":
		_hold = Array(a[3].split(","))
	if a.size() > 4:
		_driver = (load(a[4]) as GDScript).new()
	change_scene_to_file(a[0])
	physics_frame.connect(_on_physics)


func _on_physics() -> void:
	_n += 1
	if _n == 20:
		for k: String in _hold:
			var ev := InputEventKey.new()
			ev.keycode = OS.find_keycode_from_string(k)
			ev.physical_keycode = ev.keycode
			ev.pressed = true
			Input.parse_input_event(ev)
			if k == "Space":
				Input.action_press(&"player_shoot")
	elif _n > 20 and "Space" in _hold and not Input.is_action_pressed(&"player_shoot"):
		Input.action_press(&"player_shoot") # Godot releases held input when the window loses focus
	if _driver != null and current_scene != null:
		_driver.step(self, current_scene, _n)
	if _n in _frames:
		await RenderingServer.frame_post_draw
		root.get_texture().get_image().save_png("%s_%04d.png" % [_prefix, _n])
		if _n >= _frames.max():
			quit()
