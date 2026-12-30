class_name SpeedRange
extends Resource
## Random speeds for a volley. x is the lowest, y the highest value.

@export var speed := Vector2(50, 350)
@export var max_speed := Vector2(900, 900)
@export var acceleration := Vector2(300, 300)


func roll(amount: int) -> Array[BulletSpeedData2D]:
	return BulletSpeedData2D.generate_random_data(amount, speed.x, speed.y, max_speed.x, max_speed.y, acceleration.x, acceleration.y)
