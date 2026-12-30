extends "../tool_tree.gd"
## Raw framebuffer equality where a status paints nothing. A black version
## of the same sprite reveals the spread mask without a CPU copy of the noise.

var wrong := 0


func _initialize() -> void:
	_run.call_deferred()


func _picture() -> Image:
	for i in 3:
		await RenderingServer.frame_post_draw
	return root.get_texture().get_image()


func _run() -> void:
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	RenderingServer.set_default_clear_color(Color.BLACK)
	var glow := Color(2, 1.5, 1)
	for hdr: bool in [false, true]:
		root.use_hdr_2d = hdr
		var sprite := Sprite2D.new()
		var img := Image.create_empty(256, 128, false, Image.FORMAT_RGBA8)
		img.fill(Color.WHITE)
		img.fill_rect(Rect2i(128, 0, 128, 128), Color(0.55, 0.6, 0.75, 0.5))
		sprite.texture = ImageTexture.create_from_image(img)
		sprite.modulate = glow
		sprite.position = Vector2(192, 128)
		root.add_child(sprite)
		var before := await _picture()
		var s := BulletStatus2D.new()
		s.surface = BulletStatus2D.SURFACE_TINT
		s.surface_color = Color.GREEN
		s.surface_cover = 0.5
		s.surface_strength = 0.0
		s.duration_sec = 0.0
		s.grow_sec = 0
		s.surface_speed = 0
		var box := BulletHurtbox2D.new()
		box.start_statuses = [s]
		sprite.add_child(box)
		for i in 3:
			await physics_frame
		var zero := await _picture()
		s.surface_strength = 1.0
		for i in 3:
			await physics_frame
		var painted := await _picture()
		sprite.modulate = Color.BLACK
		# Amplify the green witness so a tiny nonzero feather cannot round
		# to black in an 8-bit viewport. The same status keeps its seed.
		s.surface_color = Color(0, 32000, 0)
		for i in 3:
			await physics_frame
		var mask := await _picture()
		for half in 2:
			var untouched := 0
			var changed := 0
			var at_zero := 0
			for i in 128:
				for j in 128:
					var p := Vector2i(64 + half * 128 + i, 64 + j)
					if before.get_pixelv(p) != zero.get_pixelv(p):
						at_zero += 1
					if mask.get_pixelv(p).g == 0:
						untouched += 1
						if before.get_pixelv(p) != painted.get_pixelv(p):
							changed += 1
			print("PIXELS hdr=", hdr, " half=", half, " at zero=", at_zero, " changed=", changed, "/", untouched)
			wrong += at_zero + changed + int(untouched == 0 or untouched == 128 * 128)
		# Opaque white under a green tint. The red highlight should fall
		# continuously to zero, including the first 5% of paint.
		sprite.modulate = glow
		s.surface_color = Color.GREEN
		s.surface_cover = 1.0
		var previous := before.get_pixel(96, 96).r
		# A 2.0 highlight drops by 0.1 per step in sRGB. Allow one
		# quantization level and scale the bound for linear HDR.
		var limit := previous * 0.1 + 1.0 / 255.0
		var peak := 0.0
		for step in 21:
			s.surface_strength = step / 20.0
			for i in 3:
				await physics_frame
			var frame := await _picture()
			var red := frame.get_pixel(96, 96).r
			peak = maxf(peak, absf(previous - red))
			wrong += int(red > previous + 0.005)
			previous = red
		print("PIXELS tint hdr=", hdr, " largest step=", peak, " end=", previous)
		wrong += int(peak > limit or previous > 0.01)
		sprite.free()
	print("PIXELS unpainted errors ", wrong)
	quit(int(wrong > 0))
