extends RefCounted
## Driver of frame_watch.py that plays with real input events, in any project.
##   play=person   one or two actions at a time, aims, clicks, now and then a rest
##   play=rude     much at once, pause, restart, resize, focus lost, change of scene
## The keys come from the project's own actions; the same seed plays the same way.

var options := {}
var _dice := RandomNumberGenerator.new()
var _held: Dictionary[InputEvent, bool] = {}
var _events: Array[InputEvent] = []
var _mouse := Vector2(640, 360)
var _aim := Vector2(640, 360)
var _next := 0
var _home := ""


func step(tree: SceneTree, scene: Node, tick: int) -> void:
	if _events.is_empty():
		_dice.seed = int(options.get("seed", "1"))
		_home = options.scene
		for action in InputMap.get_actions():
			if not String(action).begins_with("ui_"):
				_events.append_array(InputMap.action_get_events(action))
		for action: StringName in [&"ui_accept", &"ui_left", &"ui_right", &"ui_up", &"ui_down"]:
			_events.append_array(InputMap.action_get_events(action).slice(0, 1))
	var tps := Engine.physics_ticks_per_second
	if _mouse.distance_to(_aim) > 1.0:
		var before := _mouse
		_mouse = _mouse.move_toward(_aim, 900.0 / tps)
		Input.warp_mouse(_mouse) # get_global_mouse_position() asks the window, not the event
		var move := InputEventMouseMotion.new()
		move.position = _mouse
		move.global_position = _mouse
		move.relative = _mouse - before
		Input.parse_input_event(move)
	if tick < _next:
		return
	var rude: bool = options.get("play", "person") == "rude"
	_next = tick + _dice.randi_range(1, tps / 6 if rude else tps / 2)
	for event: InputEvent in _held.keys():
		if _dice.randf() < 0.5:
			_send(event, false)
	var roll := _dice.randf()
	if roll < 0.3:
		_aim = Vector2(_dice.randf_range(20, root_size(tree).x - 20), _dice.randf_range(20, root_size(tree).y - 20))
	if roll < 0.45:
		var click := InputEventMouseButton.new()
		click.button_index = MOUSE_BUTTON_LEFT if _dice.randf() < 0.8 else MOUSE_BUTTON_RIGHT
		_send(click, true)
	elif not _events.is_empty():
		for i in (_dice.randi_range(1, 5) if rude else 1):
			_send(_events[_dice.randi() % _events.size()], true)
	if rude and _dice.randf() < 0.1:
		var touch := InputEventScreenTouch.new()
		touch.index = _dice.randi() % 3
		touch.position = Vector2(_dice.randf(), _dice.randf()) * root_size(tree)
		_send(touch, true)
	if rude and _dice.randf() < 0.06:
		_abuse(tree, scene, tick)


func root_size(tree: SceneTree) -> Vector2:
	return Vector2(tree.root.size)


func _send(event: InputEvent, pressed: bool) -> void:
	var e := event.duplicate() as InputEvent
	if e is InputEventJoypadMotion:
		(e as InputEventJoypadMotion).axis_value = (event as InputEventJoypadMotion).axis_value if pressed else 0.0
	elif &"pressed" in e:
		e.set(&"pressed", pressed)
	if e is InputEventMouseButton:
		(e as InputEventMouseButton).position = _mouse
		(e as InputEventMouseButton).global_position = _mouse
	if e.device < 0:
		e.device = 0
	if pressed:
		_held[event] = true
	else:
		_held.erase(event)
	Input.parse_input_event(e)


func _abuse(tree: SceneTree, scene: Node, tick: int) -> void:
	var what: String = ["restart", "resize", "focus", "esc", "home", "minimize"][_dice.randi() % 6]
	print("PLAY tick %d %s in %s" % [tick, what, scene.scene_file_path.get_file()])
	match what:
		"restart":
			tree.reload_current_scene()
		"resize":
			tree.root.size = [Vector2i(1280, 720), Vector2i(1280, 720), Vector2i(640, 720), Vector2i(1000, 500)][_dice.randi() % 4]
		"focus":
			tree.root.propagate_notification(Node.NOTIFICATION_APPLICATION_FOCUS_OUT)
			tree.root.propagate_notification(Node.NOTIFICATION_APPLICATION_FOCUS_IN)
		"esc":
			var esc := InputEventKey.new()
			esc.keycode = KEY_ESCAPE
			esc.physical_keycode = KEY_ESCAPE
			_send(esc, true)
		"home":
			tree.paused = false
			tree.change_scene_to_file(_home)
		"minimize":
			OS.delay_msec(400) # one huge delta
