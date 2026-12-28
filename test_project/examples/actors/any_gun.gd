extends Node2D
## A gun that can be every ready-made weapon of the plugin: a BulletSpawner2D and
## a LaserSpawner2D next to each other, of which one shoots. take() is all it
## needs: apply_weapon_preset sets looks, pattern, speed and rate of fire. What
## the weapons hit (the collision mask of the data in the scene) and whom they
## chase (the two target groups) is this scene's own and stays.

@export var damage := 1
## Shoots without a finger on the trigger (under a BulletTurret2D: while it
## points at somebody).
@export var automatic := false

var weapon := -1
var trigger := false:
	set(value):
		trigger = value
		_pull()
@onready var bullets: BulletSpawner2D = $Bullets
@onready var lasers: LaserSpawner2D = $Lasers


func _ready() -> void:
	bullets.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _bullet: int) -> void: _hurt(target))
	lasers.laser_hit.connect(func(target: Object, _laser: LaserVolley2D, _beam: int, _at: Vector2) -> void: _hurt(target))


## The names of all weapons, the ones with bullets first.
static func weapon_names() -> PackedStringArray:
	return BulletSpawner2D.get_weapon_preset_names().slice(1) + LaserSpawner2D.get_weapon_preset_names().slice(1)


## `index` counts in weapon_names(). A transparent color leaves the weapon its own.
func take(index: int, color := Color.TRANSPARENT) -> void:
	weapon = index
	var with_bullets := BulletSpawner2D.get_weapon_preset_names().size() - 1
	if index < with_bullets:
		bullets.apply_weapon_preset(index + 1 as BulletSpawner2D.Weapon, color)
	else:
		lasers.apply_weapon_preset(index - with_bullets + 1 as LaserSpawner2D.Weapon, color)
	bullets.visible = index < with_bullets
	lasers.visible = not bullets.visible
	_pull()


func _pull() -> void:
	var shoots := weapon >= 0 and (trigger or automatic)
	bullets.shooting_enabled = shoots and bullets.visible
	lasers.shooting_enabled = shoots and lasers.visible


func _hurt(target: Object) -> void:
	if target is HurtboxComponent:
		target.hit(damage)
