extends PanelContainer
## A sign on the floor: a name, one sentence and a number that goes up when it
## works.

@export var title := ""
@export var sentence := ""
@export var counts := ""

var _shown := 0
@onready var _number: Label = $Lines/Number


func _ready() -> void:
	$Lines/Title.text = title
	$Lines/Sentence.text = sentence
	show_number(0)


func show_number(value: int) -> void:
	_number.text = "%s  %d" % [counts, value]
	if value > _shown: # it lights up
		_number.modulate = Color(1.0, 0.82, 0.35)
		_number.create_tween().tween_property(_number, ^"modulate", Color.WHITE, 0.5)
	_shown = value
