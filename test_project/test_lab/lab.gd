extends Node2D
## The test lab: every feature live, driven from the sidebar (UI). The scene
## wires itself in the inspector: the Player fires into the BulletFactory2D,
## the enemy spawners hand their enemies the factory and the player, and the
## UI's controls act on the factory, the player and the enemy spawners.
## The factory's script (bullet_factory_2d.gd) handles every hit.

## Prints one line per spawner hit (off by default: per-hit printing distorts
## the measured FPS).
@export var log_spawner_hits := false


func _ready() -> void:
	# Same as Debug > Visible Collision Shapes: every collision shape is drawn.
	get_tree().debug_collisions_hint = true
	# The live inspector (F2) finds the factory and the spawners itself; the
	# player's bullets are plain script data, so they are added by hand.
	var player_data: PlayerData = $Player.player_data_node
	$LiveInspector.add_target("Player bullets  (BulletVolleyData2D)", func(): return player_data.volley_data)


## Esc returns to the launcher (when the lab was opened from it or run on its own).
func _unhandled_key_input(event: InputEvent) -> void:
	if event.pressed and not event.echo and event.physical_keycode == KEY_ESCAPE and get_tree().current_scene == self:
		get_tree().change_scene_to_file("res://main.tscn")


func _on_bullet_spawner_2d_area_entered(_hit_target_area: Object, _volley: BulletVolley2D, _bullet_index: int) -> void:
	if log_spawner_hits:
		print("Spawner hit an area!")


func _on_bullet_spawner_2d_body_entered(_hit_target_body: Object, _volley: BulletVolley2D, _bullet_index: int) -> void:
	if log_spawner_hits:
		print("Spawner hit a body!")


func _on_bullet_spawner_2d_bullet_grazed(_target: Node2D, volley: BulletVolley2D, bullet_index: int, _zone: GrazeZone2D, ring_index: int) -> void:
	print("Bullet volley" + str(volley) + " at index " + str(bullet_index) + " grazed " + str(ring_index))
