extends Node
## Esc for a scene without a script of its own (examples/00_first_game): back
## to the launcher, R plays it again. The launcher leaves one behind; every
## other scene handles its keys itself.

const LAUNCHER := "res://main.tscn"


func _unhandled_key_input(event: InputEvent) -> void:
	var scene := get_tree().current_scene
	if scene == null or scene.get_script() != null or not event.pressed or event.echo:
		return
	if event.physical_keycode == KEY_ESCAPE:
		get_tree().change_scene_to_file(LAUNCHER)
	elif event.physical_keycode == KEY_R:
		get_tree().reload_current_scene()
