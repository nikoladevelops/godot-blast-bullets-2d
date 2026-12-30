extends PropertyRow
## A String, StringName or NodePath: written when the field loses the focus (Enter does that too).

@onready var _text: LineEdit = $Text


func _show_value(value: Variant) -> void:
	if not _text.has_focus():
		_text.text = str(value)


func _on_text_submitted(_new_text: String) -> void:
	_text.release_focus()


func _on_text_focus_exited() -> void:
	var value: Variant = _text.text
	match property.type:
		TYPE_STRING_NAME:
			value = StringName(_text.text)
		TYPE_NODE_PATH:
			value = NodePath(_text.text)
	if is_instance_valid(object) and object.get(property.name) != value:
		write(value)
