extends PropertyRow
## An array: how many items, one line per item. Arrays of a Resource class can grow and shrink.

const ITEM := preload("res://shared/live_inspector/rows/array_item.tscn")
const VALUE := preload("res://shared/live_inspector/rows/array_value.tscn")
## Plain values are listed up to this many.
const MAX_VALUES := 8

var _item_class := "" # "24/17:ClassName" in the hint
var _shown := -1 # which items the lines stand for
@onready var _count: Label = $Lines/Head/Count
@onready var _add: Button = $Lines/Head/Add
@onready var _items: VBoxContainer = $Lines/Items


func _prepare() -> void:
	var hint: String = property.hint_string
	if hint.contains(":") and hint.begins_with("%d/" % TYPE_OBJECT):
		_item_class = hint.get_slice(":", 1)
	_add.visible = _item_class != "" and ClassDB.can_instantiate(_item_class)
	_add.text = "+ " + _item_class


func _show_value(value: Variant) -> void:
	var array: Array = value if value is Array else []
	var fingerprint := array.size()
	for item in array:
		fingerprint = fingerprint * 31 + (item.get_instance_id() if item is Object else 0)
	if fingerprint != _shown:
		_shown = fingerprint
		_list(array)


func _list(array: Array) -> void:
	for line in _items.get_children():
		_items.remove_child(line)
		line.queue_free()
	_count.text = "%d item%s" % [array.size(), "" if array.size() == 1 else "s"]
	for i in array.size():
		var item = array[i]
		if item is Object and is_instance_valid(item):
			var line := ITEM.instantiate()
			_items.add_child(line)
			line.setup(i, item)
			line.open_pressed.connect(request_open.bind(item, "%s[%d]" % [property.name, i]))
			line.remove_pressed.connect(_remove.bind(i))
		elif array.size() <= MAX_VALUES:
			var text: Label = VALUE.instantiate()
			text.text = "[%d] %s" % [i, str(item)]
			_items.add_child(text)
	_items.visible = _items.get_child_count() > 0


func _remove(index: int) -> void:
	if not is_instance_valid(object):
		return
	var array: Array = object.get(property.name)
	if index < array.size():
		array.remove_at(index)
		write(array)


func _on_add_pressed() -> void:
	if not is_instance_valid(object):
		return
	var array: Array = object.get(property.name)
	array.append(ClassDB.instantiate(_item_class))
	write(array)
