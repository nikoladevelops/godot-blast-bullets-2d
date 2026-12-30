extends HFlowContainer
## A button for every method that needs no argument.

signal changed(report: String)

const BUTTON := preload("res://shared/live_inspector/rows/action_button.tscn")

var object: Object
var _names: PackedStringArray


func setup(for_object: Object, names: PackedStringArray) -> void:
	object = for_object
	_names = names
	for method in names:
		var button: Button = BUTTON.instantiate()
		button.text = method
		button.pressed.connect(_call_method.bind(method))
		add_child(button)


func matches(query: String) -> bool:
	return ("actions " + " ".join(_names)).to_lower().contains(query)


func _call_method(method: String) -> void:
	if is_instance_valid(object):
		var result = object.call(method)
		changed.emit("%s() -> %s" % [method, str(result).substr(0, 400)])
