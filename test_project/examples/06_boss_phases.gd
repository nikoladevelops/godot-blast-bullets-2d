extends "res://examples/common/example.gd"
## A boss with two phases, built from nodes. The boss is a BulletActor2D: its
## picture, health and hurtbox are itself. Every ActorState2D below it is a
## phase with its own way to move and its own gun; DoubleSpiral takes over the
## moment the health falls below half (Begins At Once Below Health). This script
## only adds the drama: the bar, a clear screen and the explosions.

@onready var boss: BulletActor2D = $Boss


func _ready() -> void:
	super()
	hud.follow_health("boss", "WARDEN", boss)
	boss.state_changed.connect(_on_phase_changed)
	boss.died.connect(_on_boss_died)


func _on_phase_changed(from: StringName, _to: StringName) -> void:
	if from.is_empty():
		return # the first phase opens the fight
	factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER) # a breath between phases
	FX.explosion(factory, boss.global_position, 1)
	hud.announce("PHASE 2", Color(1.0, 0.3, 0.6))


func _on_boss_died(_source: Object) -> void:
	factory.clear_bullets_in_circle(boss.global_position, 4000.0, PLAYER_LAYER) # its bullets go with it
	FX.boss_death(factory, boss.global_position, 70.0)
	hud.show_end_screen("BOSS DEFEATED", "Each phase is a node with a gun.", Color(0.4, 1.0, 0.7))
