extends PropertyRow
## A Resource: the button opens it, or makes a new one where there is none; x takes it away.

@onready var _open: Button = $Buttons/Open


func _show_value(value: Variant) -> void:
	if value is Object and is_instance_valid(value):
		var path: String = value.resource_path if value is Resource else ""
		_open.text = "%s  >" % (path.get_file() if path != "" and not path.contains("::") else value.get_class())
	else:
		_open.text = "+ New " + _new_class() if _new_class() != "" else "(null)"


## The class a new Resource gets, "" when the property leaves a choice or the class is abstract.
func _new_class() -> String:
	var cls: String = property.hint_string if property.hint == PROPERTY_HINT_RESOURCE_TYPE else ""
	return cls if cls != "" and not cls.contains(",") and ClassDB.can_instantiate(cls) else ""


func _on_open_pressed() -> void:
	if not is_instance_valid(object):
		return
	var value = object.get(property.name)
	if value is Object and is_instance_valid(value):
		request_open(value, "%s (%s)" % [property.name, value.get_class()])
	elif _new_class() != "":
		write(ClassDB.instantiate(_new_class()))
		changed.emit("%s = new %s" % [property.name, _new_class()])
