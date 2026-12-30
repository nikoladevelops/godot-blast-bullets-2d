@tool
extends ColorRect
## A full-screen card over a dimmed screen: a game's title card, the pause
## card and the end card ("VICTORY", "GAME OVER"). Set its lines in the
## inspector, or from code with present(). Empty lines are hidden.

const TITLE_COLOR := Color(0.949, 0.906, 0.812, 1.0)

@export var title := "TITLE":
	set(value):
		title = value
		_refresh()
@export_multiline var body := "":
	set(value):
		body = value
		_refresh()
@export var extra := "":
	set(value):
		extra = value
		_refresh()
@export var keys := "":
	set(value):
		keys = value
		_refresh()
@export var title_color := TITLE_COLOR:
	set(value):
		title_color = value
		_refresh()


func _ready() -> void:
	_refresh()


## Fills the card and shows it; `fade_sec` above 0 fades it in.
func present(new_title: String, new_body := "", new_keys := "", new_extra := "", new_title_color := TITLE_COLOR, fade_sec := 0.0) -> void:
	title = new_title
	body = new_body
	keys = new_keys
	extra = new_extra
	title_color = new_title_color
	show()
	modulate.a = 1.0
	if fade_sec > 0.0:
		modulate.a = 0.0
		create_tween().tween_property(self, "modulate:a", 1.0, fade_sec)


func _refresh() -> void:
	if not is_node_ready():
		return
	$Lines/Title.text = title
	$Lines/Title.modulate = title_color
	for line: Array in [[$Lines/Body, body], [$Lines/Extra, extra], [$Lines/Keys, keys]]:
		line[0].text = line[1]
		line[0].visible = line[1] != ""
