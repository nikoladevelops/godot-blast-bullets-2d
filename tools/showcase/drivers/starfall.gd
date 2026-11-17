extends RefCounted
## Plays Starfall for the look check: starts, holds fire, jumps to each boss.

func step(_tree: SceneTree, scene: Node, frame: int) -> void:
	if frame == 30:
		scene.begin()
		Input.action_press(&"player_shoot")
	if frame > 30:
		scene.player.make_invulnerable(1.0)
	if frame == 520: # jump ahead: the first boss
		for e in scene.enemies.get_children():
			e.queue_free()
		scene.run_timeline([[0.1, "boss", scene.HIVE]])
	if frame == 1150 and is_instance_valid(scene.boss):
		scene.boss.take_damage(scene.boss.health - 400)
	if frame == 1500:
		scene.boss.take_damage(100000)
		scene.run_timeline([[3.0, "boss", scene.SOVEREIGN]])
