@tool
extends Button
## One card of the launcher: a title, one line about it and the scene it
## opens. Add a card by instancing launcher_card.tscn into a section's grid
## and filling these three fields. A card whose scene is missing hides.

signal chosen(scene: String)

@export var title := "Title":
	set(value):
		title = value
		_refresh()
@export_multiline var about := "":
	set(value):
		about = value
		_refresh()
@export_file("*.tscn") var scene := ""
## A big card (the games).
@export var big := false:
	set(value):
		big = value
		_refresh()


func _ready() -> void:
	_refresh()
	if Engine.is_editor_hint():
		return
	visible = ResourceLoader.exists(scene)
	pressed.connect(func() -> void: chosen.emit(scene))


func _refresh() -> void:
	if not is_node_ready():
		return
	custom_minimum_size = Vector2(340, 92 if big else 64)
	%Title.text = title
	%Title.add_theme_font_size_override(&"font_size", 24 if big else 17)
	%Title.modulate = Color(1.3, 1.3, 1.3) if big else Color.WHITE
	%About.text = about
