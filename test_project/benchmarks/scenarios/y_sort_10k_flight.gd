extends BlastBenchmark
## volley_10k_flight, sorted by height with 300 walking enemies in a y-sorted
## world: what BulletFactory2D.y_sort_bullets adds per bullet.

var foes: Array[Node2D] = []


func describe() -> String:
	return "10k bullets in flight among 300 enemies, y-sorted"


func setup() -> void:
	var world := Node2D.new()
	world.y_sort_enabled = true
	add_child(world)
	for i in 300:
		var foe := Node2D.new()
		foe.position = Vector2(rng.randf_range(-900, 900), rng.randf_range(-500, 500))
		world.add_child(foe)
		foes.append(foe)
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_bullets = true
	for n in 5:
		var spots: Array = []
		for i in 2000:
			spots.append(Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-900, 900), rng.randf_range(-500, 500))))
		factory.spawn_volley(H.make_flight_data(spots, 20.0, 1000.0))


func step(frame: int) -> void:
	for i in foes.size():
		foes[i].position.y += sin(frame * 0.05 + i)
	var stats: Dictionary = factory.debug_get_y_sort_stats() # draws them: without a window Godot would not
	if frame % 30 == 0:
		extra["rows"] = stats.rows
		extra["draw_usec"] = stats.usec
