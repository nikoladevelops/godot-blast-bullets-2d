extends BlastBenchmark
## Pickups that lie around: 1000 gems in 50 volleys, every frame 20 new ones
## drop and the farthest over 1000 become one (what a horde game does).
func describe() -> String:
	return "1000 lying gems, 20 more every frame, the farthest merged into one"

var _gem := BulletPickupData2D.new()
var _player := Node2D.new()

func setup() -> void:
	warmup_frames = 30
	measure_frames = 300
	seed(1)
	_player.position = Vector2(960, 540)
	add_child(_player)
	_gem.magnet_radius = 1.0
	_gem.lifetime_sec = 0.0
	_gem.value = 1
	_gem.merge_group = &"gems"
	for i in 50:
		_drop()

func _drop() -> void:
	var at: Array[Transform2D] = []
	for i in 20:
		at.append(Transform2D(0.0, Vector2(randf_range(0, 1920), randf_range(0, 1080))))
	factory.spawn_pickups(_gem, at, _player)

func step(_frame: int) -> void:
	_drop()
	var from := Time.get_ticks_usec()
	factory.merge_lying_pickups(&"gems", 1000, _gem, _player)
	extra["merge_usec"] = int(extra.get("merge_usec", 0)) + Time.get_ticks_usec() - from
	extra["lying"] = factory.get_lying_pickup_count(&"gems")
