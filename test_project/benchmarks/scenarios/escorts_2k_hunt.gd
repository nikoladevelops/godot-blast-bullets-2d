extends BlastBenchmark
## 2,000 escorts around 400 flying bullets, five each: circling, breaking away
## for the nearest of 24 moving targets, circling that, coming back. Compare
## its tick with formation_2k_orbit and homing_2k_moving_targets.

var prey: Array[Node2D] = []
var escorts: BulletVolley2D

func describe() -> String:
	return "2k escorts of 400 bullets hunting 24 moving targets"

func setup() -> void:
	for k in 24:
		var node := Node2D.new()
		node.add_to_group(&"bench_prey")
		add_child(node)
		prey.append(node)
	var spots: Array = []
	for i in 400:
		spots.append(Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-900, 900), rng.randf_range(-500, 500))))
	var lead: BulletVolley2D = factory.spawn_volley(_data(spots, 30.0))
	var around: Array = []
	for i in 2000:
		around.append(Transform2D(0.0, (spots[i / 5] as Transform2D).origin + Vector2(40, 0).rotated(TAU * (i % 5) / 5.0)))
	escorts = factory.spawn_volley(_data(around, 200.0))
	var ride := BulletEscort2D.new()
	ride.hunt_group = &"bench_prey"
	ride.hunt_range = 120.0
	ride.hunt_for_sec = 1.0
	escorts.escort_bullets(lead, ride)

func _data(spots: Array, speed: float) -> BulletVolleyData2D:
	var d := H.make_flight_data(spots, speed, 1000.0)
	d.set_collision_mask_from_array([3])
	d.collision_shape = H.make_circle_shape(4.0)
	return d

func step(frame: int) -> void:
	for k in prey.size():
		prey[k].position = Vector2(700, 0).rotated(frame * 0.01 + TAU * k / prey.size()) * (0.3 + 0.7 * (k % 4) / 3.0)
	if frame % 30 == 0:
		var away := 0
		for i in 2000:
			away += int(escorts.bullet_get_escort_phase(i) == BulletEscort2D.PHASE_HUNTING)
		extra["hunting"] = away
