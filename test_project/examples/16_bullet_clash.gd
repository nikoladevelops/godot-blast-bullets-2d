extends "res://examples/common/example.gd"
## Bullets that touch other bullets: BulletClash2D (the Clash group of a
## spawner). One resource describes ONE side, like a physics body:
##   clash_layer = what this bullet (or beam) is,
##   clash_mask  = what it reacts to,
##   response    = what happens to IT (Bounce, Destroy or Report).
## Here the turret's orbs are layer 2 and react to 1 (your shots) and 4 (the
## beam) by being destroyed; your shots are layer 1 and react to nothing, so
## they fly on; the Lancer's beam is layer 4 and cuts through the orbs.
## Detection is plain math in the factory (no physics layers, no areas), and
## costs nothing while no spawner has its Clash group on.

const PLAYER_SHOTS := preload("res://examples/16_player_shots_clash.tres")

var cancelled := 0


func _ready() -> void:
	super()
	hud.set_counter("cancelled", "Cancelled", 0)
	# The player's weapons live in player.tscn: switch their Clash group on here.
	for weapon: BulletSpawner2D in player.weapons:
		weapon.clash = PLAYER_SHOTS
		weapon.clash_enabled = true
	# One signal for every clash: a handler on the spawner hears its own bullets.
	$Turret/Spawner.bullet_clashed.connect(func(_volley: BulletVolley2D, _index: int, _other: Object, _other_index: int, _at: Vector2) -> void:
		cancelled += 1
		hud.set_counter("cancelled", "Cancelled", cancelled))
	$Turret/Spawner.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())
	$Lancer/Laser.laser_hit.connect(func(target: Object, _laser: LaserVolley2D, _beam: int, _at: Vector2) -> void:
		if target == player:
			player.hit())
