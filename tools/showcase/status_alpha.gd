extends "../tool_tree.gd"
## Compare the red channel contributed by shells over blue bullets. Only
## opacity should transfer, including when a different volley is the anchor.

const H = preload("res://tests/common/blast_test_helpers.gd")


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	root.use_hdr_2d = false
	RenderingServer.set_default_clear_color(Color.BLACK)
	var world := Node2D.new()
	world.y_sort_enabled = true
	world.transform = Transform2D(0.31, Vector2(1.7, 0.6), 0.0, Vector2(50, -30))
	root.add_child(world)
	var f := BulletFactory2D.new()
	root.add_child(f)
	f.y_sort_root = f.get_path_to(world)
	var s := BulletStatus2D.new()
	s.surface = BulletStatus2D.SURFACE_TINT
	s.surface_color = Color.RED
	s.surface_second_color = Color.RED
	s.grow_sec = 0.0
	s.duration_sec = 0.0
	var anchor: BulletVolley2D
	for i in 3:
		var d := H.make_volley_data(2, 0, 60)
		d.transforms = H.transforms_at([Vector2(80 + 180 * i, 100), Vector2(160 + 180 * i, 100)])
		d.texture_size = Vector2.ONE * 60
		d.use_bullet_colors = true
		d.bullet_colors = PackedColorArray([Color.BLUE, Color(0, 0, 1, 0.5)])
		anchor = f.spawn_volley(d)
		anchor.all_bullets_add_status(s)
		if i == 1:
			anchor.self_modulate = Color(0, 1, 1, 0.5)
	f.debug_advance_time(1.0 / 60.0)
	var wrong := 0
	for sorted: bool in [false, true]:
		f.y_sort_bullets = sorted
		for alpha: float in [1.0, 0.25, 0.01, 0.007, 0.006, 0.001, 0.0]:
			anchor.modulate = Color(0, 1, 1, alpha)
			for i in 4:
				await RenderingServer.frame_post_draw
			var img := root.get_texture().get_image()
			for i in 3:
				for j in 2:
					var got := img.get_pixel(80 + 180 * i + 80 * j, 100).r
					var want: float = (0.25 + 1.15 * 0.299) * 0.36 * [1.0, 0.5, alpha][i] * (1.0 if j == 0 else 0.5)
					if absf(got - want) > 0.01:
						print("WRONG sorted=", sorted, " anchor=", alpha, " volley=", i, " bullet=", j, " want=", want, " got=", got)
						wrong += 1
	print("PIXELS shell alpha errors ", wrong)
	quit(int(wrong > 0))
