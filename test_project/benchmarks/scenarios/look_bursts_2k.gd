extends BlastBenchmark
## 2,000 bullets with a look that throws particles when they are fired and when
## they end, a new wave every half second: the ghosts a factory keeps for them.
var _data: Array[BulletVolleyData2D] = []


func describe() -> String:
	return "2k dressed bullets every 30 frames, bursts at both ends"


func setup() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	for i in 4:
		var data := ring_data(500, Vector2(500 + 300 * i, 540), 30.0, 180.0, 0.45)
		data.look = look
		_data.append(data)


func step(frame: int) -> void:
	if frame % 30 == 0:
		for data in _data:
			factory.spawn_volley(data)
