extends "res://examples/common/example.gd"
## The smallest setup: one BulletSpawner2D, configured in the inspector.
## Select Turret/Spawner and look at Patterns (Ring, 18 bullets), Spin and
## Shooting. Its spawn data (a BulletVolleyData2D) holds the bullet: one
## `texture`, a speed and a collision shape. This script only reacts to hits:
## one handler on the factory.


func _ready() -> void:
	super()
	factory.area_entered.connect(_on_bullet_hit)


## Every bullet in the scene reports here: `target` is the Area2D it touched.
func _on_bullet_hit(target: Object, _volley: BulletVolley2D, _bullet_index: int) -> void:
	if target == player:
		player.hit() # flash, sound, a moment of invulnerability
