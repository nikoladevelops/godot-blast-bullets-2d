@tool
extends Path2D
## Brings a formation: Count planes of one kind follow this path, Gap Px apart,
## and leave at its end. Draw the path in the editor. The last plane can be a
## carrier (it glows amber; the game decides what it drops).

@export var enemy: PackedScene
@export_range(1, 50) var count := 5
@export var gap_px := 70.0
@export var speed := 230.0
@export var last_is_carrier := true
## The pause after the wave's previous spawn.
@export var delay_sec := 0.0
@export var scale_with_stage := true


## Keep gap_px * (count - 1) shorter than the path: planes further back wait
## at its start until their turn.
func spawn(parent: Node) -> Array[Node2D]:
	var planes: Array[Node2D] = []
	for i in count:
		var plane: Node2D = enemy.instantiate()
		parent.add_child(plane)
		plane.follow(self, speed, -gap_px * i)
		plane.carrier = last_is_carrier and i == count - 1
		planes.append(plane)
	return planes
