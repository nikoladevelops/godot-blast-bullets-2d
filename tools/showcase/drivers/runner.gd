extends RefCounted
## Plays Void Runner for the look check.

func step(_tree: SceneTree, scene: Node, frame: int) -> void:
	if frame == 30:
		scene.begin()
		Input.action_press(&"player_shoot")
	if frame > 30:
		scene.player.make_invulnerable(1.0)
	if frame == 300:
		scene.power_up()
		scene.power_up()
	if frame == 700:
		scene.power_up()
		scene.power_up()
