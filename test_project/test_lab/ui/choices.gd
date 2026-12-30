class_name Choices
extends Container
## A container whose ChoiceButtons are one question: exactly one of them is chosen and lit.
## Other buttons may stand between them, they are left alone.

## Another button than the chosen one was pressed.
signal chosen(value: Variant)

## The button chosen at the start (0 = the first ChoiceButton).
@export var selected := 0
@export var lit_theme: Theme = preload("res://test_lab/ui/btn_enabled_theme.tres")
@export var dim_theme: Theme = preload("res://test_lab/ui/btn_disabled_theme.tres")

var _buttons: Array[ChoiceButton] = []


func _ready() -> void:
	for child in get_children():
		if child is ChoiceButton:
			child.pressed.connect(_choose.bind(_buttons.size()))
			child.theme = lit_theme if _buttons.size() == selected else dim_theme
			_buttons.append(child)


## The value of the chosen button.
func value() -> Variant:
	return _buttons[selected].value


func _choose(index: int) -> void:
	if index == selected:
		return
	_buttons[selected].theme = dim_theme
	_buttons[index].theme = lit_theme
	selected = index
	chosen.emit(value())
