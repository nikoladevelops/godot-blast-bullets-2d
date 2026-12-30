extends Node2D
## The player as a tank: the hull turns the way it drives (it backs up instead
## of turning around), the turret aims at the mouse. Until the mouse moves the
## turret points up, so the keyboard alone is enough to play.

const HULL_TURN := 7.0
const TURRET_TURN := 12.0

var _mouse_used := false
## Where the turret points, 0 = up.
var _aim := 0.0
@onready var _hull: Sprite2D = $Hull
@onready var _turret: Sprite2D = $Turret


func _input(event: InputEvent) -> void:
	if event is InputEventMouseMotion:
		_mouse_used = true


## Called by the player every physics tick. Returns the direction of the guns.
## Both parts turn at a limited speed: physics interpolation then draws every
## step in between, a jump would smear.
func drive(way: Vector2, delta: float) -> float:
	if way.length_squared() > 0.01:
		var there := way.angle()
		if absf(angle_difference(_hull.rotation, there)) > PI / 2:
			there += PI
		_hull.rotation = rotate_toward(_hull.rotation, there, HULL_TURN * delta)
	if _mouse_used:
		var to_mouse := get_global_mouse_position() - global_position
		if to_mouse.length_squared() > 100.0:
			_aim = rotate_toward(_aim, to_mouse.angle() + PI / 2, TURRET_TURN * delta)
	_turret.rotation = _aim - PI / 2
	return _aim
