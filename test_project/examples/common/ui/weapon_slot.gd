extends PanelContainer
## One slot of the HUD's weapon bar: the weapon's key and icon, and the name of
## the one in use (of every one that has no icon).

@export var normal_style: StyleBox
@export var selected_style: StyleBox

@onready var _icon: Control = $Lines/Icon
@onready var _name: Label = $Lines/Name


func setup(index: int, weapon_name: String) -> void:
	var kind: int = _icon.Kind.keys().find(weapon_name.to_upper()) # the standard guns have a picture
	_icon.visible = kind >= 0
	_icon.kind = maxi(kind, 0)
	$Lines/Key.text = str(index + 1)
	_name.text = weapon_name.capitalize()
	set_selected(false)


func set_selected(on: bool) -> void:
	add_theme_stylebox_override(&"panel", selected_style if on else normal_style)
	modulate = Color(1.0, 1.0, 1.0, 1.0) if on else Color(0.92, 0.9, 0.86, 0.78)
	_icon.lit = on
	_name.visible = on or not _icon.visible


func is_selected() -> bool:
	return _icon.lit
