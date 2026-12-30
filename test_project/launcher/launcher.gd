extends Node2D
## The test project's front door: the games, the feature examples and the
## test lab, one click each. Esc in any of them comes back here.
## Every card is a launcher_card.tscn under Menu (a section heading and a
## grid per section): to list a new scene, instance a card into a grid and
## set its title, line and scene in the inspector.
## The bullets behind the menu are a plain BulletSpawner2D (Backdrop/Spawner)
## that hits nothing: a rose pattern, colored from a gradient.

const CLICK := preload("res://shared/sound/game/ui_click.wav")
const HOVER := preload("res://shared/sound/game/ui_hover.wav")
const WAY_BACK := preload("res://launcher/way_back.gd")

@onready var cards: Array[Node] = find_children("*", "Button", true, false)
@onready var _sound: AudioStreamPlayer = $UISound


func _ready() -> void:
	get_tree().physics_interpolation = true # the backdrop bullets stay smooth above 60 Hz
	for card in cards:
		card.chosen.connect(open)
		card.mouse_entered.connect(_play.bind(HOVER))
		card.focus_entered.connect(_play.bind(HOVER))
	if not cards.is_empty():
		cards[0].grab_focus.call_deferred()


## Opens a scene of the list (the cards call it).
func open(scene: String) -> void:
	_play(CLICK)
	if not get_tree().root.has_node(^"WayBack"):
		var way_back := WAY_BACK.new()
		way_back.name = "WayBack"
		get_tree().root.add_child(way_back)
	get_tree().change_scene_to_file(scene)


func _play(stream: AudioStream) -> void:
	_sound.stream = stream
	_sound.play()
