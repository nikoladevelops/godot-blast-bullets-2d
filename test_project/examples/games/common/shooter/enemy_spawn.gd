@tool
extends Marker2D
## Brings one enemy: it flies in from From to this marker, fights for Stay Sec
## seconds, then leaves the way it came (a boss stays until it is beaten).
## The editor draws its way in.

## The enemy's scene (shooter/enemies/*.tscn, a boss scene).
@export var enemy: PackedScene
## Where it comes from (global, usually just above the screen).
@export var from := Vector2(576, -60):
	set(value):
		from = value
		queue_redraw()
@export var stay_sec := 6.0
## The pause after the wave's previous spawn.
@export var delay_sec := 0.0
## Off for a boss: the stage's health scale leaves it alone.
@export var scale_with_stage := true


func spawn(parent: Node) -> Array[Node2D]:
	var plane: Node2D = enemy.instantiate()
	parent.add_child(plane)
	plane.fly(from, global_position, stay_sec)
	return [plane]


func _draw() -> void:
	if Engine.is_editor_hint():
		draw_line(to_local(from), Vector2.ZERO, Color(1.0, 0.6, 0.3, 0.6), 2.0)
		draw_circle(Vector2.ZERO, 6.0, Color(1.0, 0.6, 0.3, 0.8))
