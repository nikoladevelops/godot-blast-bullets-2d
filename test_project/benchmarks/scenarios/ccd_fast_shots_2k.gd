extends BlastBenchmark
## Continuous collision at scale: 2,000 bullets at 4,000 px/s (67 px per
## tick, 4 px radius) crossing a field of 24 thin 6 px targets, refilled every
## half second. Every bullet is checked along its path every tick.


func describe() -> String:
	return "2k fast bullets with continuous_collision among 24 thin targets"

func setup() -> void:
	for k in 24:
		var area := Area2D.new()
		area.collision_layer = 4
		area.position = Vector2(100 + (k % 6) * 180, 100 + (k / 6) * 250)
		var cs := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = Vector2(6, 120)
		cs.shape = box
		area.add_child(cs)
		add_child(area)
	_refill()

func _refill() -> void:
	for k in 20:
		var transforms: Array = []
		for i in 100:
			transforms.append(Transform2D(0.0, Vector2(0, rng.randf_range(0, 900))))
		var d := H.make_flight_data(transforms, 4000.0, 0.5)
		d.collision_shape = H.make_circle_shape(4.0)
		d.set_collision_mask_from_array([3])
		d.bullet_max_collision_count = 0
		d.continuous_collision = true
		factory.spawn_volley(d)

func step(frame: int) -> void:
	if frame % 30 == 0:
		_refill()
