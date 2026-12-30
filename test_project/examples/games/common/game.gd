extends "res://examples/common/example.gd"
## What the three games share on top of an example: a title card (Space or a
## click starts), a pause menu (P or Esc; Esc again leaves to the launcher),
## music, a score with a saved best, and win / lose cards.
##
## The game's scene holds those pieces as nodes: Music (an AudioStreamPlayer),
## HUD/TitleCard (examples/common/ui/card.tscn) and PauseMenu
## (examples/games/common/ui/pause_menu.tscn). A game script overrides
## start_game() and calls win() / lose().

signal started

const UI_CLICK := preload("res://shared/kit/sounds/ui_click.tres")
const VICTORY := preload("res://shared/kit/sounds/victory.tres")
const DEFEAT := preload("res://shared/kit/sounds/defeat.tres")

## Where the best score is kept (user://<save_name>.cfg). Empty = not saved.
@export var save_name := ""
## The keys shown top right (empty: the examples' default).
@export var controls := ""

var playing := false
var over := false
var score := 0
var best := 0
@onready var music: AudioStreamPlayer = $Music
@onready var title_card: Control = $HUD/TitleCard
@onready var pause_menu: CanvasLayer = $PauseMenu


func _ready() -> void:
	super()
	hud.set_tip("") # a game explains itself on its title card
	if controls != "":
		hud.set_hint(controls)
	best = _load_best()
	title_card.extra = "Best  %d" % best if save_name != "" else ""
	if player != null:
		player.can_fire = false


## A game sets the pace of its guns itself.
func guns() -> Array:
	return []


func _unhandled_input(event: InputEvent) -> void:
	if playing or over:
		return
	var go: bool = event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT
	go = go or (event is InputEventKey and event.pressed and not event.echo and event.physical_keycode in [KEY_SPACE, KEY_ENTER])
	if go:
		get_viewport().set_input_as_handled()
		begin()


## R restarts; Esc and P belong to the pause menu.
func _unhandled_key_input(event: InputEvent) -> void:
	if event.pressed and not event.echo and event.physical_keycode == KEY_R and not get_tree().paused:
		get_tree().reload_current_scene()


## Leaves the title card and starts the game (the tests call it directly).
func begin() -> void:
	if playing or over:
		return
	playing = true
	title_card.hide()
	music.play()
	if player != null:
		player.can_fire = true
	factory.play_sound(UI_CLICK, Vector2.ZERO)
	start_game()
	started.emit()


## Override: the first wave, the first enemies.
func start_game() -> void:
	pass


func add_score(points: int) -> void:
	score += points
	hud.set_counter("score", "Score", score)


func win(subtitle: String) -> void:
	_finish("VICTORY", subtitle, Color(0.4, 1.0, 0.7), VICTORY)


func lose(subtitle: String) -> void:
	_finish("GAME OVER", subtitle, Color(1.0, 0.35, 0.4), DEFEAT)


func _finish(head: String, subtitle: String, color: Color, sound: BulletSoundData2D) -> void:
	if over:
		return
	over = true
	playing = false
	if player != null:
		player.can_fire = false
	var record := score > best
	if record:
		best = score
		_save_best()
	music.create_tween().tween_property(music, "volume_db", -40.0, 1.2)
	factory.play_sound(sound, Vector2.ZERO)
	hud.show_end_screen(head, "%s\nScore %d      Best %d%s" % [subtitle, score, best, "   NEW BEST!" if record else ""], color)


func _load_best() -> int:
	if save_name == "":
		return 0
	var file := ConfigFile.new()
	return int(file.get_value("score", "best", 0)) if file.load("user://%s.cfg" % save_name) == OK else 0


func _save_best() -> void:
	if save_name == "":
		return
	var file := ConfigFile.new()
	file.set_value("score", "best", best)
	file.save("user://%s.cfg" % save_name)
