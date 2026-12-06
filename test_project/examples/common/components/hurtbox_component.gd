class_name HurtboxComponent
extends Area2D
## The part of a body that bullets and beams hit. Give it a CollisionShape2D
## child, put it on the enemy layer and point Health at a HealthComponent.
##
## Bullets never call this by themselves: the game's ONE hit handler (on the
## BulletFactory2D, or on a tower's own spawner) checks `target is
## HurtboxComponent` and calls hit() with the damage the bullet carries.

const Juice := preload("res://examples/common/juice.gd")

@export var health: HealthComponent
## Flashes white on every hit (the body's sprite).
@export var flash_target: CanvasItem


func hit(damage: int) -> void:
	if health == null or not health.is_alive():
		return
	health.take_damage(damage)
	Juice.flash(flash_target, Color(3, 3, 3), 0.08)


## Nothing hits it any more and nothing targets it (its groups are left).
## Safe inside a hit handler: the physics change is deferred.
func disable() -> void:
	for group in get_groups():
		if not String(group).begins_with("_"): # the engine's own internal groups stay
			remove_from_group(group)
	set_deferred(&"monitorable", false)
