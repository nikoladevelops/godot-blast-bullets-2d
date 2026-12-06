extends Node2D
## An enemy ship of the shooters. Its scene (enemies/*.tscn) holds everything
## it is made of, set up in the inspector:
##   Sprite   the ship
##   Health   a HealthComponent (how much it takes)
##   Hurtbox  a HurtboxComponent on the enemy layer, in the group "enemy"
##   Gun      a BulletSpawner2D (or several): pattern, bullets, graze, sound
## This script only moves the ship (fly() in and out, or follow() a path),
## opens fire once it has arrived, and dies: an explosion, and every bullet it
## still has in the air turns into gems that fly to the player
## (BulletSpawner2D.convert_live_bullets_to_pickups).

signal died(enemy: Node2D)

const FX := preload("res://examples/common/fx.gd")

## Points for the kill.
@export var score := 100
## 0 small, 1 a ship, 2 a big one.
@export_range(0, 2) var explosion_size := 1
## What its bullets become when it dies (null: they fly on).
@export var gem: BulletPickupData2D

## A carrier drops a power-up when it dies (Void Runner's formations).
var carrier := false:
	set(value):
		carrier = value
		modulate = Color(1.8, 1.3, 0.6) if carrier else Color.WHITE
var _path: Path2D
var _speed := 0.0
var _progress := 0.0
@onready var health: HealthComponent = $Health
@onready var hurtbox: HurtboxComponent = $Hurtbox
@onready var sprite: AnimatedSprite2D = $Sprite


func _ready() -> void:
	health.died.connect(die)
	var player := get_tree().get_first_node_in_group(&"player") as Node2D
	for gun in guns():
		if player != null and gun is BulletSpawner2D and gun.pattern_source == BulletSpawner2D.PATTERN_FROM_HELPER_AIMED:
			gun.helper_aimed_target = gun.get_path_to(player)


## Every spawner of this enemy (bullets and lasers, at any depth).
func guns() -> Array[PatternSpawner2D]:
	var out: Array[PatternSpawner2D] = []
	for node in find_children("*", "PatternSpawner2D", true, false):
		out.append(node)
	return out


## Later stages are tougher: scales the health before the fight.
func scale_health(factor: float) -> void:
	health.reset(maxi(roundi(health.max_health * factor), 1))


## Flies in to `at`, fights for `stay_sec` seconds, then leaves the way it came.
func fly(from: Vector2, at: Vector2, stay_sec: float) -> void:
	global_position = from
	reset_physics_interpolation() # it starts here: no streak from the origin
	var t := create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	t.tween_property(self, "global_position", at, 0.9).set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_OUT)
	t.tween_callback(set_firing.bind(true))
	t.tween_interval(stay_sec)
	t.tween_callback(set_firing.bind(false))
	t.tween_property(self, "global_position", from, 1.1).set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_IN)
	t.tween_callback(queue_free) # its bullets fly on: orphaned volleys are handed to the factory


## Flies along a path and leaves at its end. A negative head start makes the
## ships of one formation follow each other.
func follow(path: Path2D, speed: float, head_start_px: float) -> void:
	_path = path
	_speed = speed
	_progress = head_start_px
	global_position = path.to_global(path.curve.sample_baked(0.0))
	reset_physics_interpolation()
	set_firing(true)


func _physics_process(delta: float) -> void:
	if _path == null:
		return
	if not is_instance_valid(_path):
		queue_free() # its path is gone with the level
		return
	_progress += _speed * delta
	global_position = _path.to_global(_path.curve.sample_baked(maxf(_progress, 0.0)))
	if _progress >= _path.curve.get_baked_length():
		queue_free()


func set_firing(on: bool) -> void:
	for gun in guns():
		gun.shooting_enabled = on


func die() -> void:
	hurtbox.disable()
	set_firing(false)
	var factory := FX.factory_of(self)
	if factory != null:
		FX.explosion(factory, global_position, explosion_size)
	var player := get_tree().get_first_node_in_group(&"player") as Node2D
	if gem != null and player != null:
		for gun in guns():
			if gun is BulletSpawner2D:
				gun.convert_live_bullets_to_pickups(gem, player)
	died.emit(self)
	queue_free()
