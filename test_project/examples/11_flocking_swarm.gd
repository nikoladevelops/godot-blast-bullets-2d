extends "res://examples/common/example.gd"
## A swarm that thinks. Hive/Spawner's Flocking group makes its bullets steer
## like a flock (keep apart, line up, stay together) while its Homing group
## pulls them toward you: they arrive as a living cloud instead of a line.
## Press F to switch the flock off and on and compare.

@onready var spawner: BulletSpawner2D = $Hive/Spawner


func _ready() -> void:
	super()
	$Hive.add_to_group(&"enemy")
	hud.set_counter("flock", "Flocking", "ON")
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if event.pressed and not event.echo and event.physical_keycode == KEY_F:
		spawner.flock_enabled = not spawner.flock_enabled # reaches the bullets already flying
		hud.set_counter("flock", "Flocking", "ON" if spawner.flock_enabled else "OFF")
