extends Label
## One counter of the HUD ("Score  120"). It pops when its value changes.


func show_value(label: String, value: Variant) -> void:
	var new_text := "%s  %s" % [label, value]
	if text != new_text and text != "":
		pivot_offset = Vector2(0, size.y / 2.0)
		scale = Vector2(1.18, 1.18)
		create_tween().tween_property(self, "scale", Vector2.ONE, 0.15)
	text = new_text
