extends Sprite2D
## Something that lies on the ground at the left or right edge of the screen, whatever its width.
## Its height is the y position in the scene.

@export var at_the_right := false
## From the edge inward, in px; less than 0 is partly outside.
@export var inset := 0.0


func hold_to_edge(view_width: float) -> void:
	position.x = view_width - inset if at_the_right else inset
