extends Node2D
## Now and then a small spark jumps between two corner posts of a Tesla coil.
## A child of the coil's picture, so it is measured in that picture's pixels.

## From the middle of the coil to a post, along x and along y.
@export var reach := 57.0
@export var color := Color(0.75, 1.1, 1.5)

const CORNERS: Array[Vector2] = [Vector2(-1, -1), Vector2(1, -1), Vector2(1, 1), Vector2(-1, 1)]
const LINKS := 7
const SHOWN_SEC := 0.14
## It flickers this often, on every screen alike.
const SHAPE_SEC := 0.035

var _wait := 0.4
var _shown := 0.0
var _shape := 0.0


func _process(delta: float) -> void:
	_wait -= delta
	if _wait <= 0.0:
		_wait = randf_range(0.5, 1.4)
		_shown = SHOWN_SEC
		_shape = SHAPE_SEC
		queue_redraw()
	elif _shown > 0.0:
		_shown -= delta
		_shape -= delta
		if _shape <= 0.0 or _shown <= 0.0:
			_shape = maxf(_shape + SHAPE_SEC, 0.0)
			queue_redraw()


func _draw() -> void:
	if _shown <= 0.0:
		return
	var first := randi() % 4
	var from := CORNERS[first] * reach
	var to := CORNERS[(first + 1) % 4] * reach
	var across := (to - from).orthogonal().normalized()
	var points := PackedVector2Array()
	for i in LINKS + 1:
		var bend := randf_range(-9.0, 9.0) if i > 0 and i < LINKS else 0.0
		points.append(from.lerp(to, float(i) / LINKS) + across * bend)
	draw_polyline(points, Color(color, 0.35), 9.0)
	draw_polyline(points, color, 3.5)
