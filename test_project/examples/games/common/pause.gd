extends Node
## The games' pause menu. It keeps running while the tree is paused
## (process_mode ALWAYS): P or Esc pauses and resumes, Esc while paused
## returns to the launcher, R restarts. Pausing the tree stops the factory
## too: bullets, lasers, timers and sounds hold exactly where they are.

const LAUNCHER := "res://main.tscn"

var game: Node
var _card: Control


func _init() -> void:
	name = "Pause"
	process_mode = Node.PROCESS_MODE_ALWAYS


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed or event.echo:
		return
	var paused := get_tree().paused
	match event.physical_keycode:
		KEY_P:
			set_paused(not paused)
		KEY_ESCAPE:
			if paused or not game.playing: # a second Esc, or Esc on a title / end card: leave
				leave()
			else:
				set_paused(true)
		KEY_R:
			if paused:
				get_tree().paused = false
				get_tree().reload_current_scene()
		_:
			return
	get_viewport().set_input_as_handled()


func set_paused(on: bool) -> void:
	if on and not game.playing:
		return
	get_tree().paused = on
	if is_instance_valid(_card):
		_card.queue_free()
	if on:
		_card = game._make_card("PAUSED", "", "P  resume        R  restart        Esc  menu")


func leave() -> void:
	get_tree().paused = false
	if get_tree().current_scene == game:
		get_tree().change_scene_to_file(LAUNCHER)


func _exit_tree() -> void:
	if is_inside_tree() and get_tree() != null:
		get_tree().paused = false # never leave the tree paused behind a freed game
