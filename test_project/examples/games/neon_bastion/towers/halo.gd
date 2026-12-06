extends "res://examples/games/neon_bastion/towers/tower.gd"
## The Halo tower: a ring of orbs circling the tower. The Weapon's Homing
## group targets the tower itself and its Orbiting group keeps the bullets on
## a ring around that target. The orbs never die on a hit
## (bullet_max_collision_count 0) and never time out: one shot is the whole
## shield, fired again when the tower is upgraded.


func _ready() -> void:
	super()
	weapon.homing_target_path = weapon.get_path_to(self)


var _ring_refresh_queued := false


## One new ring per frame, however many tier changes the frame saw (a buy-max
## loop upgrades twice): clearing now and shooting later stacked one ring per
## change. The old ring goes and the new one is fired together, deferred (a
## tier change may come from a hit handler, where shoot_once is refused).
func on_tier_changed() -> void:
	if _ring_refresh_queued:
		return
	_ring_refresh_queued = true
	_refresh_ring.call_deferred()


func _refresh_ring() -> void:
	_ring_refresh_queued = false
	if is_queued_for_deletion() or not is_inside_tree():
		return # sold in the same frame: no shield for a tower that is going
	weapon.clear_active_bullets(false) # the old ring goes, silently
	weapon.shoot_once() # the new one: more orbs per tier
