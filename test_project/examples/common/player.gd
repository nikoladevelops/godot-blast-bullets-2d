extends Area2D
## The player of the examples (player.tscn, a tank) and of the two shooters
## (player_plane.tscn, a plane). Both inherit player_base.tscn; the child Look
## is what differs: it turns itself and says where the guns point.
##   Move: WASD or the arrow keys. Hold Shift to focus (slow, the hitbox shows).
##   Fire: hold Space or the left mouse button.
##   Weapons: keys 1-4. Every weapon is a BulletSpawner2D under Weapons, set
##   up in the inspector; this script only decides which one may shoot.
## The player is an Area2D on the "player" layer (2): enemy bullets mask it.

signal weapon_changed(index: int, weapon_name: String)
signal was_hit

const Juice := preload("res://examples/common/juice.gd")
const FX := preload("res://examples/common/fx.gd")

@export var speed := 340.0
@export var focus_speed := 150.0
## Seconds of invulnerability after a hit (the player blinks).
@export var invulnerable_sec := 1.0
## The play area the player stays in; an empty rect means the visible screen.
@export var bounds := Rect2()

## Off while the player is dead or a cutscene runs.
var can_fire := true
var weapon := 0
var weapons: Array[BulletSpawner2D] = []
## Weapons that fire together with the selected one (a game's side guns).
var extra_weapons: Array[int] = []
## On: the number keys do not switch weapons (a game that hands them out itself).
var weapon_keys_locked := false
## Scales the player's own speed (the slow-motion example sets it to the factory's time_scale).
var time_scale := 1.0
var _invulnerable_until := 0.0
var _blink: Tween
## From the middle to the end of the barrel.
var _muzzle := 0.0
@onready var _look: Node2D = $Look
@onready var _guns: Node2D = $Weapons
@onready var _dot: Sprite2D = $HitboxDot


func _ready() -> void:
	add_to_group(&"player")
	_muzzle = _guns.position.length()
	for child in $Weapons.get_children():
		if child is BulletSpawner2D:
			child.shooting_enabled = false # a weapon fires only while the button is held
			weapons.append(child)
	select_weapon(0)


func _physics_process(delta: float) -> void:
	var move := Input.get_vector(&"move_left", &"move_right", &"move_up", &"move_down")
	var focus := Input.is_physical_key_pressed(KEY_SHIFT)
	position += move.limit_length(1.0) * (focus_speed if focus else speed) * time_scale * delta
	var area := bounds if bounds.has_area() else Rect2(Vector2.ZERO, get_viewport_rect().size)
	position = position.clamp(area.position + Vector2(20, 20), area.end - Vector2(20, 20))
	_guns.rotation = _look.drive(move, delta)
	_guns.position = Vector2(0, -_muzzle).rotated(_guns.rotation)
	_dot.modulate.a = move_toward(_dot.modulate.a, 1.0 if focus else 0.0, delta * 8.0)
	var firing := can_fire and Input.is_action_pressed(&"player_shoot")
	for i in weapons.size():
		weapons[i].shooting_enabled = firing and (i == weapon or i in extra_weapons)


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		var slot: int = [KEY_1, KEY_2, KEY_3, KEY_4].find(event.physical_keycode)
		if slot >= 0 and slot < weapons.size() and not weapon_keys_locked:
			select_weapon(slot)


func select_weapon(slot: int) -> void:
	if weapons.is_empty():
		return # a Player without weapon spawners just moves
	weapon = clampi(slot, 0, weapons.size() - 1)
	weapon_changed.emit(weapon, weapons[weapon].name)


func weapon_names() -> Array:
	return weapons.map(func(w: BulletSpawner2D) -> String: return w.name)


func is_invulnerable() -> bool:
	return Time.get_ticks_msec() / 1000.0 < _invulnerable_until


## Call when a bullet touches the player. Returns false while it is still
## invulnerable from the last hit (the caller then takes no health).
func hit() -> bool:
	if is_invulnerable():
		return false
	make_invulnerable(invulnerable_sec)
	var factory := FX.factory_of(self)
	if factory != null:
		FX.player_hurt(factory, global_position)
	Juice.flash(_look, Color(3.0, 0.6, 0.6), 0.25)
	was_hit.emit()
	return true


## No hit counts for `seconds` (after a hit, a bomb, a respawn); the player blinks.
func make_invulnerable(seconds: float) -> void:
	_invulnerable_until = maxf(_invulnerable_until, Time.get_ticks_msec() / 1000.0 + seconds)
	if _blink != null:
		_blink.kill()
	_blink = create_tween().set_loops(maxi(int(seconds / 0.16), 1))
	_blink.tween_property(self, "modulate:a", 0.25, 0.08)
	_blink.tween_property(self, "modulate:a", 1.0, 0.08)


## The player is gone: no input, no hits (the caller plays the explosion).
func die() -> void:
	can_fire = false
	hide()
	set_physics_process(false)
	for w in weapons:
		w.shooting_enabled = false
	set_deferred(&"monitorable", false)
