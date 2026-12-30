extends SceneTree
## Tool frame numbers and captures use the same clock as the test suites.
func _init() -> void:
	Engine.physics_ticks_per_second = 60
