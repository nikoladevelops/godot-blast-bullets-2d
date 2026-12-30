class_name CollisionChoice
extends Resource
## Which bullets destroy which: the layers (1 to 32) both sides look for.

@export var player_bullet_mask: Array[int] = []
## Monitorable bullets can be seen by other bullets.
@export var player_bullets_monitorable := false
@export var enemy_bullet_mask: Array[int] = []
