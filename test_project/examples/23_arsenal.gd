extends "res://examples/common/example.gd"
## The ready-made weapons: every one of them is one call, apply_weapon_preset,
## or one choice in the inspector (Weapon Preset of a BulletSpawner2D or a
## LaserSpawner2D). examples/actors/any_gun.gd holds them all; one is in the
## player's hand, two sit on BulletTurret2Ds, which makes them towers.
##
## Q / E or the wheel go through the weapons, C paints the one in hand (all of
## it: bullets, pieces, beams, sparks), X gives it its own colors back, T hands
## it to the towers.

const TOWER_WEAPONS := ["Homing Missiles", "Tesla Coil"]

var downed := 0
var chosen := 0
var paint := Color.TRANSPARENT
var _names: PackedStringArray
@onready var gun := $Hand/Gun
@onready var towers: Array[Node] = $Towers.get_children()


func _ready() -> void:
	super()
	hud.set_hint("Hold click  shoot      Q / E  weapon      C  paint it      X  own colors      T  give it to the towers")
	_names = gun.weapon_names()
	choose(_names.find("Flamethrower"))
	for i in towers.size():
		towers[i].get_node("Gun").take(_names.find(TOWER_WEAPONS[i]))
	for drone: HurtboxComponent in $Drones.get_children():
		drone.health.died.connect(func() -> void:
			downed += 1
			hud.set_counter("downed", "Downed", downed))


func _physics_process(_delta: float) -> void:
	$Hand.look_at(get_global_mouse_position())


func _unhandled_input(event: InputEvent) -> void:
	var button := event as InputEventMouseButton
	if button != null:
		if button.button_index == MOUSE_BUTTON_LEFT:
			gun.trigger = button.pressed
		elif button.pressed and button.button_index in [MOUSE_BUTTON_WHEEL_UP, MOUSE_BUTTON_WHEEL_DOWN]:
			choose(chosen + (1 if button.button_index == MOUSE_BUTTON_WHEEL_DOWN else -1))
	elif event is InputEventKey and event.pressed and not event.echo:
		match event.physical_keycode:
			KEY_Q:
				choose(chosen - 1)
			KEY_E:
				choose(chosen + 1)
			KEY_C:
				choose(chosen, Color.from_hsv(randf(), 0.8, 1.0))
			KEY_X:
				choose(chosen)
			KEY_T:
				for tower in towers:
					tower.get_node("Gun").take(chosen, paint)


func choose(weapon: int, color := Color.TRANSPARENT) -> void:
	chosen = posmod(weapon, _names.size())
	paint = color
	gun.take(chosen, paint)
	hud.set_counter("weapon", "Weapon %d / %d" % [chosen + 1, _names.size()], _names[chosen])
