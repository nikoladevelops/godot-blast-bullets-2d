extends "res://examples/common/example.gd"
## Bullets with a place of their own: BulletFormation2D. Player/Blades holds
## eight slots around the tank. BladeGun's Formation group points at it, so the
## gun fires only while a slot is free: the ring grows blade by blade and
## refills what it loses. Seated blades cut what they touch (and cancel orbs:
## the Clash group). RIGHT mouse button throws them all at the cursor; after
## 420 px each one turns around and flies back to its slot. F calls them back
## early.
##
## Turret/Halo is the same node used by an enemy, without a line of code: two
## rings turning against each other that fill up, wait a moment and leave one
## by one at the player (Auto Launch: When Full, Launch Aim: Target).

@onready var blades: BulletFormation2D = $Player/Blades


func _ready() -> void:
	super()
	hud.set_hint("WASD / arrows  move      Right click  throw the blades      F  call them back")
	_count()
	for changed: Signal in [blades.bullet_seated, blades.bullet_launched]:
		changed.connect(_count.unbind(4 if changed == blades.bullet_seated else 3))
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
		blades.launch(0, get_global_mouse_position())
	elif event is InputEventKey and event.pressed and event.physical_keycode == KEY_F:
		blades.recall()


func _count() -> void:
	hud.set_counter("blades", "Blades", blades.get_seated_count())
