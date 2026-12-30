extends Node2D
## One phase of a boss. Every child is one attack: a spawner, or a node whose
## spawner children fire together (a gun and a laser). The phase fires one
## attack at a time and moves on every Attack Sec seconds.

@export var title := "PHASE"
@export var color := Color.WHITE
## The phase starts when the boss's health falls to this share (1 = the first phase).
@export_range(0.0, 1.0) var starts_below := 1.0
@export var attack_sec := 5.0
## How fast the boss strafes in this phase.
@export var sway_speed := 0.6
## The last stand: the hull pulses red.
@export var rage := false

var attack := -1
var _next_in := 0.0


func _ready() -> void:
	set_physics_process(false)
	for child in get_children():
		_set_firing(child, false)


func start() -> void:
	attack = -1
	play_attack(0)
	set_physics_process(true)


func stop() -> void:
	set_physics_process(false)
	for child in get_children():
		_set_firing(child, false)


func _physics_process(delta: float) -> void:
	_next_in -= delta
	if _next_in <= 0.00001: # a hair early, so rounding never costs a whole tick
		var late := _next_in
		play_attack(attack + 1)
		_next_in += late # what this tick went too far counts for the next attack


## Switches to one attack (the child at `index`, wrapping around).
func play_attack(index: int) -> void:
	var attacks := get_children()
	if attack >= 0:
		_set_firing(attacks[attack % attacks.size()], false)
	attack = index
	_set_firing(attacks[attack % attacks.size()], true)
	_next_in = attack_sec


## An attack is a spawner, or a node holding the spawners that fire together.
static func _set_firing(node: Node, on: bool) -> void:
	if node is PatternSpawner2D:
		node.shooting_enabled = on
	else:
		for child in node.get_children():
			if child is PatternSpawner2D:
				child.shooting_enabled = on
