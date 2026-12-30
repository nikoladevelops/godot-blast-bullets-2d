extends BlastBenchmark
## Frame time includes the actors and the physics server, factory tick does not.

var target := Node2D.new()


func describe() -> String:
	return "500 actors separating while chasing a moving group target"


func setup() -> void:
	add_child(target)
	target.add_to_group(&"chase_target")
	for i in 500:
		var actor := BulletActor2D.new()
		actor.position = Vector2(640, 360) + Vector2.from_angle(i * TAU / 500) * 320
		actor.separation_radius = 12.0
		actor.separation_strength = 600.0
		actor.target_group = &"chase_target"
		var state := ActorState2D.new()
		state.move = ActorState2D.MOVE_CHASE
		actor.add_child(state)
		add_child(actor)


func step(frame: int) -> void:
	target.position = Vector2(640, 360) + Vector2.from_angle(frame * 0.03) * 240
