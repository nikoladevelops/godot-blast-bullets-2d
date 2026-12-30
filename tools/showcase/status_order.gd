extends "../tool_tree.gd"
## Opaque green sprites overlap blue bullets with red shells. Check both
## sides of the factory in tree order, then override that order with z.

const H = preload("res://tests/common/blast_test_helpers.gd")
var wrong := 0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	root.use_hdr_2d = false
	for after: bool in [true, false]:
		var f := BulletFactory2D.new()
		var wall := Sprite2D.new()
		var frames := H.make_sprite_frames()
		wall.texture = frames.get_frame_texture("default", 0)
		wall.position = Vector2(220, 100)
		wall.scale = Vector2(400, 40)
		wall.modulate = Color.GREEN
		root.add_child(f if after else wall)
		root.add_child(wall if after else f)
		var status := BulletStatus2D.new()
		status.surface = BulletStatus2D.SURFACE_TINT
		status.surface_color = Color.RED
		status.surface_second_color = Color.RED
		status.grow_sec = 0.0
		for i in 3:
			var d := H.make_volley_data(1, 0)
			d.transforms = [Transform2D(0, Vector2(100 + i * 120, 100))]
			d.texture_size = Vector2(90, 90)
			var v := f.spawn_volley(d)
			v.self_modulate = Color.BLUE
			v.z_index = i - 1
			v.bullet_add_status(0, status)
		for j in 3:
			await physics_frame
		await RenderingServer.frame_post_draw
		var img := root.get_texture().get_image()
		for i in 3:
			var pixel := img.get_pixel(100 + i * 120, 100)
			var covered := i == 0 or (i == 1 and after)
			# Tint returns 0.25 + 1.15 * luminance, with 36% shell opacity.
			var expected := Color.GREEN if covered else Color.BLUE.lerp(Color(0.25 + 1.15 * 0.299, 0, 0), 0.36)
			if Vector3(pixel.r - expected.r, pixel.g - expected.g, pixel.b - expected.b).length() > 0.02:
				print("WRONG after=", after, " z=", i - 1, " pixel=", pixel)
				wrong += 1
		f.free()
		wall.free()
	print("ORDER errors ", wrong)
	quit(int(wrong > 0))
