extends PropertyRow
## A color.

@onready var _picker: ColorPickerButton = $Picker


func _show_value(value: Variant) -> void:
	_picker.color = value
