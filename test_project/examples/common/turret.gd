extends Node2D
## An enemy turret: the gun and the Spawner child turn toward the player (so
## aimed fans really aim), shots flash it, and with `health` above 0 it can be
## destroyed. Add a BulletSpawner2D or LaserSpawner2D child named "Spawner".

signal destroyed

const FX := preload("res://examples/common/fx.gd")
const Juice := preload("res://examples/common/juice.gd")
## The gun art points right (+x, Godot's forward); a fan pattern points down
## (+y) in the spawner's own space. Both turn to the same global aim.
const FAN_FORWARD := PI / 2

@export var turn_speed_degrees := 220.0
## Off: the turret keeps pointing where the scene put it (spinning patterns).
@export var track_player := true
## 0 = indestructible.
@export var health := 0

var _aim := PI / 2 # down the screen
@onready var _gun: Sprite2D = $Gun
@onready var _spawner: Node2D = get_node_or_null("Spawner")
var _cached_factory: BulletFactory2D


func _ready() -> void:
	add_to_group(&"enemy") # the player's homing weapon hunts this group
	_cached_factory = FX.factory_of(self) # found once: wherever it sits in the scene
	if _cached_factory != null:
		_cached_factory.area_entered.connect(_on_bullet_hit)


func _physics_process(delta: float) -> void:
	if not track_player:
		return
	var player := get_tree().get_first_node_in_group(&"player") as Node2D
	if player != null and player.is_visible_in_tree():
		_aim = rotate_toward(_aim, (player.global_position - global_position).angle(), deg_to_rad(turn_speed_degrees) * delta)
	_gun.global_rotation = _aim
	if _spawner != null:
		_spawner.global_rotation = _aim - FAN_FORWARD


## The player's shots reach the factory (the weapons have no handler of their own).
func _on_bullet_hit(target: Object, volley: BulletVolley2D, _bullet_index: int) -> void:
	if target != $Hurtbox:
		return
	Juice.flash(_gun, Color(3.0, 2.0, 1.6))
	if health <= 0:
		return
	var data: Resource = volley.shared_bullets_custom_data
	health -= data.amount if data != null else 1
	if health <= 0:
		FX.explosion(_factory(), global_position, 1)
		destroyed.emit()
		queue_free()


func _factory() -> BulletFactory2D:
	return _cached_factory
