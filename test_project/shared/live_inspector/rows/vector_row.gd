extends PropertyRow
## A Vector2 or Vector2i: two numbers.

@onready var _x: SpinField = $Fields/X
@onready var _y: SpinField = $Fields/Y


func _prepare() -> void:
	_x.configure(property, property.type == TYPE_VECTOR2I)
	_y.configure(property, property.type == TYPE_VECTOR2I)


func _show_value(value: Variant) -> void:
	if not _x.is_typing() and not _y.is_typing():
		_x.set_value_no_signal(value.x)
		_y.set_value_no_signal(value.y)


func _on_field_value_changed(_value: float) -> void:
	var vector := Vector2(_x.value, _y.value)
	if property.type == TYPE_VECTOR2I:
		write(Vector2i(vector))
	else:
		write(vector)
