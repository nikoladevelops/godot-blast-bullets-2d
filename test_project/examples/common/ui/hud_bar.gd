extends PanelContainer
## One labelled bar of the HUD (a boss's health, the core's integrity).

@onready var _title: Label = $Lines/Title
@onready var _bar: ProgressBar = $Lines/Bar


func setup(label: String, color: Color, width := 440.0) -> void:
	_bar.custom_minimum_size.x = width
	_title.text = label
	_title.modulate = Color(0.949, 0.906, 0.812, 1.0)
	var fill := _bar.get_theme_stylebox(&"fill").duplicate() as StyleBoxFlat
	fill.bg_color = Color(minf(color.r, 1.0), minf(color.g, 1.0), minf(color.b, 1.0), 1.0)
	_bar.add_theme_stylebox_override(&"fill", fill)


func set_value(value: float, max_value: float) -> void:
	_bar.max_value = max_value
	_bar.create_tween().tween_property(_bar, "value", value, 0.15)
