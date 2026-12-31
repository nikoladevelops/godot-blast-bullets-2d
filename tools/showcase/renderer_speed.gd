extends "../tool_tree.gd"
## How long a frame takes with many bullets, and the first shot of a look with and without
## warm-up, in the renderer it was started with (tools/renderer_check.py speed runs it).

const H = preload("res://tests/common/blast_test_helpers.gd")
const FRAMES := 240

var factory: BulletFactory2D


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	root.mode = Window.MODE_WINDOWED
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	for i in 30:
		root.size = Vector2i(1280, 720)
		await process_frame
	var view := root.get_viewport_rid()
	RenderingServer.viewport_set_measure_render_time(view, true)
	var how := OS.get_cmdline_user_args()[0]
	if how != "many": # a fresh process for each: what was drawn once is ready
		await _first_shot(how == "warm")
		quit()
		return
	for look: bool in [false, true]:
		for count: int in [0, 5000, 20000]:
			if look and count == 0:
				continue
			await _many(count, look, view)
	quit()


## The longest frame around the first shot, the picture read back so the graphics card has to be done.
func _first_shot(warm: bool) -> void:
	factory = BulletFactory2D.new()
	root.add_child(factory)
	var d := H.make_volley_data(1, 100.0, 5.0)
	d.transforms = [Transform2D(0.0, Vector2(300, 300))]
	d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_MAGMA)
	if warm:
		factory.warm_up(d)
	for i in 60:
		await RenderingServer.frame_post_draw
	root.get_texture().get_image()
	var before := Time.get_ticks_usec()
	await RenderingServer.frame_post_draw
	root.get_texture().get_image()
	var start := Time.get_ticks_usec()
	factory.spawn_volley(d)
	await RenderingServer.frame_post_draw
	root.get_texture().get_image()
	print("SPEED first shot%s\t%.1f\t(a frame without it %.1f)" % [" after warm_up" if warm else "", (Time.get_ticks_usec() - start) / 1000.0, (start - before) / 1000.0])
	factory.queue_free()
	await process_frame


func _many(count: int, look: bool, view: RID) -> void:
	seed(1)
	factory = BulletFactory2D.new()
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_OFF
	root.add_child(factory)
	for k in count / 500:
		var d := H.make_volley_data(500, 20.0, 600.0)
		var spots := []
		for i in 500:
			spots.append(Transform2D(randf() * TAU, Vector2(randf_range(200, 1080), randf_range(150, 570))))
		d.transforms = spots
		d.set_collision_mask_from_array([])
		if look:
			d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
		factory.spawn_volley(d)
	for i in 60:
		await process_frame
	var cpu: Array[float] = []
	var gpu: Array[float] = []
	var whole: Array[float] = []
	var last := Time.get_ticks_usec()
	for i in FRAMES:
		await RenderingServer.frame_post_draw
		var now := Time.get_ticks_usec()
		whole.append((now - last) / 1000.0)
		last = now
		cpu.append(RenderingServer.viewport_get_measured_render_time_cpu(view) + RenderingServer.get_frame_setup_time_cpu())
		gpu.append(RenderingServer.viewport_get_measured_render_time_gpu(view))
	for times: Array[float] in [cpu, gpu, whole]:
		times.sort()
	print("SPEED %d %s\t%.2f\t%.2f\t%.2f" % [count, "looks" if look else "plain", whole[FRAMES / 2], cpu[FRAMES / 2], gpu[FRAMES / 2]])
	factory.queue_free()
	for i in 5:
		await process_frame
