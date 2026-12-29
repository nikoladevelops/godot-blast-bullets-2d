extends BlastBenchmark
## volley_10k_flight with fireballs: what a look costs per bullet. Every look
## number is written by the CPU once per tick, the picture is the graphics
## card's work (a windowed run shows that part).


func describe() -> String:
	return "10k bullets in flight, drawn by a look (fireball)"


func setup() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	for i in 10:
		var data := ring_data(1000, Vector2(960 * (i % 5), 1200 * floori(i / 5.0)), 50.0, 60.0, 1000.0)
		data.look = look
		factory.spawn_volley(data)
