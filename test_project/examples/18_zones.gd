extends "res://examples/common/example.gd"
## Areas that do something to the bullets they touch: BulletZone2D. No physics
## layers and no hit handlers: place the node and choose a Response.
##   Player/Shield  reflects the orbs back at the turret as YOUR bullets
##                  (Reflected Data) and breaks after 12 of them (Capacity).
##   Player/Parry   is switched off and pulsed by the RIGHT mouse button: orbs
##                  close to the ship become gems, once per press.
##   BlackHole      lets everything through and bends its flight (Field group).
## The turret loses a point for every orb it gets back.

const SHIELD_BACK_SEC := 3.0

var returned := 0
var parried := 0
@onready var shield: BulletZone2D = $Player/Shield
@onready var parry: BulletZone2D = $Player/Parry


func _ready() -> void:
	super()
	hud.set_hint("WASD / arrows  move      Right click  parry orbs into gems")
	_count()
	shield.bullets_reflected.connect(func(_volley: BulletVolley2D, _bullets: PackedInt32Array) -> void: _count())
	shield.used_up.connect(_shield_breaks)
	# Reflected orbs are the factory's bullets now: it reports their hits.
	factory.area_entered.connect(func(_target: Object, _volley: BulletVolley2D, _index: int) -> void:
		returned += 1
		_count())
	$Turret/Spawner.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _physics_process(delta: float) -> void:
	$BlackHole.rotation += 3.0 * delta # only its picture shows that a circle turns


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
		parried += parry.pulse() # answers what is inside right now, once
		factory.spawn_layer_effect(FX.SHOCKWAVE, Transform2D(0.0, player.global_position))
		_count()


func _shield_breaks() -> void:
	_count()
	factory.spawn_layer_effect(FX.SHOCKWAVE_BIG, Transform2D(0.0, player.global_position))
	factory.play_sound(FX.HURT_SOUND, player.global_position)
	await get_tree().create_timer(SHIELD_BACK_SEC, false).timeout
	if is_inside_tree():
		shield.refill()
		_count()


func _count() -> void:
	hud.set_counter("shield", "Shield", shield.capacity - shield.get_taken_count())
	hud.set_counter("returned", "Returned", returned)
	hud.set_counter("parried", "Parried", parried)
