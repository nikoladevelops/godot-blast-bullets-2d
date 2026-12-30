extends Node2D
## The reach of the selected tower (or of the tower a pad would get).

@export var fill := Color(0.455, 0.702, 0.827, 0.07)
@export var edge := Color(0.455, 0.702, 0.827, 0.75)

var radius := 0.0


func show_around(center: Vector2, new_radius: float) -> void:
	global_position = center
	radius = new_radius
	queue_redraw()
	show()


func _draw() -> void:
	if radius <= 0.0:
		return
	draw_circle(Vector2.ZERO, radius, fill)
	draw_arc(Vector2.ZERO, radius, 0.0, TAU, 96, edge, 2.0, true)
