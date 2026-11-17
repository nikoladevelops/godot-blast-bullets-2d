extends BlastBenchmark
## Clashes at scale: 5,000 bullets (50 volleys x 100, scattered over a
## 1200 px square) armed with the default BulletClash2D (Bounce, layer 1,
## mask 1): every tick the clash pass grids every bullet and bounces the
## touching pairs. Compare its tick with a plain flight of the same size.

func describe() -> String:
	return "5k bullets bouncing off each other (clash pass)"

func setup() -> void:
	var clash := BulletClash2D.new()
	for k in 50:
		var transforms: Array = []
		for i in 100:
			transforms.append(Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(0, 1200), rng.randf_range(0, 1200))))
		var d := H.make_flight_data(transforms, 120.0, 1000.0)
		d.set_collision_mask_from_array([3])
		d.collision_shape = H.make_circle_shape(4.0)
		var v: BulletVolley2D = factory.spawn_volley(d)
		v.clash_join(clash)

func step(_frame: int) -> void:
	var s: Dictionary = factory.debug_get_clash_stats()
	extra["clash_pass_usec"] = s["pass_usec"]
	extra["clash_contacts"] = s["contacts"]
