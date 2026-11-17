extends "res://examples/games/neon_bastion/tower.gd"
## The Halo tower: a ring of orbs circling the tower. The Weapon's Homing
## group targets the tower itself and its Orbiting group keeps the bullets on
## a ring around that target. The orbs never die on a hit
## (bullet_max_collision_count 0) and never time out: one shot is the whole
## shield, fired again when the tower is upgraded.


func _ready() -> void:
	super()
	weapon.homing_target_path = weapon.get_path_to(self)


func on_tier_changed() -> void:
	weapon.clear_active_bullets(false) # the old ring goes, silently
	weapon.shoot_once.call_deferred() # the new one: more orbs per tier
