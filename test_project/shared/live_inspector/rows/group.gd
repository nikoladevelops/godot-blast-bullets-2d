class_name InspectorGroup
extends VBoxContainer
## A group of rows under a header that opens and closes it.

signal toggled(open: bool)

const SUBGROUP := preload("res://shared/live_inspector/rows/subgroup_title.tscn")

var title := ""
var _is_open := false # what the user chose; a search only shows its hits
@onready var _header: Button = $Header
@onready var _rows: VBoxContainer = $Rows


func setup(new_title: String, open: bool) -> void:
	title = new_title
	_is_open = open
	_show_rows(open)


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
	_show_rows(_is_open if query == "" else hits > 0)


func _show_rows(open: bool) -> void:
	_rows.visible = open
	_header.text = ("v  " if open else ">  ") + title


func _on_header_pressed() -> void:
	_is_open = not _rows.visible
	_show_rows(_is_open)
	toggled.emit(_is_open)
