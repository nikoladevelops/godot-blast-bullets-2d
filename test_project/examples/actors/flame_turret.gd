extends Node2D
## Clockwork flamethrower turret: stationary Base and turning BulletTurret2D
## share one Node2D root so visibility and modulate apply to both. Drives the
## furnace ember glow, subtle thrust shiver (physics-interpolated), and a single
## crossfaded burning loop with ignition and flame-out cues only while shooting.

const FADE_IN_SEC := 0.09
const FADE_OUT_SEC := 0.11
const LOOP_ACTIVE_DB := -11.0
const LOOP_SILENT_DB := -50.0
const HEAT_UP_RATE := 9.0
const HEAT_DOWN_RATE := 5.0
const RECOIL_PX := 2.2

## Damage dealt to a HurtboxComponent each time a flame puff hits it.
@export var damage := 1
## Target group forwarded to the inner BulletTurret2D.
@export var target_group: StringName = &"enemy":
	set(value):
		target_group = value
		if is_node_ready():
			turret.target_group = value
## Maximum acquisition range forwarded to the inner BulletTurret2D.
@export var max_range := 310.0:
	set(value):
		max_range = value
		if is_node_ready():
			turret.max_range = value
## Turn rate in degrees/sec forwarded to the inner BulletTurret2D.
@export var turn_speed_degrees := 360.0:
	set(value):
		turn_speed_degrees = value
		if is_node_ready():
			turret.turn_speed_degrees = value
## Firing cone half-angle forwarded to the inner BulletTurret2D.
@export var fire_angle_degrees := 14.0:
	set(value):
		fire_angle_degrees = value
		if is_node_ready():
			turret.fire_angle_degrees = value

var _firing := false
var _heat := 0.0
var _loop_gain := 0.0
var _shot_age := 99.0
var _clock := 0.0

@onready var turret: BulletTurret2D = $Turret
@onready var head: Sprite2D = $Turret/Head
@onready var glow: Sprite2D = $Turret/Glow
@onready var spawner: BulletSpawner2D = $Turret/Spawner
@onready var ignite_sound: AudioStreamPlayer2D = $IgniteSound
@onready var loop_sound: AudioStreamPlayer2D = $LoopSound
@onready var out_sound: AudioStreamPlayer2D = $OutSound


func _ready() -> void:
	turret.target_group = target_group
	turret.max_range = max_range
	turret.turn_speed_degrees = turn_speed_degrees
	turret.fire_angle_degrees = fire_angle_degrees
	spawner.volley_fired.connect(_on_volley_fired)
	spawner.area_entered.connect(_on_area_entered)
	_apply_visuals()


func _exit_tree() -> void:
	ignite_sound.stop()
	loop_sound.stop()
	out_sound.stop()


func _physics_process(delta: float) -> void:
	_clock += delta
	_shot_age += delta

	var hold_window := maxf(spawner.shoot_interval_sec * 2.6, 0.14)
	var may_shoot := spawner.shooting_enabled and (not turret.enabled or not turret.guns_need_target or turret.is_on_target())
	var now_firing := may_shoot and _shot_age <= hold_window
	if now_firing != _firing:
		_set_firing(now_firing)

	var target_heat := 1.0 if _firing else 0.0
	var heat_rate := HEAT_UP_RATE if _firing else HEAT_DOWN_RATE
	_heat = move_toward(_heat, target_heat, heat_rate * delta)

	_update_loop_audio(delta)
	_apply_visuals()


func _on_volley_fired(_volley: BulletVolley2D, _count: int) -> void:
	_shot_age = 0.0


func _on_area_entered(target: Object, _volley: BulletVolley2D, _bullet: int) -> void:
	if target is HurtboxComponent:
		(target as HurtboxComponent).hit(damage)


func _set_firing(active: bool) -> void:
	_firing = active
	if active:
		if out_sound.playing:
			out_sound.stop()
		if not ignite_sound.playing:
			ignite_sound.play()
		if not loop_sound.playing:
			loop_sound.volume_db = LOOP_SILENT_DB
			loop_sound.play()
	else:
		if not out_sound.playing:
			out_sound.play()


func _update_loop_audio(delta: float) -> void:
	if _firing:
		_loop_gain = move_toward(_loop_gain, 1.0, delta / FADE_IN_SEC)
	else:
		_loop_gain = move_toward(_loop_gain, 0.0, delta / FADE_OUT_SEC)

	if _loop_gain <= 0.001:
		if loop_sound.playing:
			loop_sound.stop()
	else:
		if not loop_sound.playing:
			loop_sound.play()
		loop_sound.volume_db = maxf(LOOP_SILENT_DB, LOOP_ACTIVE_DB + linear_to_db(_loop_gain))


func _apply_visuals() -> void:
	# Deep orange-red breathing ember at idle -> luminous yellow-orange when firing (no pink/white).
	var idle_alpha := 0.14 + 0.05 * sin(_clock * 4.2)
	var fire_alpha := 0.80 + 0.07 * sin(_clock * 31.0)
	var alpha := lerpf(idle_alpha, fire_alpha, _heat)
	glow.modulate = Color(
		lerpf(0.92, 1.0, _heat),
		lerpf(0.24, 0.68, _heat),
		lerpf(0.01, 0.06, _heat),
		alpha
	)

	var shiver := Vector2(
		-RECOIL_PX * _heat - 0.8 * sin(_clock * 53.0) * _heat,
		0.6 * sin(_clock * 47.0 + 1.3) * _heat
	)
	var shiver_rot := 0.010 * sin(_clock * 39.0) * _heat
	head.position = shiver
	head.rotation = shiver_rot
	glow.position = shiver
	glow.rotation = shiver_rot
