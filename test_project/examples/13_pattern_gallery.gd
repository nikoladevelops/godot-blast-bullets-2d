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
@onready var patterns: Array[Node] = $Patterns.get_children()


func _ready() -> void:
	super()
	hud.set_hint("Left / Right  previous / next pattern      Space  pause the tour")
	show_pattern(0)


func guns() -> Array:
	return patterns


func _process(delta: float) -> void:
	if touring:
		_next_in -= delta
		if _next_in <= 0.0:
			show_pattern(index + 1)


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


## Shows one spawner (and its preview) and lets only that one fire.
func show_pattern(new_index: int) -> void:
	index = posmod(new_index, patterns.size())
	_next_in = TOUR_SEC
	for i in patterns.size():
		patterns[i].visible = i == index
		patterns[i].shooting_enabled = i == index
	var spawner: BulletSpawner2D = patterns[index]
	hud.fire_rate.show_gun(spawner)
	spawner.shoot_once() # show it at once, then the spawner's own interval repeats it
	hud.set_counter("pattern", "%d / %d" % [index + 1, patterns.size()], spawner.name.capitalize())
