extends RefCounted
## Drives the stress test for the look check: a big load, overdrive, shapes on.

func step(_tree: SceneTree, scene: Node, frame: int) -> void:
	if frame == 30:
		scene.set_load(16, 256)
		scene.set_overdrive(true)
		Input.action_press(&"player_shoot")
	if frame > 30:
		scene.player.make_invulnerable(1.0)
	if frame == 420:
		print("STRESS at 16 x 256: fps ", Engine.get_frames_per_second(), " stats ", scene.factory.get_frame_stats())
	if frame == 430:
		scene.factory.is_debugger_enabled = true
		scene.set_load(8, 64)
