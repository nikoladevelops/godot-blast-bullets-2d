class_name ShootingEnemy
extends AbstractEnemy

@export var max_health:float = 100
# The gun that rotates to look at the player before shooting
@onready var turret_gun:Sprite2D = $TurretGun
# This marker determines the position where the bullets get spawned
@onready var bullet_marker:Marker2D = $TurretGun/BulletMarker
# Detection area used to detect whether the player is in range so that he gets shot at
@onready var detect_area:Area2D = $DetectArea2D
# Timer responsible for shoot cooldown time
@onready var shoot_timer:Timer = $ShootTimer

# Whether the turret can shoot
var can_shoot:bool

# Whether the turret can rotate and look at the player / track him
var can_look_at:bool

# The bullets data of the enemy (turret_bullets.tres: look, hitbox, speed, damage, sparks)
@export var bullets_data:BulletVolleyData2D

func _ready() -> void:
	health_bar = get_node("HealthBar")
	health_bar.set_up(max_health)
	health_bar.visible = false # Set it by default to be invisible

	# Every turret fires its own copy of the inspector-set data: the lab changes the mask per enemy
	bullets_data = bullets_data.duplicate()
	bullets_data.collision_mask = BulletVolleyData2D.calculate_bitmask(default_bullet_collision_mask)

func _physics_process(_delta: float) -> void:
	if can_look_at:
		turret_gun.look_at(target.global_position) # the gun art points along +X
		
	if can_shoot:
		shoot()
		can_shoot=false


func shoot()->void:
	var original_transform:Transform2D = bullet_marker.global_transform
	# Create a new transform with the same rotation and position, but scale of 1. This is because I've scaled the marker by x amount of times since it's a child of the TurretGun that is scaled (it scales all children) and I want to reverse that so that only the texture_size is taken into account
	var transf = Transform2D(original_transform.get_rotation(), original_transform.origin)
	bullets_data.transforms = [AbstractEnemy.ahead_of_muzzle(transf, bullets_data)]
	var bullets_multi:BulletVolley2D = factory.spawn_volley(bullets_data)
	if bullets_multi == null:
		return # refused (the error says why): nothing to attach to
	bullets_multi.all_bullets_set_attachment(BULLET_ATTACHMENT, Vector2(-30, 0))

func _on_shoot_timer_timeout() -> void:
	can_shoot=true

func _on_detect_area_2d_body_entered(body: Node2D) -> void:
	if body is Player:
		can_look_at=true
		can_shoot=true
		shoot_timer.start()

func _on_detect_area_2d_body_exited(body: Node2D) -> void:
	if body is Player:
		can_look_at=false
		can_shoot=false
		shoot_timer.stop()

func set_bullet_collision_mask(arr:Array[int])->void:
	bullets_data.collision_mask = BulletVolleyData2D.calculate_bitmask(arr)
