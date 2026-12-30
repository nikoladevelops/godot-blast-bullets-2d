extends "res://examples/common/example.gd"
## A small complete fight, wired the way a game usually is:
## - the Player is a BulletPlayer2D: its guns are child nodes that fire while
##   you hold Space or the left mouse button;
## - the boss is a BulletActor2D that strafes along a Path2D (its state Strafe)
##   and carries a gun;
## - both take the other one's bullets by themselves: health, damage and death
##   are properties and signals, there is no hit handler;
## - B is a bomb: it clears only the bullets that can hit you (can_hit_mask).

@onready var boss: BulletActor2D = $Boss


func _ready() -> void:
	super()
	hud.follow_health("boss", "HIVE", boss)
	boss.died.connect(_on_boss_died)
	player.game_over.connect(_on_player_died)


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if event.pressed and not event.echo and event.physical_keycode == KEY_B:
		bomb()


## Clears every bullet that can hurt the player; your own shots keep flying.
## Returns how many it cleared.
func bomb() -> int:
	FX.bomb(factory, player.global_position)
	return factory.clear_bullets_in_circle(player.global_position, 4000.0, PLAYER_LAYER)


func _on_boss_died(_source: Object) -> void:
	factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER) # its bullets go with it
	FX.boss_death(factory, boss.global_position, 70.0)
	hud.show_end_screen("BOSS DEFEATED", "Two characters and their guns, no hit handler.", Color(0.4, 1.0, 0.7))


func _on_player_died() -> void:
	boss.get_node("Gun").shooting_enabled = false
	hud.show_end_screen("YOU DIED", "The boss had %d health left." % boss.health, Color(1.0, 0.35, 0.35))
