class_name RotationRange
extends Resource
## Random spins for a volley. x is the lowest, y the highest value.

@export var rotation_speed := Vector2(2.5, 8.5)
@export var max_rotation_speed := Vector2(13, 23)
@export var rotation_acceleration := Vector2(8, 12)


func roll(amount: int) -> Array[BulletRotationData2D]:
	return BulletRotationData2D.generate_random_data(amount, rotation_speed.x, rotation_speed.y,
			max_rotation_speed.x, max_rotation_speed.y, rotation_acceleration.x, rotation_acceleration.y)
