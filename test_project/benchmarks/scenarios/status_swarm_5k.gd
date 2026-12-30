extends BlastBenchmark
## Rotate through 60 cohorts. One enters and one expires every tick.
## 20 cohorts carry a shell at a time. Run in a window for actual draws.

var rings: Array[BulletVolley2D] = []
var paints: Array[BulletStatus2D] = []


func describe() -> String:
	return "5k bullets, one third burning, frozen or poisoned, 83 changes each way per tick"


func setup() -> void:
	for preset in [BulletStatus2D.PRESET_BURNING, BulletStatus2D.PRESET_FROZEN, BulletStatus2D.PRESET_POISONED]:
		var s := BulletStatus2D.create_preset(preset)
		s.duration_sec = 19.5 / 60.0
		s.fade_sec = 0.0
		s.bursts = []
		s.end_explosion = null
		s.bullet_end = BulletStatus2D.BULLET_END_FLY_ON
		paints.append(s)
	for i in 5:
		rings.append(factory.spawn_volley(ring_data(1000, Vector2(640, 360), 30.0 + i * 18, 30.0, 1000.0)))


func step(frame: int) -> void:
	var cohort := frame % 60
	for slot in range(cohort, 5000, 60):
		rings[floori(slot / 1000.0)].bullet_add_status(slot % 1000, paints[cohort % 3])
