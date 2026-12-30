extends PanelContainer
## One slot of the HUD's weapon bar: the weapon's key and icon, and the name of
## the one in use.

@export var normal_style: StyleBox
@export var selected_style: StyleBox

@onready var _icon: Control = $Lines/Icon
@onready var _name: Label = $Lines/Name


func setup(index: int, weapon_name: String) -> void:
	_icon.kind = index
	$Lines/Key.text = str(index + 1)
	_name.text = weapon_name
	set_selected(false)


func set_selected(on: bool) -> void:
	add_theme_stylebox_override(&"panel", selected_style if on else normal_style)
	modulate = Color(1.0, 1.0, 1.0, 1.0) if on else Color(0.92, 0.9, 0.86, 0.78)
	_icon.lit = on
	_name.visible = on


func is_selected() -> bool:
	return _icon.lit
