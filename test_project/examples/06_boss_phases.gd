extends "res://examples/common/example.gd"
## A boss with two phases. The boss is a BulletSpawner2D with a sprite and a
## hurtbox as children. Every hit costs it the bullet's damage; below half
## health it switches from a ring to a fast double spiral: pattern settings
## are plain properties, set from code like any inspector value.

const MAX_HP := 400

var hp := MAX_HP
var phase := 1
@onready var boss: BulletSpawner2D = $Boss


func _ready() -> void:
	super()
	boss.add_to_group(&"enemy") # the Homing weapon hunts this group
	factory.area_entered.connect(_on_bullet_hit)
	_show_hp()


func _show_hp() -> void:
	hud.set_bar("boss", "WARDEN", hp, MAX_HP, Color(1.0, 0.25, 0.6))


## One handler for every bullet: the boss's shots and yours.
func _on_bullet_hit(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	if target == player:
		player.hit()
	elif target == $Boss/Hurtbox and hp > 0:
		hp = maxi(hp - damage_of(volley, bullet_index), 0)
		_show_hp()
		Juice.flash($Boss/Ship)
		if phase == 1 and hp * 2 <= MAX_HP:
			_enter_phase_two()
		elif hp == 0:
			_die()


func _enter_phase_two() -> void:
	phase = 2
	# One call sets the whole attack up (unknown names are refused with a
	# suggestion); boss.restore_settings() would bring phase one back.
	boss.apply_settings({
		"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL,
		"helper_bullets_amount": 4,
		"helper_multispiral_arms": 2, # a double spiral
		"shoot_interval_sec": 0.09,
		"spin_speed_deg_per_sec": 140.0,
	})
	factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER) # a breath between phases
	FX.explosion(factory, boss.global_position, 1)
	hud.announce("PHASE 2", Color(1.0, 0.3, 0.6))


func _die() -> void:
	boss.shooting_enabled = false
	factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER) # its bullets go with it
	FX.boss_death(factory, boss.global_position, 70.0)
	boss.hide()
	$Boss/Hurtbox.set_deferred(&"monitorable", false)
	hud.show_end_screen("BOSS DEFEATED", "Phases are just properties changed at the right moment.", Color(0.4, 1.0, 0.7))
