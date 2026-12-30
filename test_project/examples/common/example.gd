extends Node2D
## What every example shares: the keys (R restarts, Esc returns to the
## launcher), the HUD's title, tip and weapon bar, and handy references. An
## example script extends this and adds only its own lesson.
##
## The scene needs a BulletFactory2D child and a HUD (examples/common/ui/hud.tscn);
## a Player (examples/common/player.tscn) is optional.

const HUD := preload("res://examples/common/ui/hud.gd")
const FX := preload("res://examples/common/fx.gd")
const Juice := preload("res://examples/common/juice.gd")
const LAUNCHER := "res://main.tscn"
## Layer values (not bit indexes) used by every example.
const PLAYER_LAYER := 2
const ENEMY_LAYER := 4

@export var title := ""
@export_multiline var tip := ""
@export var player_path := ^"Player"

var _interpolation_before := false
@onready var factory: BulletFactory2D = $BulletFactory2D
@onready var hud: HUD = $HUD
@onready var player: BulletPlayer2D = get_node_or_null(player_path)


func _ready() -> void:
	# Smooth on every monitor: Godot interpolates the nodes between physics
	# ticks and the factory (physics_interpolation = Follow Project, its
	# default) does the same for bullets and lasers. A game normally turns this
	# on once in Project Settings (Physics > Common > Physics Interpolation);
	# the examples switch it here so the rest of the project is untouched.
	_interpolation_before = get_tree().physics_interpolation
	get_tree().physics_interpolation = true
	hud.set_title(title)
	hud.set_tip(tip)
	if player != null:
		hud.set_hint("WASD / arrows  move      Shift  focus      Space / click  fire      1-4  weapon")
		hud.set_weapons(player.weapon_names())
		hud.select_weapon(player.weapon)
		player.weapon_changed.connect(func(index: int, _weapon_name: String) -> void:
			hud.select_weapon(index)
			hud.fire_rate.show_gun(player.weapons[index]))
	hud.fire_rate.control(guns())


## Override: the guns whose fire the mouse wheel and + / - make faster and slower.
func guns() -> Array:
	return player.weapons if player != null else []


func _exit_tree() -> void:
	get_tree().physics_interpolation = _interpolation_before


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed or event.echo:
		return
	if event.physical_keycode == KEY_R:
		get_tree().reload_current_scene()
	elif event.physical_keycode == KEY_ESCAPE and get_tree().current_scene == self:
		get_tree().change_scene_to_file(LAUNCHER)


## The damage a bullet carries: its own custom data, else the volley's shared
## custom data (examples/common/bullet_damage.gd), else 1.
static func damage_of(volley: BulletVolley2D, bullet_index: int) -> int:
	var data: Resource = volley.bullet_get_custom_data(bullet_index)
	if data == null:
		data = volley.shared_bullets_custom_data
	return data.amount if data != null else 1
