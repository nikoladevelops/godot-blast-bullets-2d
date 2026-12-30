extends HBoxContainer
## One Resource of an array: open it or take it out.

signal open_pressed
signal remove_pressed


func setup(index: int, item: Object) -> void:
	$Open.text = "[%d] %s" % [index, item.get_class()]


func _on_open_pressed() -> void:
	open_pressed.emit()


func _on_remove_pressed() -> void:
	remove_pressed.emit()
