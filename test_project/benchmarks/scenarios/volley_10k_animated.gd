extends BlastBenchmark
## 10,000 animated bullets (100 volleys x 100) playing an 8-frame SpriteFrames
## at 12 fps, staggered across the 5 physics ticks of one frame so 20 volleys
## switch texture every tick. Compare with volley_10k_flight.


func describe() -> String:
	return "10k animated bullets (100 volleys x 100, 8 frames @ 12 fps)"


func _frames(count: int, fps: float) -> SpriteFrames:
	var sf := SpriteFrames.new()
	sf.set_animation_speed(&"default", fps)
	sf.set_animation_loop(&"default", true)
	for i in count:
		var img := Image.create_empty(16, 16, false, Image.FORMAT_RGBA8)
		img.fill(Color.from_hsv(float(i) / float(count), 0.7, 1.0))
		sf.add_frame(&"default", ImageTexture.create_from_image(img))
	return sf


func setup() -> void:
	var sf := _frames(8, 12.0)
	for batch in 5:
		for j in 20:
			var i := batch * 20 + j
			var d := ring_data(100, Vector2(480 * (i % 10), 480 * floori(i / 10.0)), 50.0, 60.0, 1000.0)
			d.sprite_frames = sf
			factory.spawn_volley(d)
		if batch < 4:
			await get_tree().process_frame
