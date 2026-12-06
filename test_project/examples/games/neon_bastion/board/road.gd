@tool
extends Path2D
## The road the creeps walk: a Path2D (edit its curve in the editor) whose
## Line2D children draw it, styled in the inspector (a neon edge, the dark
## surface, a faint centre line). The creeps walk as children of this node.


func _ready() -> void:
	curve.changed.connect(_redraw_lines)
	_redraw_lines()


func _redraw_lines() -> void:
	var points := curve.get_baked_points()
	for line in get_children():
		if line is Line2D:
			line.points = points
