extends "res://examples/common/example.gd"
## The spawner's shape patterns, one after another (the sources that read
## the scene - Children, Self, Aimed, Path2D, Custom - have their own
## examples). Every child of Patterns is one BulletSpawner2D: click one in the
## scene tree to see its Patterns group, the same few values you would type
## for your own. Left / Right step through them, Space pauses the tour. The
## dotted preview is the spawner's own (Preview group).

const TOUR_SEC := 2.6

var index := 0
var touring := true
var _next_in := TOUR_SEC
var _next_shot := 0.0
@onready var patterns: Array[Node] = $Patterns.get_children()


func _ready() -> void:
	super()
	hud.set_hint("Left / Right  previous / next pattern      Space  pause the tour")
	show_pattern(0)


func guns() -> Array:
	return patterns


## One clock for the shots and the tour. Both keep what a tick went too far, so
## every pattern fires the same number of shots at every physics tick rate.
func _physics_process(delta: float) -> void:
	var spawner: BulletSpawner2D = patterns[index]
	_next_shot -= delta
	if _next_shot <= 0.00001: # a hair early, so rounding never costs a whole tick
		_next_shot += spawner.shoot_interval_sec
		spawner.shoot_once()
	if touring:
		_next_in -= delta
		if _next_in <= 0.00001:
			var late := _next_in
			show_pattern(index + 1)
			_next_in += late
			_next_shot += late


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if not event.pressed or event.echo:
		return
	match event.physical_keycode:
		KEY_RIGHT, KEY_D:
			show_pattern(index + 1)
		KEY_LEFT, KEY_A:
			show_pattern(index - 1)
		KEY_SPACE:
			touring = not touring


## Shows one spawner (and its preview). Only that one fires.
func show_pattern(new_index: int) -> void:
	index = posmod(new_index, patterns.size())
	_next_in = TOUR_SEC
	for i in patterns.size():
		patterns[i].visible = i == index
	var spawner: BulletSpawner2D = patterns[index]
	hud.fire_rate.show_gun(spawner)
	for i in 2: # at once, and twice: the first shape stands out
		spawner.shoot_once()
	_next_shot = spawner.shoot_interval_sec
	hud.set_counter("pattern", "%d / %d" % [index + 1, patterns.size()], spawner.name.capitalize())
