extends RefCounted
## Plays Starfall for the look check: starts, holds fire, jumps to each boss.

const HIVE := preload("res://examples/games/starfall/bosses/hive.tscn")
const SOVEREIGN := preload("res://examples/games/starfall/bosses/sovereign.tscn")


func step(_tree: SceneTree, scene: Node, frame: int) -> void:
	if frame == 30:
		scene.begin()
		Input.action_press(&"player_shoot")
	if frame > 30:
		scene.player.make_invulnerable(1.0)
	if frame == 520: # jump ahead: the second boss
		scene.level.stop()
		for e in scene.enemies.get_children():
			e.queue_free()
		scene.spawn_enemy(HIVE, Vector2(576, -170), Vector2(576, 150), 0.0)
	if frame == 1150 and is_instance_valid(scene.boss):
		scene.boss.health.take_damage(scene.boss.health.health - 400)
	if frame == 1500 and is_instance_valid(scene.boss):
		scene.boss.health.take_damage(100000)
	if frame == 1680:
		scene.spawn_enemy(SOVEREIGN, Vector2(576, -170), Vector2(576, 150), 0.0)
