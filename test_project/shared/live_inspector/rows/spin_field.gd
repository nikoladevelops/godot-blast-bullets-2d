class_name SpinField
extends SpinBox
## A number field with the limits, the step and the unit of a property.


func configure(property: Dictionary, whole_numbers: bool) -> void:
	step = 1.0 if whole_numbers else 0.001
	min_value = -1e9 if whole_numbers else -1e6
	max_value = 1e9 if whole_numbers else 1e6
	if property.hint != PROPERTY_HINT_RANGE:
		return
	var parts := (property.hint_string as String).split(",")
	if parts.size() >= 2 and parts[0].is_valid_float() and parts[1].is_valid_float():
		min_value = float(parts[0])
		max_value = float(parts[1])
		allow_lesser = "or_less" in parts or "or_lesser" in parts
		allow_greater = "or_greater" in parts
	if parts.size() >= 3 and parts[2].is_valid_float() and float(parts[2]) > 0.0:
		step = float(parts[2])
	for part in parts:
		if part.begins_with("suffix:"):
			suffix = part.trim_prefix("suffix:")


## The user is writing in it: a refresh must not replace the text.
func is_typing() -> bool:
	return get_line_edit().has_focus()
