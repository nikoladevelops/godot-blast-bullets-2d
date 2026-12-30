extends PropertyRow
## A whole or a decimal number.

@onready var _field: SpinField = $Field


func _prepare() -> void:
	_field.configure(property, property.type == TYPE_INT)


func _show_value(value: Variant) -> void:
	if not _field.is_typing():
		_field.set_value_no_signal(float(value))


func _on_field_value_changed(value: float) -> void:
	if property.type == TYPE_INT:
		write(int(value))
	else:
		write(value)
