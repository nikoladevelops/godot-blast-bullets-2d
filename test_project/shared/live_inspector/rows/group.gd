class_name InspectorGroup
extends VBoxContainer
## A group of rows under a header that opens and closes it.

signal toggled(open: bool)

const SUBGROUP := preload("res://shared/live_inspector/rows/subgroup_title.tscn")

var title := ""
@onready var _header: Button = $Header
@onready var _rows: VBoxContainer = $Rows


func setup(new_title: String, open: bool) -> void:
	title = new_title
	_set_open(open)


func add_row(row: Control) -> void:
	_rows.add_child(row)


func add_subgroup(text: String) -> void:
	var label: Label = SUBGROUP.instantiate()
	label.text = "  " + text
	_rows.add_child(label)


## Every row shows the value its object has now.
func refresh() -> void:
	for row in _rows.get_children():
		if row is PropertyRow:
			row.refresh()


## Shows only the rows that match (all of them when the group's own title does); the Actions header always stays.
func filter(query: String) -> void:
	var hits := 0
	for row: Control in _rows.get_children():
		if row.has_method(&"matches"):
			row.visible = query == "" or title.to_lower().contains(query) or row.matches(query)
			hits += int(row.visible)
		else:
			row.visible = query == "" # the title of a subgroup
	visible = query == "" or hits > 0 or title == "Actions"
	if query != "":
		_rows.visible = hits > 0


func _set_open(open: bool) -> void:
	_rows.visible = open
	_header.text = ("v  " if open else ">  ") + title


func _on_header_pressed() -> void:
	_set_open(not _rows.visible)
	toggled.emit(_rows.visible)
