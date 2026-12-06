class_name HealthComponent
extends Node
## Health for anything that can be hurt: an enemy, a boss, a creep.
## Add it as a child, set Max Health in the inspector and connect its signals.
## A HurtboxComponent calls take_damage() when a bullet or a beam lands.

signal changed(health: int, max_health: int)
signal died

@export var max_health := 10

var health := 0


func _ready() -> void:
	health = max_health


## Sets a new maximum and refills (a tougher copy for a later stage).
func reset(new_max_health: int) -> void:
	max_health = maxi(new_max_health, 1)
	health = max_health
	changed.emit(health, max_health)


func is_alive() -> bool:
	return health > 0


func ratio() -> float:
	return float(health) / max_health


func take_damage(amount: int) -> void:
	if health <= 0:
		return
	health = maxi(health - amount, 0)
	changed.emit(health, max_health)
	if health == 0:
		died.emit()
