extends ProgressBar
## One slim bar of the HUD with its name in it (a boss's health, your own).

@onready var _title: Label = $Title


func setup(label: String, color: Color, width := 400.0) -> void:
	custom_minimum_size.x = width
	_title.text = label
	var fill := get_theme_stylebox(&"fill").duplicate() as StyleBoxFlat
	fill.bg_color = color
	add_theme_stylebox_override(&"fill", fill)


func set_value_smoothly(now: float, full: float) -> void:
	max_value = full
	create_tween().tween_property(self, "value", now, 0.15)
