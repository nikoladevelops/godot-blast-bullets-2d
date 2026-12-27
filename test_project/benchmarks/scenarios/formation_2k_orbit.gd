extends BlastBenchmark
## Slots at work: 2,000 bullets in 20 BulletFormation2D rings of 100, each
## formation moving and turning, a tenth of every ring launched and called back
## all the time. Compare its tick with volley_10k_flight (per bullet) and
## homing_2k_moving_targets (what steering 2k bullets costs).

var formations: Array = []

func describe() -> String:
	return "2k bullets in 20 moving formations, 200 of them out and back"

func setup() -> void:
	for k in 20:
		var f := BulletFormation2D.new()
		f.slot_count = 100
		f.ring_count = 3
		f.radius = 60.0
		f.travel_speed = 900.0
		f.orbit_speed_degrees = 90.0
		f.alternate_rings = true
		f.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
		f.auto_launch_interval_sec = 0.5
		f.auto_launch_count = 10
		f.return_after_sec = 0.4
		f.position = Vector2(200 * (k % 5), 200 * (k / 5))
		add_child(f)
		formations.append(f)
		var transforms: Array = []
		for i in 100:
			transforms.append(Transform2D(rng.randf_range(-PI, PI), f.position))
		var d := H.make_flight_data(transforms, 200.0, 1000.0)
		d.set_collision_mask_from_array([3])
		d.collision_shape = H.make_circle_shape(4.0)
		f.join(factory.spawn_volley(d))

func step(frame: int) -> void:
	var seated := 0
	for k in formations.size():
		var f: BulletFormation2D = formations[k]
		f.position += Vector2.from_angle(frame * 0.02 + k) * 2.0
		seated += f.get_seated_count()
	extra["seated"] = seated
