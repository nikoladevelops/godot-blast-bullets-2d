extends Node2D
## An enemy ship of the shooters, built from one entry of TYPES: a sprite, a
## hurtbox (an Area2D on the enemy layer, in the group "enemy") and a Gun (a
## BulletSpawner2D set up from the entry's Dictionary).
## When it dies, every bullet it still has in the air turns into gems that fly
## to the player: BulletSpawner2D.convert_live_bullets_to_pickups.

signal died(enemy: Node2D)

const Arsenal := preload("res://examples/games/common/arsenal.gd")
const Juice := preload("res://examples/common/juice.gd")
const FAN_DOWN := PI / 2
const RING := BulletSpawner2D.PATTERN_FROM_HELPER_RING
const FAN := BulletSpawner2D.PATTERN_FROM_HELPER_FAN
const AIMED := BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
## frames, sprite scale, hurtbox radius, health, score, the bullets (sprite, speed, data properties) and the gun.
static var TYPES := {
	"drone": {"frames": "enemy_drone", "scale": 0.22, "radius": 20.0, "hp": 6, "score": 100,
		"bullets": ["orb_amber", 190.0, {}],
		"gun": {"pattern_source": AIMED, "helper_bullets_amount": 3, "helper_aimed_spread": 0.5, "shoot_interval_sec": 1.3, "shoot_initial_delay_sec": 0.6}},
	"fighter": {"frames": "enemy_fighter", "scale": 0.26, "radius": 24.0, "hp": 14, "score": 250,
		"bullets": ["shard_magenta", 170.0, {"texture_size": Vector2(42, 42)}],
		"gun": {"pattern_source": RING, "helper_bullets_amount": 12, "helper_ring_radius": 24.0, "shoot_interval_sec": 1.1, "shoot_initial_delay_sec": 0.7,
			"spin_enabled": true, "spin_speed_deg_per_sec": 40.0}},
	"bomber": {"frames": "enemy_bomber", "scale": 0.30, "radius": 30.0, "hp": 30, "score": 500,
		"bullets": ["big_violet", 110.0, {"texture_size": Vector2(70, 70), "radius": 12.0, "max_life_time": 2.6}],
		"gun": {"pattern_source": FAN, "helper_bullets_amount": 3, "helper_fan_spread": 0.9, "helper_fan_direction_angle": FAN_DOWN, "shoot_interval_sec": 2.0,
			"shoot_initial_delay_sec": 0.8, "split_enabled": true},
		"split": ["rice_violet", 180.0, 8]},
	"lancer": {"frames": "enemy_lancer", "scale": 0.26, "radius": 22.0, "hp": 12, "score": 300,
		"bullets": ["needle_red", 420.0, {"radius": 4.0, "max_life_time": 3.0}],
		"gun": {"pattern_source": AIMED, "helper_bullets_amount": 1, "shoot_interval_sec": 1.6, "shoot_initial_delay_sec": 0.5, "burst_enabled": true,
			"burst_count": 5, "burst_interval_sec": 0.07, "telegraph_enabled": true, "telegraph_sec": 0.5}},
}

var type := ""
var health := 1
var score_value := 0
var gun: BulletSpawner2D
var hurtbox: Area2D
var _sprite: AnimatedSprite2D
var _curve: Curve2D
var _speed := 0.0
var _progress := 0.0
## A carrier drops a power-up when it dies (Void Runner).
var carrier := false


## Builds an enemy of a type (add it to the scene, then send it with fly()).
static func create(enemy_type: String, health_scale := 1.0) -> Node2D:
	var enemy: Node2D = load("res://examples/games/common/enemy.gd").new()
	enemy._build(enemy_type, health_scale)
	return enemy


func _build(enemy_type: String, health_scale: float) -> void:
	type = enemy_type
	var t: Dictionary = TYPES[type]
	health = maxi(roundi(t.hp * health_scale), 1)
	score_value = t.score
	_sprite = AnimatedSprite2D.new()
	_sprite.sprite_frames = Arsenal.frames(t.frames)
	_sprite.scale = Vector2(t.scale, t.scale)
	_sprite.play(&"default")
	add_child(_sprite)
	hurtbox = Area2D.new()
	hurtbox.name = "Hurtbox"
	hurtbox.collision_layer = 4
	hurtbox.collision_mask = 0
	hurtbox.add_to_group(&"enemy") # the player's homing weapon hunts this group
	var shape := CollisionShape2D.new()
	var circle := CircleShape2D.new()
	circle.radius = t.radius
	shape.shape = circle
	hurtbox.add_child(shape)
	add_child(hurtbox)
	gun = BulletSpawner2D.new()
	gun.name = "Gun"
	gun.shooting_enabled = false # it opens fire when it has arrived
	gun.spawn_data = Arsenal.bullets(t.bullets[0], t.bullets[1], t.bullets[2])
	gun.sound_enabled = true
	gun.sound_effects = [Arsenal.ENEMY_SHOT] as Array[BulletSoundData2D]
	Arsenal.configure(gun, t.gun)
	if t.has("split"): # the bomber's shells burst into a ring when their life ends
		var stage := BulletSplitStage2D.new()
		stage.split_on_hit = false
		stage.split_on_lifetime_over = true
		stage.count = t.split[2]
		stage.direction_mode = BulletSplitStage2D.DIRECTION_RING
		stage.speed_mode = BulletSplitStage2D.SPEED_FROM_SPAWN_DATA
		stage.child_data = Arsenal.bullets(t.split[0], t.split[1])
		var split := BulletSplitData2D.new()
		split.stages = [stage] as Array[BulletSplitStage2D]
		gun.split_data = split
	add_child(gun)


func _ready() -> void:
	var player := get_tree().get_first_node_in_group(&"player") as Node2D
	if player != null and gun.pattern_source == AIMED:
		gun.helper_aimed_target = gun.get_path_to(player)


## Flies in to `at`, fights for `stay` seconds, then leaves the way it came.
func fly(from: Vector2, at: Vector2, stay: float) -> void:
	global_position = from
	reset_physics_interpolation() # it starts here: no streak from the origin
	var t := create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	t.tween_property(self, "global_position", at, 0.9).set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_OUT)
	t.tween_callback(func() -> void: gun.shooting_enabled = true)
	t.tween_interval(stay)
	t.tween_callback(func() -> void: gun.shooting_enabled = false)
	t.tween_property(self, "global_position", from, 1.1).set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_IN)
	t.tween_callback(queue_free) # its bullets fly on: orphaned volleys are handed to the factory


## Flies along a curve (a formation's path) and leaves at its end. A negative
## head start makes ships of one formation follow each other.
func follow(curve: Curve2D, speed: float, head_start_px: float) -> void:
	_curve = curve
	_speed = speed
	_progress = head_start_px
	global_position = curve.sample_baked(0.0)
	reset_physics_interpolation()
	gun.shooting_enabled = true


func _physics_process(delta: float) -> void:
	if _curve == null:
		return
	_progress += _speed * delta
	global_position = _curve.sample_baked(maxf(_progress, 0.0))
	if _progress >= _curve.get_baked_length():
		queue_free()


func take_damage(amount: int) -> void:
	if health <= 0:
		return
	health -= amount
	Juice.flash(_sprite, Color(3, 3, 3), 0.08)
	if health <= 0:
		hurtbox.remove_from_group(&"enemy")
		hurtbox.set_deferred(&"monitorable", false)
		died.emit(self)
		queue_free()
