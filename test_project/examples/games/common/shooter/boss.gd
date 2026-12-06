extends "res://examples/games/common/shooter/enemy.gd"
## A boss: an enemy with phases. Open a boss scene (starfall/bosses/*.tscn)
## to see how it fights: every child of Phases is a BossPhase, and every child
## of a phase is one attack, a spawner set up in the inspector (or a node
## holding spawners that fire together, a gun and a laser). The phase cycles
## through its attacks; the next phase starts when the health falls to its
## Starts Below share. Emitter bullets fire spawners kept under Templates.

signal phase_started(phase: Node)

## The name on the health bar.
@export var boss_name := "BOSS"
@export var bar_color := Color(1.0, 0.3, 0.6)
## How far it strafes left and right of where it stops.
@export var sway_px := 240.0

var phase: Node
var arrived := false
var _home := Vector2.ZERO
var _clock := 0.0
@onready var phases: Array[Node] = $Phases.get_children()


func _ready() -> void:
	super()
	hurtbox.monitorable = false # it cannot be hurt while it flies in
	health.changed.connect(_on_health_changed)


## Flies in from `from` to `at`, then opens with its first phase. A boss
## stays until it is beaten (`_stay_sec` is not used).
func fly(from: Vector2, at: Vector2, _stay_sec: float) -> void:
	_home = at
	global_position = from
	reset_physics_interpolation() # it starts here: no streak from the origin
	var t := create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	t.tween_property(self, "global_position", at, 1.4).set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_OUT)
	t.tween_callback(func() -> void:
		arrived = true
		hurtbox.monitorable = true
		_start_phase(phases[0]))


## Physics step: with physics interpolation on, Godot smooths what moves here.
func _physics_process(delta: float) -> void:
	if not arrived or not health.is_alive():
		return
	_clock += delta
	global_position = _home + Vector2(sin(_clock * phase.sway_speed) * sway_px, sin(_clock * 1.3) * 10.0)
	if phase.rage: # the last stand: the hull pulses
		sprite.self_modulate = Color.WHITE.lerp(Color(2.2, 0.5, 0.5), 0.5 + 0.5 * sin(_clock * 11.0))


func _on_health_changed(health_now: int, max_health: int) -> void:
	var index := phases.find(phase)
	if health_now > 0 and index + 1 < phases.size() and float(health_now) / max_health <= phases[index + 1].starts_below:
		_start_phase(phases[index + 1])


func _start_phase(next: Node) -> void:
	if phase != null:
		phase.stop()
	phase = next
	sprite.self_modulate = Color.WHITE
	phase_started.emit(phase)
	phase.start()


func die() -> void:
	if phase != null:
		phase.stop()
	for gun in guns():
		if gun is LaserSpawner2D:
			gun.end_live_lasers(true)
	hurtbox.disable()
	var factory := FX.factory_of(self)
	if factory != null:
		FX.boss_death(factory, global_position, 80.0)
	died.emit(self)
	hide()
	queue_free()
