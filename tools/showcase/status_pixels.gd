extends "../tool_tree.gd"
## Run once per renderer, passing the same output directory after --.
## Hold all status clocks still while switching HDR, then compare the four
## captures with status_pixels.py. Each cell has a shell above a hurtbox.

const H = preload("res://tests/common/blast_test_helpers.gd")
const CELL := 160
var factory: BulletFactory2D
var orb := SpriteFrames.new()


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	root.mode = Window.MODE_WINDOWED
	root.size = Vector2i(CELL * 6, CELL * 6)
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	RenderingServer.set_default_clear_color(Color("202738"))
	factory = BulletFactory2D.new()
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_OFF
	root.add_child(factory)
	factory.debug_seed_cosmetic_rng(123)
	var picture := Image.create_empty(96, 96, false, Image.FORMAT_RGBA8)
	for y in 96:
		for x in 96:
			var p := (Vector2(x, y) - Vector2(47.5, 47.5)) / 47.5
			var c := Color("493674").lerp(Color("ac72ed"), clampf(0.7 - p.y * 0.55 - p.length() * 0.3, 0, 1))
			c = c.lerp(Color("edbdff"), smoothstep(0.86, 0.96, p.length()))
			c = c.lerp(Color.WHITE, 1.0 - smoothstep(0.09, 0.39, p.distance_to(Vector2(-0.3, -0.37))))
			c.a = 1.0 - smoothstep(0.97, 1.0, p.length())
			picture.set_pixel(x, y, c)
	orb.add_frame("default", ImageTexture.create_from_image(picture))
	for k in 18:
		var s := BulletStatus2D.create_preset((k + 1) as BulletStatus2D.Preset)
		s.grow_sec = 0.0
		s.duration_sec = 0.0
		s.surface_speed = 0.0
		s.damage_per_sec = 0.0
		s.bursts = []
		var at := Vector2(k % 6 + 0.5, floorf(k / 6.0) * 2 + 0.5) * CELL
		var d := H.make_volley_data(1, 0, 30)
		d.sprite_frames = orb
		d.transforms = [Transform2D(0, at)]
		d.texture_size = Vector2.ONE * 76
		factory.spawn_volley(d).bullet_add_status(0, s)
		var sprite := Sprite2D.new()
		sprite.texture = orb.get_frame_texture("default", 0)
		sprite.position = at + Vector2(0, CELL)
		root.add_child(sprite)
		var box := BulletHurtbox2D.new()
		box.start_statuses = [s]
		sprite.add_child(box)
	for i in 4:
		await physics_frame
	paused = true
	for hdr in [false, true]:
		root.use_hdr_2d = hdr
		for i in 4:
			await RenderingServer.frame_post_draw
		var img := root.get_texture().get_image()
		var method := RenderingServer.get_current_rendering_method()
		if hdr and method != "gl_compatibility":
			img.linear_to_srgb()
		img.convert(Image.FORMAT_RGB8)
		var path := "%s/%s-%d.png" % [OS.get_cmdline_user_args()[0], method, int(hdr)]
		print("Saved ", path, " ", img.save_png(path))
	quit()
