extends CanvasLayer
## The games' pause menu. It keeps running while the tree is paused
## (process_mode Always): P or Esc pauses and resumes, Esc while paused returns
## to the launcher, R restarts. Pausing the tree stops the factory too:
## bullets, lasers, timers and sounds hold exactly where they are.

const LAUNCHER := "res://main.tscn"

## The game it pauses (its `playing` says whether there is anything to pause).
@export var game: Node

@onready var _card: Control = $Card


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed or event.echo:
		return
	var paused := get_tree().paused
	var key: Key = event.physical_keycode
	if key != KEY_P and key != KEY_ESCAPE and not (key == KEY_R and paused):
		return # everything else (R while playing too) belongs to the game
	# Handled first: leaving or restarting removes this node from the tree at once.
	get_viewport().set_input_as_handled()
	match key:
		KEY_P:
			set_paused(not paused)
		KEY_ESCAPE:
			if paused or not game.playing: # a second Esc, or Esc on a title / end card: leave
				leave()
			else:
				set_paused(true)
		KEY_R:
			get_tree().paused = false
			get_tree().reload_current_scene()


func set_paused(on: bool) -> void:
	if on and not game.playing:
		return
	get_tree().paused = on
	_card.visible = on


func leave() -> void:
	get_tree().paused = false
	if get_tree().current_scene == game:
		get_tree().change_scene_to_file(LAUNCHER)


func _exit_tree() -> void:
	if is_inside_tree() and get_tree() != null:
		get_tree().paused = false # never leave the tree paused behind a freed game
