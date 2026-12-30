class_name PlayerData
extends Node
## What the player fires. The bullets are a resource (data/player_bullets.tres), what the sidebar can switch
## to are the lists below: open the PlayerDataNode in player.tscn. The panels of the sidebar write to
## volley_data and to the grid; the next shot uses it.

## The plugin's bullets, or plain Area2D nodes to compare with.
enum BulletType { BULLET_VOLLEY, GODOT_AREA2D }

## The bullets at the start. The player works on a copy, the file stays as it is.
@export var bullets: BulletVolleyData2D
@export var area2d_bullet_scene: PackedScene

@export_group("To choose from")
@export var looks: Array[SpriteFrames] = []
@export var materials: Array[Material] = []
@export var attachment_scenes: Array[PackedScene] = []
@export var speeds: Array[SpeedRange] = []
## An empty entry: the bullets do not spin.
@export var rotations: Array[RotationRange] = []

@export_group("Grid")
@export var bullets_amount := 1
@export var rows_per_column := 10
@export var grid_alignment := BulletPatterns2D.Alignment.CENTER_LEFT
@export var col_offset := 150.0
@export var row_offset := 150.0
@export var rotate_grid_with_marker := true
@export var random_local_rotation := false

var bullet_type := BulletType.BULLET_VOLLEY
var volley_data: BulletVolleyData2D

var _marker: Marker2D
var _factory: BulletFactory2D
var _area2d_container: Node
var _speed_index := 0
var _rotation_index := 0


## The bullets leave at the marker; volleys go to the factory, Area2D bullets below the container.
func set_up(marker: Marker2D, factory: BulletFactory2D, area2d_container: Node) -> void:
	_marker = marker
	_factory = factory
	_area2d_container = area2d_container
	volley_data = bullets.duplicate()
	volley_data.shared_bullets_custom_data = bullets.shared_bullets_custom_data.duplicate() # the damage can be changed
	use_speed(0)


func spawn_bullets(player_rotation: float) -> void:
	match bullet_type:
		BulletType.BULLET_VOLLEY:
			_spawn_volley()
		BulletType.GODOT_AREA2D:
			_spawn_area2d_bullets(player_rotation)


func _spawn_volley() -> void:
	if volley_data.material is ShaderMaterial:
		# The lab's shaders have an instance uniform "time_offset": every volley shows another moment of the effect.
		volley_data.instance_shader_parameters.assign({"time_offset": randf()})
	volley_data.transforms = _grid()
	var volley := _factory.spawn_volley(volley_data)
	if volley == null:
		return # refused (the error says why)
	volley.homing_smoothing = 0.0 # 0 to 20 or more (large values can clash with interpolation)
	volley.homing_update_interval = 0.0 # low = smooth
	volley.homing_take_control_of_texture_rotation = true
	volley.homing_distance_before_reached = 50
	volley.is_auto_pooling_enabled = true
	volley.bullet_max_collision_count = 1 # how many hits a bullet survives


func _spawn_area2d_bullets(player_rotation: float) -> void:
	for at in _grid():
		var bullet: Area2DBullet = area2d_bullet_scene.instantiate()
		bullet.global_transform = at
		bullet.damage = damage_data().base_damage
		bullet.direction = Vector2.RIGHT.rotated(player_rotation)
		bullet.scale = Vector2(5, 5)
		_area2d_container.add_child(bullet)


func _grid() -> Array[Transform2D]:
	var rows := bullets_amount if bullets_amount < 10 else rows_per_column # few bullets: one column
	return BulletPatterns2D.helper_generate_transforms_grid(bullets_amount, _marker.global_transform, rows, grid_alignment,
			col_offset, row_offset, rotate_grid_with_marker, random_local_rotation)


## What a hit reads (bullet_factory_2d.gd).
func damage_data() -> DamageData:
	return volley_data.shared_bullets_custom_data


## How many bullets a shot has. Every bullet has a speed and a spin of its own: they are rolled again.
func set_bullets_amount(amount: int) -> void:
	bullets_amount = amount
	use_rotation(_rotation_index)
	use_speed(_speed_index)


func use_speed(index: int) -> void:
	_speed_index = index
	volley_data.all_bullet_speed_data = speeds[index].roll(bullets_amount)


func use_rotation(index: int) -> void:
	_rotation_index = index
	var no_spin: Array[BulletRotationData2D] = []
	volley_data.all_bullet_rotation_data = rotations[index].roll(bullets_amount) if rotations[index] else no_spin


func use_look(index: int) -> void:
	volley_data.sprite_frames = looks[index]
	volley_data.animation = looks[index].get_animation_names()[0]


## A fresh shape of the same kind (volleys already flying keep theirs). A circle takes the
## width as its radius, a capsule the width as its diameter and the height.
func set_collision_shape_size(new_size: Vector2) -> void:
	var shape: Shape2D = volley_data.collision_shape.duplicate()
	if shape is RectangleShape2D:
		shape.size = new_size
	elif shape is CapsuleShape2D:
		shape.radius = new_size.x * 0.5
		shape.height = maxf(new_size.y, new_size.x)
	elif shape is CircleShape2D:
		shape.radius = new_size.x
	volley_data.collision_shape = shape
