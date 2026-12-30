extends Control
## The color picker of the collision debugger, in the middle of the screen until it is closed.

signal color_changed(color: Color)
## It opened (true) or closed (false).
signal opened(is_open: bool)

@onready var _picker: ColorPicker = $DebuggerColorPicker


func set_color(color: Color) -> void:
	_picker.color = color


func open() -> void:
	show()
	opened.emit(true)


func close() -> void:
	hide()
	opened.emit(false)


func _on_picker_color_changed(color: Color) -> void:
	color_changed.emit(color)
