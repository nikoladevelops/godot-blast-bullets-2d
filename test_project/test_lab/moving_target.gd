extends Sprite2D

@export var speed:int = 200
@export var range_x:int = 30
@export var direction:int = 1
@export var switch_direction_when_reaching_range_x:bool = true

var original_global_position:Vector2

var max_x_range:float
var min_x_range:float

func _ready()->void:
	original_global_position = global_position
	max_x_range = original_global_position.x + range_x
	min_x_range = original_global_position.x - range_x

func _physics_process(delta: float) -> void:
	global_position.x += direction * speed * delta
	if not switch_direction_when_reaching_range_x or range_x <= 0:
		return
	# Past the end of its range it comes back by as much as it went too far, so
	# its path is the same at every physics tick rate.
	var x := global_position.x
	if x >= max_x_range or x <= min_x_range:
		var cycle := fposmod(x - min_x_range, 4.0 * range_x)
		if cycle == 0.0:
			direction = 1
		elif cycle == 2.0 * range_x:
			direction = -1
		elif cycle > 2.0 * range_x:
			direction = -direction
		global_position.x = min_x_range + pingpong(x - min_x_range, 2.0 * range_x)
