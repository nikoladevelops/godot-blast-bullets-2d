class_name AbstractEnemy
extends Area2D

# The default bullet collision mask that the enemy is spawned with
var default_bullet_collision_mask:Array[int] = [1, 3] # interacts only with player and enemy by default

# Displays the current health of the enemy. Each enemy needs a health bar.
var health_bar:HealthBarComponent

# Emitted when the enemy gets destroyed (health becomes 0)
signal died

# What every lab enemy's bullets look like when they hit, and how an enemy blows up.
const HIT_SPARKS:Array[EffectLayerData2D] = [preload("res://test_lab/effects/enemy_hit_spark_effect.tres"), preload("res://test_lab/effects/enemy_kill_spark_effect.tres")]
const BULLET_ATTACHMENT:PackedScene = preload("res://test_lab/attachments/attached_particles.tscn")
const EXPLOSION_EFFECT:EffectLayerData2D = preload("res://test_lab/effects/explosion_effect.tres")

# What one hears when it blows up (set in the scene of each enemy).
@export var explosion_sound:BulletSoundData2D

# Handed in by the EnemySpawner before the enemy enters the tree: the factory its
# bullets come from and the node it hunts (the player).
var factory:BulletFactory2D
var target:Node2D

# Where a bullet fired from `muzzle` spawns: its whole hitbox ahead of the muzzle (the art faces +X),
# so it never starts overlapping the enemy that fired it. Enemy bullets also hit enemies (collision
# layer 3), and a bullet spawned inside its own shooter would hit it at once and die on the spot.
static func ahead_of_muzzle(muzzle:Transform2D, data:BulletVolleyData2D, clearance:float = 6.0)->Transform2D:
	var half_length := 0.0
	var box := data.collision_shape as RectangleShape2D
	if box != null:
		half_length = box.size.x * 0.5
	var forward := Vector2.RIGHT.rotated(muzzle.get_rotation())
	return Transform2D(muzzle.get_rotation(), muzzle.origin + forward * (half_length + clearance))

# Called whenever the enemy needs to be freed from the scene
func die()->void:
	if is_instance_valid(factory) and factory.is_inside_tree():
		factory.spawn_layer_effect(EXPLOSION_EFFECT, Transform2D(0.0, global_position))
		if explosion_sound != null:
			factory.play_sound(explosion_sound, global_position)
	emit_signal("died")
	queue_free()

# Call whenever you want to damage the enemy
func take_damage(dmg_amount:int)->void:
	health_bar.take_damage(dmg_amount)
	
	if health_bar.health <= 0:
		die()

# Sets a brand new collision mask based on the integers passed / Should be overriden in child to provide correct implementation based on bullet type
func set_bullet_collision_mask(_arr:Array[int])->void:
	pass
