extends "res://examples/common/example.gd"
## Bombs that pay out: press B and every bullet that could hit you turns into
## a gem (BulletFactory2D.convert_all_bullets_to_pickups). The gems burst out,
## then a magnet pulls them to your ship; each one collected chimes and adds
## its `value` to the counter (the factory's pickup_collected signal).
## The pickup is the `gem` resource of this node: look, burst, magnet and
## collection are all inspector settings of a BulletPickupData2D.

@export var gem: BulletPickupData2D

var gems := 0


func _ready() -> void:
	super()
	$Boss.add_to_group(&"enemy")
	hud.set_counter("gems", "Gems", 0)
	hud.set_hint("B  bomb: bullets become gems      " + "WASD  move      Space  fire")
	factory.pickup_collected.connect(_on_gem_collected)
	factory.area_entered.connect(_on_bullet_hit)


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if event.pressed and not event.echo and event.physical_keycode == KEY_B:
		bomb()


## Turns every bullet that can hit the player into a gem flying to the player.
## Your own shots are left alone (they cannot hit the player's layer).
func bomb() -> int:
	FX.bomb(factory, player.global_position)
	var made := 0
	for volley: BulletVolley2D in factory.convert_all_bullets_to_pickups(gem, player, PLAYER_LAYER):
		made += volley.get_active_bullet_count()
	if made > 0:
		hud.announce("+%d GEMS" % made, Color(0.4, 1.0, 0.6), 0.5)
	return made


func _on_gem_collected(_target: Node2D, _at: Vector2, _volley: BulletVolley2D, _bullet_index: int, value: Variant) -> void:
	gems += int(value)
	hud.set_counter("gems", "Gems", gems)


func _on_bullet_hit(target: Object, _volley: BulletVolley2D, _bullet_index: int) -> void:
	if target == $Boss/Hurtbox:
		Juice.flash($Boss/Ship)
	elif target == player:
		player.hit()
