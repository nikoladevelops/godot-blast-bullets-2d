extends "res://examples/common/example.gd"
## Areas that do something to the bullets they touch: BulletZone2D. No physics
## layers and no hit handlers: place the node and choose a Response. Three
## stations, an enemy gun fires at each:
##   Player/Shield           Reflect: their orbs fly back at the gun as YOUR
##                           bullets (Reflected Data). It breaks after 12 of
##                           them (Capacity), its timer BackAgain refills it.
##   ParryStation/Pulse      Pickups: switched off, a timer calls pulse(), and
##                           what is inside at that moment becomes fuel. Your
##                           tank has one too (Player/Parry): right click.
##   FieldStation/SlowField  Let Through: nothing is stopped, but inside its
##                           Field group slows the orbs and bends their way.

## Orbs that hit the gun again, that you parried, that became fuel anywhere.
var returned := 0
var parried := 0
var fuel := 0
var caught := 0
@onready var shield: BulletZone2D = $Player/Shield
@onready var parry: BulletZone2D = $Player/Parry


func _ready() -> void:
	super()
	hud.set_hint("WASD  move      Right click  parry      Space / click  fire")
	shield.used_up.connect(_shield_breaks)
	$Player/Shield/BackAgain.timeout.connect(_shield_is_back)
	shield.bullets_reflected.connect(func(_volley: BulletVolley2D, _bullets: PackedInt32Array) -> void: Juice.flash($Player/Shield/Field, Color(1.8, 1.8, 1.8)))
	# Reflected orbs are the factory's bullets now: it reports their hits.
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == $ShieldStation/Turret/Hurtbox:
			returned += 1
			$ShieldStation/Sign.show_number(returned))
	$ParryStation/Pulse/Timer.timeout.connect(func() -> void: _win_fuel($ParryStation/Pulse, $ParryStation/Pulse/Field))
	$FieldStation/SlowField.bullets_entered.connect(func(_volley: BulletVolley2D, bullets: PackedInt32Array, _positions: PackedVector2Array) -> void:
		caught += bullets.size()
		$FieldStation/Sign.show_number(caught))


func _physics_process(delta: float) -> void:
	$FieldStation/SlowField/Field.rotation += 1.6 * delta


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
		parried += _win_fuel(parry, $Player/Parry/Field)
		$Player/Parry/Field.show()
		var fade := create_tween()
		fade.tween_interval(0.3)
		fade.tween_callback($Player/Parry/Field.hide)


## pulse() answers the bullets that are inside right now, once.
func _win_fuel(zone: BulletZone2D, picture: Sprite2D) -> int:
	var won := zone.pulse()
	fuel += won
	if won > 0:
		Juice.flash(picture, Color(2.2, 2.2, 2.2), 0.3)
		$ParryStation/Sign.show_number(fuel)
	return won


func _shield_breaks() -> void:
	factory.spawn_layer_effect(FX.SHOCKWAVE, Transform2D(0.0, player.global_position))
	factory.play_sound(FX.HURT_SOUND, player.global_position)
	$Player/Shield/Field.hide()
	$Player/Shield/BackAgain.start()


func _shield_is_back() -> void:
	shield.refill()
	$Player/Shield/Field.show()
