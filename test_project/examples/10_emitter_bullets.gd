extends "res://examples/common/example.gd"
## Bullets that shoot. Turret/Spawner fires slow carrier orbs; its Emitter
## Bullets group makes every flying carrier fire the pattern of ANOTHER
## spawner (Turret/Needles, the template, its own shooting off) on a timer.
## The template can be any spawner: a ring, an aimed fan, even lasers.


func _ready() -> void:
	super()
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())
