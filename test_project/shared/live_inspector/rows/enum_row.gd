extends PropertyRow
## One of several named choices ("Aimed,Random:4,Fixed").

@onready var _choices: OptionButton = $Choices


func _prepare() -> void:
	var next := 0
	for part in (property.hint_string as String).split(","):
		var pair := part.split(":")
		var value := int(pair[1]) if pair.size() > 1 else next
		_choices.add_item(pair[0].strip_edges(), value)
		next = value + 1


func _show_value(value: Variant) -> void:
	var index := _choices.get_item_index(int(value))
	if index >= 0 and _choices.selected != index:
		_choices.select(index)


func _on_choices_item_selected(index: int) -> void:
	write(_choices.get_item_id(index))
