extends HurtboxComponent
## A light tank to practice on: it drives around its place, goes down with its health and
## is back a moment later. The scene holds its picture, shape and health.

const FX := preload("res://examples/common/fx.gd")
## Who aims at this group (the coil of 19_lightning) stops while it is down.
const GROUP := &"enemy"

@export var orbit := Vector2(70.0, 34.0)
@export var orbit_speed := 1.1
@export var back_after_sec := 1.4

var _home := Vector2.ZERO
var _clock := 0.0


func _ready() -> void:
	_home = position
	_clock = _home.x * 0.017 # each somewhere else on its way
	health.died.connect(_go_down)
	_move(0.0)
	reset_physics_interpolation()


func _physics_process(delta: float) -> void:
	_move(delta)


func _move(delta: float) -> void:
	_clock += delta * orbit_speed
	position = _home + Vector2(cos(_clock), sin(_clock * 1.7)) * orbit
	# it looks where it drives: the direction the position above changes in
	var way := Vector2(-sin(_clock), 1.7 * cos(_clock * 1.7)) * orbit
	($Body as Node2D).rotation = way.angle()


func _go_down() -> void:
	FX.explosion(FX.factory_of(self), global_position, 0)
	disable()
	hide()
	var back := create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	back.tween_interval(back_after_sec)
	back.tween_callback(_come_back)


func _come_back() -> void:
	health.reset(health.max_health)
	monitorable = true
	add_to_group(GROUP)
	show()
	modulate.a = 0.0
	create_tween().tween_property(self, ^"modulate:a", 1.0, 0.3)
