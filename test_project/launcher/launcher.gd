extends Node2D
## The test project's front door: the games, the feature examples and the
## test lab, one click each. Esc in any of them comes back here.
## Every card is a launcher_card.tscn under Menu (a section heading and a
## grid per section): to list a new scene, instance a card into a grid and
## set its title, line and scene in the inspector.
## The bullets behind the menu are a plain BulletSpawner2D (Backdrop/Spawner)
## that hits nothing: a rose pattern, colored from a gradient.

const WAY_BACK := preload("res://launcher/way_back.gd")

@onready var cards: Array[Node] = find_children("*", "Button", true, false)
@onready var _click: AudioStreamPlayer = $ClickSound
@onready var _hover: AudioStreamPlayer = $HoverSound


func _ready() -> void:
	get_tree().physics_interpolation = true # the backdrop bullets stay smooth above 60 Hz
	for card in cards:
		card.chosen.connect(open)
		card.button_down.connect(_click.play) # when pressed: a released card opens its scene and ends the sound
		card.mouse_entered.connect(_hover.play)
		card.focus_entered.connect(_hover.play)
	if not cards.is_empty():
		cards[0].grab_focus.call_deferred()


## Opens a scene of the list (the cards call it).
func open(scene: String) -> void:
	if not get_tree().root.has_node(^"WayBack"):
		var way_back := WAY_BACK.new()
		way_back.name = "WayBack"
		get_tree().root.add_child(way_back)
	get_tree().change_scene_to_file(scene)
