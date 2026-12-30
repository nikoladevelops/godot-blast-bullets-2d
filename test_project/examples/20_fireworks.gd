extends "res://examples/common/example.gd"
## Fireworks from two inspector groups. Every child of Mortars is a spawner
## that fires one bullet, the rocket; its Emitter Bullets group fires the
## spawner below it (Burst) when the fuse is up, and that one's Shape Burst
## group lets its pattern grow out of the rocket as a heart, a star or a rose.
## A click sends the next rocket to the mouse.

var _next := 0
@onready var mortars: Array[Node] = $Mortars.get_children()


func _ready() -> void:
	super()
	hud.set_hint("Click  send a rocket there      R  again")


func guns() -> Array:
	return mortars


func _process(_delta: float) -> void:
	hud.set_counter("sparks", str(factory.get_active_bullet_count()), "Sparks")


func _unhandled_input(event: InputEvent) -> void:
	var click := event as InputEventMouseButton
	if click != null and click.pressed and click.button_index == MOUSE_BUTTON_LEFT:
		send_rocket(get_global_mouse_position())


## The next mortar's rocket, aimed so that it bursts at (or on the way to) `at`.
func send_rocket(at: Vector2) -> void:
	var mortar: BulletSpawner2D = mortars[_next]
	_next = (_next + 1) % mortars.size()
	mortar.shoot_from(Transform2D(mortar.global_position.angle_to_point(at), mortar.global_position))
