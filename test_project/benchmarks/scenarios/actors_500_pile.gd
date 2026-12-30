extends BlastBenchmark
## Include the first physics tick, when every circle overlaps every other one.


func describe() -> String:
	return "First second of 500 chasers starting within one pixel"


func setup() -> void:
	warmup_frames = 0
	measure_frames = 60
	var target := Node2D.new()
	target.position = Vector2(100000, 0)
	target.add_to_group(&"pile_target")
	add_child(target)
	for i in 500:
		var actor := BulletActor2D.new()
		actor.position = Vector2(640, 360) + Vector2.from_angle(i * 2.39996323) * sqrt(i / 500.0)
		actor.separation_radius = 15.0
		actor.target_group = &"pile_target"
		var state := ActorState2D.new()
		state.move = ActorState2D.MOVE_CHASE
		actor.add_child(state)
		add_child(actor)


func results() -> Dictionary:
	extra["first_frame_ms"] = _frame_us[0] / 1000.0
	extra["following_p99_ms"] = _stats_ms(_frame_us.slice(1)).p99
	return super()
