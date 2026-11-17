extends Node2D
## One tower. Its Weapon child is a BulletSpawner2D or a LaserSpawner2D set up
## in the inspector (open any scene in towers/); this script only
## - turns the head and the weapon toward the nearest creep in range,
## - lets the weapon fire while there is one (shooting_enabled),
## - applies the damage: the weapon's hits arrive on the weapon's own signals,
## - raises the stats when the tower is upgraded (tier 1 -> 3).

const Juice := preload("res://examples/common/juice.gd")

@export var display_name := "Tower"
@export_multiline var about := ""
@export var cost := 100
@export var range_px := 190.0
## Damage per hit at tier 1, 2 and 3.
@export var damage := PackedInt32Array([1, 2, 3])
## Seconds between shots at tier 1, 2 and 3.
@export var interval := PackedFloat32Array([0.5, 0.4, 0.3])
## Bullets (or beams) per shot at tier 1, 2 and 3.
@export var amount := PackedInt32Array([1, 1, 1])
@export var heads: Array[Texture2D] = []
## Off for a tower that does not aim (the Halo's orbiting shield).
@export var aims := true
@export var turn_speed_degrees := 540.0

var tier := 1
var spent := 0
var target: Area2D
@onready var head: Sprite2D = $Head
@onready var weapon: Node2D = $Weapon


func _ready() -> void:
	spent = cost
	if weapon is BulletSpawner2D:
		weapon.area_entered.connect(_on_bullet_hit) # this tower's bullets, split children included
		weapon.orphaned_volleys = BulletSpawner2D.ORPHANED_VOLLEYS_CLEAR # sold: its bullets go with it
	else:
		weapon.laser_hit.connect(_on_laser_hit)
	_apply_tier()


func _physics_process(delta: float) -> void:
	target = _nearest_creep()
	if not aims:
		return
	if target != null:
		# Global angles: a tower placed rotated still aims where the creep is.
		var wanted := (target.global_position - global_position).angle()
		head.global_rotation = rotate_toward(head.global_rotation, wanted, deg_to_rad(turn_speed_degrees) * delta)
		weapon.global_rotation = head.global_rotation
	# Fire only at something, and only once the barrel points at it.
	weapon.shooting_enabled = target != null and absf(angle_difference(head.global_rotation, (target.global_position - global_position).angle())) < 0.35


func _nearest_creep() -> Area2D:
	var best: Area2D = null
	var best_d := range_px * range_px
	for creep: Area2D in get_tree().get_nodes_in_group(&"creep"):
		var d := global_position.distance_squared_to(creep.global_position)
		if d < best_d:
			best_d = d
			best = creep
	return best


func upgrade_cost() -> int:
	return roundi(cost * 0.75 * tier) if tier < 3 else 0


func sell_value() -> int:
	return roundi(spent * 0.6)


func upgrade() -> void:
	spent += upgrade_cost()
	tier = mini(tier + 1, 3)
	_apply_tier()
	Juice.flash(head, Color(3, 3, 3), 0.3)


func _apply_tier() -> void:
	if tier - 1 < heads.size():
		head.texture = heads[tier - 1]
	weapon.shoot_interval_sec = interval[tier - 1]
	if weapon is BulletSpawner2D:
		weapon.helper_bullets_amount = amount[tier - 1]
	on_tier_changed()


## For towers with a twist (halo.gd refires its shield).
func on_tier_changed() -> void:
	pass


func _on_bullet_hit(hit: Object, _volley: BulletVolley2D, _bullet_index: int) -> void:
	_hurt(hit)


func _on_laser_hit(hit: Object, _laser: LaserVolley2D, _beam_index: int, _at: Vector2) -> void:
	_hurt(hit)


func _hurt(hit: Object) -> void:
	if hit is Area2D and hit.is_in_group(&"creep"):
		hit.get_parent().take_damage(damage[tier - 1])
