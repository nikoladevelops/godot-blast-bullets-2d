extends PropertyRow
## On or off.

@onready var _box: CheckBox = $Box


func _show_value(value: Variant) -> void:
	_box.set_pressed_no_signal(bool(value))
