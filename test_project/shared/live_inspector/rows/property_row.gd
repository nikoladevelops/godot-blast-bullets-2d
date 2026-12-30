class_name PropertyRow
extends HBoxContainer
## One property: its name on the left, its editor on the right. Every kind of row is a scene
## that inherits property_row.tscn, adds the editor and says how a value gets into it (_show_value).
##
## A setter that refuses a value keeps the old one (the plugin's contract): the row then flashes red.

## Something was written; the text says what, for the status line.
signal changed(report: String)
## The user wants to see the Resource behind this row.
signal open_requested(resource: Object, label: String)

var object: Object
var property: Dictionary

var _is_set_up := false
@onready var _name: Label = $Name


## Call it once the row is in the tree.
func setup(for_object: Object, for_property: Dictionary) -> void:
	object = for_object
	property = for_property
	var shown: String = property.name
	var prefix: String = property.prefix
	if prefix != "" and shown.begins_with(prefix) and shown.length() > prefix.length():
		shown = shown.substr(prefix.length())
	_name.text = shown.capitalize()
	_name.tooltip_text = "%s\n%s" % [property.name, type_string(property.type)]
	_prepare()
	_is_set_up = true
	refresh()


## Shows the value the object has now.
func refresh() -> void:
	if is_instance_valid(object):
		_show_value(object.get(property.name))


## Gives the object the value of the editor. Nothing happens while the editor is being set up.
func write(value: Variant) -> void:
	if not _is_set_up or not is_instance_valid(object):
		return
	var before = object.get(property.name)
	object.set(property.name, value)
	var after = object.get(property.name)
	if _same(after, value):
		changed.emit("%s = %s" % [property.name, _short(after)])
	else:
		changed.emit("%s refused %s: kept %s (the reason is in the Output)" % [property.name, _short(value), _short(before)])
		_flash()
	refresh()


## Asks the inspector to show a Resource instead of this object.
func request_open(resource: Object, label: String) -> void:
	open_requested.emit(resource, label)


func matches(query: String) -> bool:
	return (property.name as String).to_lower().contains(query)


## Sets up the editor from `property` (range, choices, class).
func _prepare() -> void:
	pass


func _show_value(_value: Variant) -> void:
	pass


func _same(a: Variant, b: Variant) -> bool:
	if typeof(a) == TYPE_FLOAT and typeof(b) in [TYPE_FLOAT, TYPE_INT]:
		return is_equal_approx(a, float(b))
	if typeof(a) == TYPE_VECTOR2 and typeof(b) == TYPE_VECTOR2:
		return a.is_equal_approx(b)
	if typeof(a) == TYPE_ARRAY or typeof(b) == TYPE_ARRAY:
		return true # arrays are written whole; their size is shown
	return a == b


func _short(value: Variant) -> String:
	var text := str(value)
	return text.substr(0, 48) + ("..." if text.length() > 48 else "")


func _flash() -> void:
	modulate = Color(1.0, 0.45, 0.45)
	create_tween().tween_property(self, "modulate", Color.WHITE, 0.8)
