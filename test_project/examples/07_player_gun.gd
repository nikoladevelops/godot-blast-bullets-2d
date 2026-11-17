extends "res://examples/common/example.gd"
## A small complete fight, wired the way a game usually is:
## - the Player's weapons are BulletSpawner2D nodes that fire only while you
##   hold Space or the left mouse button (examples/common/player.gd);
## - ONE handler on the factory takes every hit, yours and the boss's. The
##   damage comes from each bullet's custom data (examples/common/bullet_damage.gd);
## - the boss is a BulletSpawner2D that strafes along a Path2D (its Movement
##   group); the hurtbox is its child, so it moves with it;
## - B is a bomb: it clears only the bullets that can hit you (can_hit_mask).

const BOSS_MAX_HP := 200
const PLAYER_MAX_HP := 10

var boss_hp := BOSS_MAX_HP
var player_hp := PLAYER_MAX_HP
@onready var boss: BulletSpawner2D = $Boss


func _ready() -> void:
	super()
	boss.add_to_group(&"enemy") # the Homing weapon hunts this group
	factory.area_entered.connect(_on_bullet_hit)
	_show_health()


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if event.pressed and not event.echo and event.physical_keycode == KEY_B:
		bomb()


## Clears every bullet that can hurt the player; your own shots keep flying.
## Returns how many it cleared.
func bomb() -> int:
	FX.bomb(factory, player.global_position)
	return factory.clear_bullets_in_circle(player.global_position, 4000.0, PLAYER_LAYER)


## Every bullet in the scene reports here: no spawner has a handler of its
## own, so their hits fall through to the factory.
func _on_bullet_hit(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	if target == $Boss/Hurtbox and boss_hp > 0:
		boss_hp = maxi(boss_hp - damage_of(volley, bullet_index), 0)
		Juice.flash($Boss/Ship)
		if boss_hp == 0:
			_boss_defeated()
	elif target == player and player_hp > 0 and player.hit():
		player_hp = maxi(player_hp - damage_of(volley, bullet_index), 0)
		if player_hp == 0:
			FX.explosion(factory, player.global_position, 1)
			player.die()
			boss.shooting_enabled = false
			hud.show_end_screen("YOU DIED", "The boss had %d health left." % boss_hp, Color(1.0, 0.35, 0.35))
	_show_health()


func _boss_defeated() -> void:
	var at := boss.global_position # where it dies (read before anything moves it)
	boss.shooting_enabled = false
	boss.movement_stop(false) # stop in place: the default resets it to the path's start
	factory.clear_bullets_in_circle(at, 4000.0, PLAYER_LAYER) # its bullets go with it
	FX.boss_death(factory, at, 70.0)
	boss.hide()
	$Boss/Hurtbox.set_deferred(&"monitorable", false)
	hud.show_end_screen("BOSS DEFEATED", "One hit handler, damage from custom data.", Color(0.4, 1.0, 0.7))


func _show_health() -> void:
	hud.set_bar("boss", "HIVE", boss_hp, BOSS_MAX_HP, Color(0.3, 1.0, 0.55))
	hud.set_bar("player", "YOU", player_hp, PLAYER_MAX_HP, Color(0.3, 0.9, 1.0))
