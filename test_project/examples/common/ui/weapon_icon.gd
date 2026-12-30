@tool
extends Control
## A small drawing of a player weapon's pattern (the shot goes up), for the
## weapon bar of the HUD.

enum Kind { RAPID, SPREAD, HOMING, NOVA }

const ACCENT := Color(0.176, 0.651, 0.659)
const DIM := Color(0.72, 0.68, 0.6, 0.65)

@export var kind := Kind.RAPID:
	set(value):
		kind = value
		queue_redraw()
@export var lit := false:
	set(value):
		lit = value
		queue_redraw()


func _draw() -> void:
	var c := size / 2.0 + Vector2(0, 8)
	var col := ACCENT if lit else DIM
	match kind:
		Kind.RAPID: # two tight streams
			for x: float in [-5.0, 5.0]:
				for k in 3:
					draw_circle(c + Vector2(x, -k * 8.0), 2.4, col)
		Kind.SPREAD: # a wide fan
			for k in 7:
				draw_circle(c + Vector2.from_angle(-PI / 2 + (k - 3) * 0.17) * 17.0, 2.4, col)
		Kind.HOMING: # curving trails toward a target
			for side: float in [-1.0, 1.0]:
				var pts := PackedVector2Array()
				for t in 9:
					var f := t / 8.0
					pts.append(c + Vector2(side * 13.0 * (1.0 - f) * (1.0 - f), -f * 20.0))
				draw_polyline(pts, col, 2.0, true)
			draw_circle(c + Vector2(0, -21), 3.4, Color(1.0, 0.45, 0.45, col.a))
		Kind.NOVA: # a ring
			for k in 12:
				draw_circle(c + Vector2(0, -8) + Vector2.from_angle(TAU * k / 12.0) * 12.0, 2.0, col)
