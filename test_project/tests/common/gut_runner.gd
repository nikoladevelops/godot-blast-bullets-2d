extends "res://addons/gut/gut_cmdln.gd"
## --fixed-fps controls frame pacing. Set the physics clock separately so
## one simulated frame still advances one tick, even in the 120 Hz showcase.
func _init() -> void:
	Engine.physics_ticks_per_second = 60
	super()
