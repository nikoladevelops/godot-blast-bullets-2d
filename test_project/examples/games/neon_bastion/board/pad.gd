extends Sprite2D
## A building pad. The game puts a tower on it and lights the selected one.

@export var normal_texture: Texture2D
@export var selected_texture: Texture2D
## How far from its centre a click still picks it.
@export var radius := 34.0

var selected := false:
	set(value):
		selected = value
		texture = selected_texture if selected else normal_texture
var tower: Node2D


func contains(point: Vector2) -> bool:
	return global_position.distance_to(point) <= radius
