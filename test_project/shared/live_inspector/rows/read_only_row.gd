extends PropertyRow
## A value that is only shown (packed arrays, dictionaries, transforms).

@onready var _value: Label = $Value


func _show_value(value: Variant) -> void:
	var text := str(value)
	_value.text = text.substr(0, 60) + ("..." if text.length() > 60 else "")
