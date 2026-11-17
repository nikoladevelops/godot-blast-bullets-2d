extends BlastBenchmark
## Lasers cutting bullets: 16 sweeping beams armed as clash bodies over a
## field of 2,000 bullets that are destroyed by them (refilled every 0.5 s):
## the beam-against-grid part of the clash pass plus the destroy path.

var _clash_bullets: BulletClash2D
var _data: Array = []

func describe() -> String:
	return "16 sweeping beams cutting 2k bullets"

func setup() -> void:
	var beam_rules := BulletClash2D.new()
	beam_rules.clash_layer = 2
	_clash_bullets = BulletClash2D.new()
	_clash_bullets.clash_mask = 2
	_clash_bullets.response = BulletClash2D.CLASH_DESTROY
	var laser := LaserData2D.new()
	laser.length = 700.0
	laser.width = 10.0
	laser.charge_sec = 0.0
	laser.grow_sec = 0.0
	laser.active_sec = 0.0
	laser.sweep_speed_degrees = 60.0
	laser.sweep_arc_degrees = 360.0
	var slots: Array[Transform2D] = []
	for i in 16:
		slots.append(Transform2D(TAU * i / 16.0, Vector2(600, 600)))
	factory.spawn_laser(laser, slots).clash_join(beam_rules)
	_refill()

func _refill() -> void:
	for k in 20:
		var transforms: Array = []
		for i in 100:
			transforms.append(Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(0, 1200), rng.randf_range(0, 1200))))
		var d := H.make_flight_data(transforms, 40.0, 3.0) # a 3 s life: the field stays about the same size
		d.collision_shape = H.make_circle_shape(4.0)
		factory.spawn_volley(d).clash_join(_clash_bullets)

func step(frame: int) -> void:
	if frame % 30 == 0:
		_refill()
	var s: Dictionary = factory.debug_get_clash_stats()
	extra["clash_pass_usec"] = s["pass_usec"]
