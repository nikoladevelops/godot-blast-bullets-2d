extends Node2D
## The player as a fighter plane: nose up, it leans into a turn. Its shadow is a
## picture of its own, so that it always falls to the same side.

const LEAN := 0.22

@onready var _plane: AnimatedSprite2D = $Plane
@onready var _shadow: Sprite2D = $Shadow


## Called by the player every physics tick. Returns the direction of the guns.
func drive(way: Vector2, delta: float) -> float:
	_plane.rotation = lerp_angle(_plane.rotation, -PI / 2 + way.x * LEAN, 1.0 - exp(-14.0 * delta))
	_shadow.rotation = _plane.rotation
	return 0.0
