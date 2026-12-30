class_name LiveInspector
extends CanvasLayer
## A runtime inspector for the plugin: every inspector property of the factory, the spawners,
## their spawn / laser data and any nested Resource, edited live while the game runs.
## The rows come from get_property_list(), so new plugin properties show up without
## touching this script. F2 (or the button) shows and hides it.
##
## The window is live_inspector.tscn, every kind of row a scene in rows/; a row reads and
## writes its property by itself. This script picks the object and fills the list.

const GROUP := preload("res://shared/live_inspector/rows/group.tscn")
const ACTION_LIST := preload("res://shared/live_inspector/rows/action_list.tscn")

## Targets listed in the picker: [label, Callable returning the Object (or null)].
## Every BulletFactory2D and spawner of the running scene is found on its own (Rescan);
## add_target() adds anything else (a script's BulletVolleyData2D, say).
var targets: Array = []
var _manual_targets: Array = []

var _stack: Array[Object] = [] # navigation: the target, then opened sub-resources
var _stack_names: PackedStringArray = []
var _groups: Dictionary[String, InspectorGroup] = {}
var _open_groups: Dictionary[String, bool] = {} # remembered per class: "Class/Group"
var _signature := ""

@onready var _panel: PanelContainer = %Panel
@onready var _picker: OptionButton = %Picker
@onready var _crumbs: Label = %Crumbs
@onready var _back: Button = %Back
@onready var _search: LineEdit = %Search
@onready var _list: VBoxContainer = %List
@onready var _status: Label = %Status


func _unhandled_key_input(event: InputEvent) -> void:
	var key := event as InputEventKey
	if key and key.pressed and not key.echo and key.keycode == KEY_F2:
		_on_toggle_pressed()
		get_viewport().set_input_as_handled()


func _on_toggle_pressed() -> void:
	_panel.visible = not _panel.visible
	if _panel.visible and _stack.is_empty():
		_on_rescan_pressed()


# ------------------------------------------------------------------ what can be picked
## Adds a target to the picker. getter returns the Object to edit (it may change over time).
func add_target(label: String, getter: Callable) -> void:
	_manual_targets.append([label, getter])
	_discover()


## Lists the plugin nodes of the running scene (and the newest live volley / laser).
func _discover() -> void:
	var keep := _picker.get_item_text(_picker.selected) if _picker and _picker.selected >= 0 else ""
	targets.clear()
	var found: Array[Node] = []
	if is_inside_tree():
		_collect(get_tree().root, found)
	for node in found:
		var id := node.get_instance_id()
		targets.append(["%s  (%s)" % [node.name, node.get_class()], func() -> Object: return instance_from_id(id)])
	for node in found:
		if node is BulletFactory2D:
			targets.append(["Newest live volley", _newest_volley.bind(node.get_instance_id())])
			break
	targets.append_array(_manual_targets)
	if _picker == null:
		return
	_picker.clear()
	for i in targets.size():
		_picker.add_item(targets[i][0])
		if targets[i][0] == keep:
			_picker.select(i)


func _collect(node: Node, out: Array[Node]) -> void:
	if node is BulletFactory2D or node is PatternSpawner2D:
		out.append(node)
	if node is BulletFactory2D:
		return # its children are the plugin's own (volleys, containers)
	for child in node.get_children():
		_collect(child, out)


func _newest_volley(factory_id: int) -> Object:
	var factory := instance_from_id(factory_id) as BulletFactory2D
	var volleys: Array = factory.get_active_volleys() if factory else []
	return volleys.back() if not volleys.is_empty() else null


func _on_rescan_pressed() -> void:
	_discover()
	_open_target(maxi(_picker.selected, 0))


# ------------------------------------------------------------------ navigation
func _current() -> Object:
	if _stack.is_empty():
		return null
	var obj = _stack.back() # untyped: a typed read of a freed object (a dead boss's spawner) is a script error
	return obj if is_instance_valid(obj) else null


func _open_target(index: int) -> void:
	_stack.clear()
	_stack_names.clear()
	if index < 0 or index >= targets.size():
		return
	var obj = targets[index][1].call()
	if obj is Object and is_instance_valid(obj):
		_stack.append(obj)
		_stack_names.append(targets[index][0])
	_rebuild()


func _open_child(obj: Object, label: String) -> void:
	_stack.append(obj)
	_stack_names.append(label)
	_search.text = ""
	_rebuild()


func _go_back() -> void:
	if _stack.size() > 1:
		_stack.pop_back()
		_stack_names.resize(_stack_names.size() - 1)
		_rebuild()


# ------------------------------------------------------------------ the list
## The Refresh timer: four times a second.
func _on_refresh_timeout() -> void:
	if not _panel.visible:
		return
	var obj := _current()
	if obj == null:
		var picked := _picker.selected
		if picked >= 0 and picked < targets.size() and targets[picked][1].call() is Object:
			_open_target(picked) # the target exists now (spawned, or the scene finished loading)
	elif InspectorProperties.signature(obj) != _signature:
		_rebuild() # a gating property changed what the inspector shows
	else:
		for group: InspectorGroup in _groups.values():
			group.refresh()


func _rebuild() -> void:
	for group in _list.get_children():
		_list.remove_child(group)
		group.queue_free()
	_groups.clear()
	var obj := _current()
	_back.disabled = _stack.size() <= 1
	_crumbs.text = " / ".join(_stack_names)
	if obj == null:
		_signature = ""
		_status.text = "Nothing to inspect here (not in this scene yet)."
		return
	_signature = InspectorProperties.signature(obj)
	var subgroup := ""
	for property in InspectorProperties.editable(obj):
		var group := _group(obj, property.group)
		if property.subgroup != subgroup:
			subgroup = property.subgroup
			if subgroup != "":
				group.add_subgroup(subgroup)
		var scene := InspectorRowScenes.scene_for(property)
		if scene != null:
			var row: PropertyRow = scene.instantiate()
			group.add_row(row)
			row.setup(obj, property)
			row.changed.connect(_status.set_text)
			row.open_requested.connect(_open_child)
	var methods := InspectorProperties.actions(obj)
	if not methods.is_empty():
		var actions := ACTION_LIST.instantiate()
		_group(obj, "Actions").add_row(actions)
		actions.setup(obj, methods)
		actions.changed.connect(_status.set_text)
	_on_search_text_changed(_search.text)


func _group(obj: Object, title: String) -> InspectorGroup:
	if not _groups.has(title):
		var key := obj.get_class() + "/" + title
		var group: InspectorGroup = GROUP.instantiate()
		_list.add_child(group)
		group.setup(title, _open_groups.get(key, _groups.is_empty())) # the first group starts open
		group.toggled.connect(func(open: bool) -> void: _open_groups[key] = open)
		_groups[title] = group
	return _groups[title]


func _on_search_text_changed(text: String) -> void:
	for group: InspectorGroup in _groups.values():
		group.filter(text.strip_edges().to_lower())
