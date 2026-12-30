extends Node2D
## One tower, set up in the inspector (open any scene in towers/). Its Turret, a
## BulletTurret2D, finds a creep in range and turns to it with the head and the
## weapon under it, which fires only while it points at one. The Weapon is a
## BulletSpawner2D or a LaserSpawner2D (a bullet weapon's Orphaned Volleys is
## Clear, so a sold tower takes its bullets along). This script only
## - applies the damage: the weapon's hits arrive on the weapon's own signals,
## - raises the stats when the tower is upgraded (tier 1 -> 3).

const Juice := preload("res://examples/common/juice.gd")

@export var display_name := "Tower"
@export_multiline var about := ""
@export var cost := 100
## Damage per hit at tier 1, 2 and 3.
@export var damage := PackedInt32Array([1, 2, 3])
## Seconds between shots at tier 1, 2 and 3.
@export var interval := PackedFloat32Array([0.5, 0.4, 0.3])
## Bullets (or beams) per shot at tier 1, 2 and 3.
@export var amount := PackedInt32Array([1, 1, 1])
@export var heads: Array[Texture2D] = []

## How far it reaches (the Turret's Max Range).
var range_px: float:
	get:
		return ($Turret as BulletTurret2D).max_range
var tier := 1
var spent := 0
@onready var head: Sprite2D = $Head if has_node("Head") else $Turret/Head
@onready var weapon: Node2D = $Turret/Weapon


func _ready() -> void:
	spent = cost
	if weapon is BulletSpawner2D:
		weapon.area_entered.connect(_on_bullet_hit) # this tower's bullets, split children included
	else:
		weapon.laser_hit.connect(_on_laser_hit)
	_apply_tier()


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
	if hit is HurtboxComponent:
		hit.hit(damage[tier - 1])
