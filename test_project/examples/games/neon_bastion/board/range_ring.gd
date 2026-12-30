extends Node2D
## The reach of the selected tower (or of the tower a pad would get), drawn as a
## warm satin-brass drafting compass ring.

@export var fill := Color(0.722, 0.525, 0.231, 0.055)
@export var edge := Color(0.80, 0.61, 0.29, 0.78)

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
	draw_arc(Vector2.ZERO, radius, 0.0, TAU, 96, edge, 1.8, true)
	draw_arc(Vector2.ZERO, maxf(radius - 4.0, 1.0), 0.0, TAU, 96, Color(edge.r, edge.g, edge.b, edge.a * 0.35), 1.0, true)
	# Drafting compass ticks around the rim.
	var tick_col := Color(edge.r, edge.g, edge.b, edge.a * 0.72)
	for i in 24:
		var ang := TAU * float(i) / 24.0
		var dir := Vector2.from_angle(ang)
		var tick_len := 7.0 if (i % 6 == 0) else 4.0
		draw_line(dir * (radius - tick_len), dir * radius, tick_col, 1.2, true)
