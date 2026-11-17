extends "res://examples/common/example.gd"
## Motion shaped by resources, no code. Three turrets fire the same ring:
## - Left: a speed Curve (BulletCurvesData2D): bullets rush out, stall, then
##   accelerate away.
## - Middle: a BulletWobbleData2D: every bullet weaves like a snake, each a
##   little out of phase with its neighbour.
## - Right: constant acceleration and spin (BulletSpeedData2D,
##   BulletRotationData2D), colored per bullet from a gradient.


func _ready() -> void:
	super()
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())
