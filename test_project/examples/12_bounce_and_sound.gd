extends "res://examples/common/example.gd"
## Bullets that ricochet, with sound and sparks on every bounce. The spawn
## data's Bounce and Ricochet group lists the wall layer (bounce_mask) and
## how often a bullet may bounce; its effect layers and the spawner's Sound
## group react to the "On Bounce" trigger. Sounds go through the factory's
## mixer: many bullets bouncing at once never stack into noise
## (min_interval_sec, max_voices on the sound entry). The spawner's Clash
## group (a default BulletClash2D: Bounce) makes later rings bounce off the
## earlier ones as well: bullets against bullets, no physics layers needed.

var bounces := 0


func _ready() -> void:
	super()
	hud.set_counter("bounces", "Bounces", 0)
	factory.bounce_body_entered.connect(func(_wall: Object, _volley: BulletVolley2D, _index: int) -> void:
		bounces += 1
		hud.set_counter("bounces", "Bounces", bounces))
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())
