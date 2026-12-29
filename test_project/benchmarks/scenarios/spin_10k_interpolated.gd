extends BlastBenchmark
## volley_10k_flight with bullets that spin and physics interpolation on: every
## drawn frame blends 10,000 turning poses.


func describe() -> String:
	return "10k spinning bullets, drawn between ticks (interpolation on)"


func setup() -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	for i in 10:
		var data := ring_data(1000, Vector2(960 * (i % 5), 1200 * floori(i / 5.0)), 50.0, 60.0, 1000.0)
		data.all_bullet_rotation_data = [H.make_rotation(8.0)] as Array[BulletRotationData2D]
		data.tile_all_bullet_rotation_data = true
		factory.spawn_volley(data)
