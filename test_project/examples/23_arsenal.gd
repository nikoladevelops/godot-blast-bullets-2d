extends "res://examples/common/example.gd"
## The ready-made weapons: every one of them is one call, apply_weapon_preset,
## or one choice in the inspector (Weapon Preset of a BulletSpawner2D or a
## LaserSpawner2D). examples/actors/any_gun.gd holds them all; one is on the
## player's tank, two sit on BulletTurret2Ds, which makes them towers.
##
## Q / E go through the weapons, C paints yours (all of
## it: bullets, pieces, beams, sparks), X gives it its own colors back, T hands
## it to the towers.

const TOWER_WEAPONS := ["Homing Missiles", "Tesla Coil"]

var downed := 0
var chosen := 0
var paint := Color.TRANSPARENT
var _names: PackedStringArray
@onready var gun := $Player/Gun
@onready var towers: Array[Node] = $Towers.get_children()


func _ready() -> void:
	super()
	hud.set_hint("WASD  move      Space / click  fire      Q / E  weapon      C  paint it      X  own colors      T  give it to the towers")
	_names = gun.weapon_names()
	choose(_names.find("Flamethrower"))
	for i in towers.size():
		towers[i].get_node("Gun").take(_names.find(TOWER_WEAPONS[i]))
	for tank: HurtboxComponent in $Tanks.get_children():
		tank.health.died.connect(func() -> void:
			downed += 1
			hud.set_counter("downed", "Downed", downed))


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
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
	hud.fire_rate.control([gun.shooter()]) # a weapon brings its own pace
	hud.set_counter("weapon", "Weapon %d / %d" % [chosen + 1, _names.size()], _names[chosen])
