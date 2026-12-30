extends "res://examples/games/common/shooter/shooter_game.gd"
## Void Runner: a scrolling shmup. Formations sweep in along their paths
## (level.tscn: every Formation is a Path2D you can reshape), amber carriers
## drop power-ups that upgrade your guns (the player's weapon spawners: more
## bolts, then homing missiles and a spread firing along), a mid-boss guards
## the halfway point and a final boss the end.

const POWER_UP := preload("res://examples/games/void_runner/power_up.tscn")
const MAX_POWER := 5

var power := 1


func _ready() -> void:
	super()
	player.weapon_keys_locked = true # the guns come from power-ups here
	hud.set_weapons([])
	level.stage_started.connect(func(stage: Node2D) -> void: hud.announce(stage.title, stage.title_color))
	_apply_power()


func on_enemy_died(enemy: Node2D) -> void:
	if enemy.carrier:
		var item: Node2D = POWER_UP.instantiate()
		item.position = enemy.global_position
		item.collected.connect(power_up)
		add_child(item)
		item.reset_physics_interpolation()


## One level up: see _apply_power for what each level adds.
func power_up() -> void:
	add_score(500)
	factory.play_sound(SND_POWER, player.global_position)
	if power >= MAX_POWER:
		bombs += 1 # nothing left to upgrade: a bomb instead
		_show_stats()
		return
	power += 1
	_apply_power()
	hud.announce("POWER UP", Color(0.176, 0.651, 0.659), 0.4)


## The guns ARE the player's weapon spawners; a level only changes their
## properties and which of them fire together.
func _apply_power() -> void:
	var rapid: BulletSpawner2D = player.weapons[0]
	rapid.helper_bullets_amount = [2, 3, 3, 5, 5][power - 1]
	rapid.helper_fan_spread = [0.07, 0.14, 0.14, 0.3, 0.3][power - 1]
	rapid.shoot_interval_sec = [0.1, 0.095, 0.09, 0.085, 0.075][power - 1]
	player.extra_weapons.clear()
	if power >= 3:
		player.extra_weapons.append(2) # the Homing weapon fires along
	if power >= 5:
		player.extra_weapons.append(1) # and the Spread
	hud.set_counter("power", "Power", "%d / %d" % [power, MAX_POWER])


func player_hit() -> void:
	var before := lives
	super()
	if lives < before and power > 1 and not over: # a hit costs a power level
		power -= 1
		_apply_power()
