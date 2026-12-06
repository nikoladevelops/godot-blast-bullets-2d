extends "res://examples/games/common/shooter/shooter_game.gd"
## Starfall: a bullet hell in three stages. Each stage is a few waves of small
## ships and a boss. Everything is in scenes: open level.tscn to see (and move)
## the waves, bosses/*.tscn for the bosses and their attacks, and
## common/shooter/enemies/ for the ships. This script only shows the stage.


func _ready() -> void:
	super()
	level.stage_started.connect(_on_stage_started)


func _on_stage_started(stage: Node2D) -> void:
	hud.set_counter("stage", "Stage", "%d / %d" % [stage.get_index() + 1, level.get_child_count()])
	hud.announce(stage.title, stage.title_color, 1.2)
