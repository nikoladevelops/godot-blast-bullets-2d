extends "res://examples/common/example.gd"
## A charging beam that sweeps the arena. Lancer/Laser is a LaserSpawner2D;
## its LaserData2D sets the phases (charge, grow, active, fade), the sweep and
## the looks (a tiled body and animated muzzle, tip and impact sprites).
## Hits repeat every hit_interval_sec while the player stays in the beam.


func _ready() -> void:
	super()
	$Lancer.add_to_group(&"enemy")
	$Lancer/Laser.laser_hit.connect(_on_laser_hit)


func _on_laser_hit(target: Object, _laser: LaserVolley2D, _beam_index: int, _at: Vector2) -> void:
	if target == player:
		player.hit()
