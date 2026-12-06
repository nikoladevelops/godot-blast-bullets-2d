extends Sprite2D
## A power-up drifting down the screen. Flying into it collects it.

signal collected

## How close the player must fly.
@export var reach := 36.0
@export var fall_speed := 80.0

var _age := 0.0


func _physics_process(delta: float) -> void:
	_age += delta
	position.y += fall_speed * delta
	rotation = sin(_age * 3.0) * 0.2
	var player := get_tree().get_first_node_in_group(&"player") as Node2D
	if player != null and player.visible and player.global_position.distance_to(global_position) < reach:
		collected.emit()
		queue_free()
	elif position.y > get_viewport_rect().size.y + 40.0:
		queue_free()
