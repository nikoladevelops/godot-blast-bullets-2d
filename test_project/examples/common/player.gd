extends BulletPlayer2D
## The player of the examples (player.tscn, a tank) and of the two shooters
## (player_plane.tscn, a plane). The node does the work: moving, aiming at the
## mouse, firing while the button is held, health, blinking after a hit and
## coming back are its properties in the inspector. This script adds the number
## keys (every child of Weapons is a gun, set up in the inspector) and what a
## hit looks and sounds like.

signal weapon_changed(index: int, weapon_name: String)

const FX := preload("res://examples/common/fx.gd")

## Off: the nose stays where the scene points it (the shooters fly up).
@export var aims_at_mouse := true

## Off on a title card and after the end.
var can_fire := true:
	set(value):
		can_fire = value
		_arm()
var weapon := 0
var weapons: Array[PatternSpawner2D] = []
## Weapons that fire together with the selected one (a game's side guns).
var extra_weapons: Array[int] = []:
	set(value):
		extra_weapons = value
		_arm()
## On: the number keys do not switch weapons (a game that hands them out itself).
var weapon_keys_locked := false
@onready var _dot: Sprite2D = $HitboxDot


func _ready() -> void:
	if has_node(^"Weapons"):
		weapons.assign($Weapons.get_children())
	select_weapon(0)
	damaged.connect(func(_amount: float, _source: Object) -> void: FX.player_hurt(get_bullet_factory(), global_position))
	died.connect(func(_source: Object) -> void: FX.explosion(get_bullet_factory(), global_position, 1))


## Focusing (the node's own keys: Shift, or its focus action) shows where it can be hit.
func _process(delta: float) -> void:
	var focus := Input.is_physical_key_pressed(KEY_SHIFT) or (InputMap.has_action(action_focus) and Input.is_action_pressed(action_focus))
	_dot.modulate.a = move_toward(_dot.modulate.a, 1.0 if focus else 0.0, delta * 8.0)


func _input(event: InputEvent) -> void:
	# Straight ahead until the mouse moves: the keyboard alone is enough to play.
	if aims_at_mouse and event is InputEventMouseMotion:
		aim = AIM_MOUSE


func _unhandled_key_input(event: InputEvent) -> void:
	var slot: int = (event as InputEventKey).physical_keycode - KEY_1
	if event.is_pressed() and slot >= 0 and slot < weapons.size() and not weapon_keys_locked:
		select_weapon(slot)


func select_weapon(slot: int) -> void:
	if weapons.is_empty():
		return # a player without guns just moves
	weapon = clampi(slot, 0, weapons.size() - 1)
	_arm()
	weapon_changed.emit(weapon, weapons[weapon].name)


func weapon_names() -> Array:
	return weapons.map(func(gun: PatternSpawner2D) -> String: return gun.name)


## Only the chosen guns are switched on. The player itself holds them back
## until the button is pressed (Fire Mode).
func _arm() -> void:
	for i in weapons.size():
		weapons[i].shooting_enabled = can_fire and (i == weapon or i in extra_weapons)
