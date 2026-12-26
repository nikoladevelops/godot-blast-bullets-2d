extends BlastBenchmark
## What zones cost: as many bullets as volley_10k_flight (here 20 rings around
## one point) and 6 BulletZone2D moving and turning among them: two fields, two
## that let bullets through and tell, two shields. The difference between the
## two ticks is the price; about a third of the bullets are inside a zone.

var zones: Array = []

func describe() -> String:
	return "10k bullets in flight, 6 moving zones (fields, shields)"

func setup() -> void:
	for k in 6:
		var zone := BulletZone2D.new()
		zone.radius = 150.0
		zone.size = Vector2(320, 60)
		zone.shape = k % 2 as BulletZone2D.Shape
		zone.response = (BulletZone2D.RESPONSE_REFLECT if k >= 4 else BulletZone2D.RESPONSE_LET_THROUGH)
		if k < 2:
			zone.speed_scale = 0.6
			zone.pull = 200.0
		zone.position = Vector2.from_angle(k * TAU / 6) * 500.0
		add_child(zone)
		zones.append(zone)
	for ring in 20:
		var transforms: Array = []
		for i in 500:
			var angle := TAU * i / 500 + ring * 0.01
			transforms.append(Transform2D(angle, Vector2.from_angle(angle) * (30.0 * ring)))
		factory.spawn_volley(H.make_flight_data(transforms, 40.0, 1000.0))

func step(frame: int) -> void:
	for k in zones.size():
		zones[k].position = Vector2.from_angle(k * TAU / 6 + frame * 0.01) * 500.0
		zones[k].rotation += 0.02
	extra["taken"] = zones.map(func(z: BulletZone2D) -> int: return z.get_taken_count())
