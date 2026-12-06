extends VBoxContainer
## One labelled bar of the HUD (a boss's health, the core's integrity).

@onready var _title: Label = $Title
@onready var _bar: ProgressBar = $Bar


func setup(label: String, color: Color) -> void:
	_title.text = label
	_title.modulate = Color(color.r * 1.4, color.g * 1.4, color.b * 1.4)
	var fill := _bar.get_theme_stylebox(&"fill").duplicate() as StyleBoxFlat
	fill.bg_color = Color(color.r * 1.5, color.g * 1.5, color.b * 1.5) # above 1: it glows
	_bar.add_theme_stylebox_override(&"fill", fill)


func set_value(value: float, max_value: float) -> void:
	_bar.max_value = max_value
	_bar.create_tween().tween_property(_bar, "value", value, 0.15)
