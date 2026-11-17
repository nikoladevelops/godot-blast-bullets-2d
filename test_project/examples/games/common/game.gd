extends "res://examples/common/example.gd"
## What the three games share on top of an example: a title card (Space or a
## click starts), a pause menu (P or Esc; Esc again leaves to the launcher),
## music, a score with a saved best, and win / lose cards.
##
## A game overrides start_game() and calls win() / lose().

signal started

const UI_CLICK := preload("res://shared/kit/sounds/ui_click.tres")
const VICTORY := preload("res://shared/kit/sounds/victory.tres")
const DEFEAT := preload("res://shared/kit/sounds/defeat.tres")

@export var music: AudioStream
@export_multiline var how_to_play := ""
## Where the best score is kept (user://<save_name>.cfg). Empty = not saved.
@export var save_name := ""

var playing := false
var over := false
var score := 0
var best := 0
var _music: AudioStreamPlayer
var _card: Control
var _pause: Node


func _ready() -> void:
	super()
	hud.set_tip("") # a game explains itself on its title card
	best = _load_best()
	_music = AudioStreamPlayer.new()
	_music.stream = music
	_music.volume_db = -15.0
	_music.process_mode = Node.PROCESS_MODE_ALWAYS
	add_child(_music)
	_pause = preload("res://examples/games/common/pause.gd").new()
	_pause.game = self
	add_child(_pause)
	if player != null:
		player.can_fire = false
	_card = _make_card(title.to_upper(), how_to_play, "Space or click  start")


func _unhandled_input(event: InputEvent) -> void:
	if playing or over:
		return
	var go: bool = event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT
	go = go or (event is InputEventKey and event.pressed and not event.echo and event.physical_keycode in [KEY_SPACE, KEY_ENTER])
	if go:
		get_viewport().set_input_as_handled()
		begin()


## R restarts; Esc belongs to the pause menu (examples/games/common/pause.gd).
func _unhandled_key_input(event: InputEvent) -> void:
	if event.pressed and not event.echo and event.physical_keycode == KEY_R and not get_tree().paused:
		get_tree().reload_current_scene()


## Leaves the title card and starts the game (the tests call it directly).
func begin() -> void:
	if playing or over:
		return
	playing = true
	if is_instance_valid(_card):
		_card.queue_free()
	if music != null:
		_music.play()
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
	_music.create_tween().tween_property(_music, "volume_db", -40.0, 1.2)
	factory.play_sound(sound, Vector2.ZERO)
	hud.show_end_screen(head, "%s\nScore %d      Best %d%s" % [subtitle, score, best, "   NEW BEST!" if record else ""], color)


func _make_card(head: String, body: String, keys: String) -> Control:
	var card := ColorRect.new()
	card.color = Color(0.02, 0.03, 0.07, 0.78)
	card.set_anchors_preset(Control.PRESET_FULL_RECT)
	card.mouse_filter = Control.MOUSE_FILTER_IGNORE
	card.theme = HUD.THEME
	var box := VBoxContainer.new()
	box.set_anchors_preset(Control.PRESET_CENTER)
	box.grow_horizontal = Control.GROW_DIRECTION_BOTH
	box.grow_vertical = Control.GROW_DIRECTION_BOTH
	box.alignment = BoxContainer.ALIGNMENT_CENTER
	box.add_theme_constant_override(&"separation", 14)
	var lines := [[head, 68, Color(0.55, 1.5, 1.8)], [body, 18, Color(1, 1, 1, 0.9)], ["Best  %d" % best if save_name != "" else "", 16, Color(1.4, 1.1, 0.5)], [keys, 16, Color(1, 1, 1, 0.6)]]
	for line: Array in lines:
		if line[0] == "":
			continue
		var l := Label.new()
		l.text = line[0]
		l.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
		l.add_theme_font_size_override(&"font_size", line[1])
		l.modulate = line[2]
		box.add_child(l)
	card.add_child(box)
	hud.add_child(card)
	return card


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
