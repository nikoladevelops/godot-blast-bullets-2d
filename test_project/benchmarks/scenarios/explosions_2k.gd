extends BlastBenchmark
## The 2k carriers stay in flight. Every tick a blast hits part of the
## grid and adds a short-lived ring of fragments to the steady workload.

var blast := BulletExplosion2D.new()
var centers: Array[Vector2] = []


func describe() -> String:
	return "2k bullets among 64 hurtboxes, 60 blasts/s with 12 fragments each"


func setup() -> void:
	for i in 64:
		var box := BulletHurtbox2D.new()
		box.position = Vector2(i % 8, floori(i / 8.0)) * 80 + Vector2(360, 80)
		box.collision_layer = 8
		box.max_health = 100000.0
		add_child(box)
		centers.append(box.position)
	for i in 2:
		factory.spawn_volley(ring_data(1000, Vector2(640, 360), 40.0 + i * 60, 35.0, 1000.0))
	blast.radius = 180.0
	blast.damage = 10.0
	blast.collision_mask = 8
	blast.bullet_response = BulletExplosion2D.BULLETS_PUSH_AWAY
	blast.push_speed = 30.0
	blast.fragments = bench_data(1, 200.0, 0.4)
	blast.fragments.tile_all_bullet_speed_data = true
	blast.fragments.collision_mask = 8
	blast.fragment_count = 12


func step(frame: int) -> void:
	factory.explode(blast, centers[(frame * 13) % centers.size()])
