extends "../tool_tree.gd"
## What bullets cost on a device: frame times with 2000 bullets and none, plain and with a look,
## and the first shot of a look. tools/device_check.py speed runs it in an exported game.

const H = preload("res://tests/common/blast_test_helpers.gd")
const FRAMES := 180

var factory: BulletFactory2D
var lines: Array[String] = []


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	for i in 60:
		await process_frame
	var view := root.get_visible_rect().size
	lines.append("%s, %s, window %s, view %s, screen scale %.2f, %d dpi, touch %s" % [RenderingServer.get_current_rendering_method(), RenderingServer.get_video_adapter_name(), root.size, view, DisplayServer.screen_get_scale(), DisplayServer.screen_get_dpi(), DisplayServer.is_touchscreen_available()])
	for warm: bool in [false, true]:
		await _first_shot(warm, view)
	for count: int in [0, 2000]:
		for look: bool in [false, true]:
			if count > 0 or not look:
				await _many(count, look, view)
	if OS.has_feature("mobile") or OS.has_feature("web"): # a desktop asks its real mouse
		await _touch(view)
	await save(arguments()[0].path_join("speed.txt"), "\n".join(lines).to_utf8_buffer())
	print("DEVICE: done")
	quit()


## A finger on the screen moves a player that follows the mouse, and it is where the finger is.
func _touch(view: Vector2) -> void:
	_new_factory()
	var player := BulletPlayer2D.new()
	player.move_mode = BulletPlayer2D.MOVE_MOUSE_FOLLOW
	player.speed = 100000.0
	root.add_child(player)
	player.position = view / 2.0
	for wanted: Vector2 in [view * 0.25, view * Vector2(0.75, 0.6)]:
		var finger := InputEventScreenTouch.new()
		finger.position = root.get_final_transform() * wanted # events come in window pixels
		finger.pressed = true
		Input.parse_input_event(finger)
		for i in 10:
			await physics_frame
		lines.append("finger at %s: player at %s, %s" % [wanted, player.global_position, "ok" if player.global_position.distance_to(wanted) < 1.5 else "WRONG"])
		finger = finger.duplicate()
		finger.pressed = false
		Input.parse_input_event(finger)
	player.queue_free()
	factory.queue_free()
	await process_frame


func _new_factory() -> void:
	factory = BulletFactory2D.new()
	root.add_child(factory)


func _first_shot(warm: bool, view: Vector2) -> void:
	_new_factory()
	var data := H.make_volley_data(1, 100.0, 5.0)
	data.transforms = [Transform2D(0.0, view / 2.0)]
	# Two looks with different shaders: what the first one compiled is there for good.
	data.look = BulletLook2D.create_preset(BulletLook2D.PRESET_MAGMA if warm else BulletLook2D.PRESET_WATER)
	if warm:
		factory.warm_up(data)
	for i in 60:
		await RenderingServer.frame_post_draw
	root.get_texture().get_image() # the picture read back: the graphics card is done
	var start := Time.get_ticks_usec()
	factory.spawn_volley(data)
	await RenderingServer.frame_post_draw
	root.get_texture().get_image()
	lines.append("first shot%s: %.1f ms" % [" after warm_up" if warm else "", (Time.get_ticks_usec() - start) / 1000.0])
	factory.queue_free()
	await process_frame


func _many(count: int, look: bool, view: Vector2) -> void:
	seed(1)
	_new_factory()
	if count > 0:
		var data := H.make_volley_data(count, 20.0, 600.0)
		var spots := []
		for i in count:
			spots.append(Transform2D(randf() * TAU, Vector2(randf(), randf()) * view))
		data.transforms = spots
		if look:
			data.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
		factory.spawn_volley(data)
	for i in 60:
		await process_frame
	var whole: Array[float] = []
	var ticks := 0.0
	var last := Time.get_ticks_usec()
	for i in FRAMES:
		await process_frame
		var now := Time.get_ticks_usec()
		whole.append((now - last) / 1000.0)
		ticks += Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0
		last = now
	whole.sort()
	lines.append("%d bullets%s: frame %.1f ms (95 of 100 under %.1f), physics %.2f ms" % [count, " with a look" if look else "", whole[FRAMES / 2], whole[FRAMES * 95 / 100], ticks / FRAMES])
	factory.queue_free()
	for i in 5:
		await process_frame
