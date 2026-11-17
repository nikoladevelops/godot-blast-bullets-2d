extends Sprite2D
## A power-up drifting down the screen. Flying into it collects it.

signal collected

const REACH := 36.0

var _age := 0.0


func _ready() -> void:
	texture = preload("res://shared/art/pickups/power.png")
	scale = Vector2(0.2, 0.2)
	z_index = 5


func _physics_process(delta: float) -> void:
	_age += delta
	position.y += 80.0 * delta
	rotation = sin(_age * 3.0) * 0.2
	var player := get_tree().get_first_node_in_group(&"player") as Node2D
	if player != null and player.visible and player.global_position.distance_to(global_position) < REACH:
		collected.emit()
		queue_free()
	elif position.y > 760.0:
		queue_free()
