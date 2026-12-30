extends "res://examples/common/example.gd"
## A small, complete shmup fight. The boss is a scene of its own
## (actors/rage_boss.tscn, built like the games' bosses): open it to see the
## three phases (at 100 / 66 / 33 % health) as nodes, and every attack as a
## BulletSpawner2D set up in the inspector, each phase with its own bullet
## colors (bullet_color_mode + bullet_color_gradient). The boss cycles a
## phase's attacks every few seconds; the last phase is a RAGE.
## This script is the fight around it:
## - ONE handler on the factory takes every hit, yours and the boss's
##   (damage from each bullet's custom data);
## - a phase break clears the screen with an explosion (a moment to breathe);
## - health bars for both sides, invulnerability after a hit, end screens.

const PLAYER_MAX_HP := 8

var player_hp := PLAYER_MAX_HP
var over := false
var _hits_taken := 0
var _started_msec := 0
@onready var boss: Node2D = $Boss


func _ready() -> void:
	super()
	factory.area_entered.connect(_on_bullet_hit)
	boss.phase_started.connect(_on_phase_started)
	boss.health.changed.connect(func(_health: int, _max_health: int) -> void: _show_health())
	boss.died.connect(_on_boss_died)
	boss.fly(Vector2(576, -170), Vector2(576, 150), 0.0)
	_started_msec = Time.get_ticks_msec()
	_show_health()


func _on_phase_started(phase: Node) -> void:
	if phase != boss.phases[0]: # a phase break: an explosion and a clear screen
		FX.explosion(factory, boss.global_position, 2)
		factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER)
	hud.announce(phase.title, phase.color)


## Every bullet in the fight reports here (no spawner has a handler of its own).
func _on_bullet_hit(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	if over:
		return
	if target is HurtboxComponent:
		target.hit(damage_of(volley, bullet_index))
	elif target == player and player.hit(): # false while the player is still invulnerable
		player_hp = maxi(player_hp - damage_of(volley, bullet_index), 0)
		_hits_taken += 1
		_show_health()
		if player_hp == 0:
			_player_died()


func _on_boss_died(_boss: Node2D) -> void:
	over = true
	factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER)
	player.can_fire = false
	var seconds := (Time.get_ticks_msec() - _started_msec) / 1000.0
	hud.show_end_screen("BOSS DEFEATED", "Time %.1f s    Hits taken %d" % [seconds, _hits_taken], Color(0.4, 1.0, 0.7))


func _player_died() -> void:
	over = true
	FX.explosion(factory, player.global_position, 1)
	player.die()
	if boss.phase != null:
		boss.phase.stop()
	hud.show_end_screen("YOU DIED", "The boss had %d%% health left" % roundi(100.0 * boss.health.ratio()), Color(1.0, 0.35, 0.35))


func _show_health() -> void:
	hud.set_bar("boss", boss.boss_name, boss.health.health, boss.health.max_health, boss.bar_color)
	hud.set_bar("player", "YOU", player_hp, PLAYER_MAX_HP, Color(0.3, 0.9, 1.0))
