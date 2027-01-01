extends "res://examples/common/example.gd"
## Statuses and explosions, on bullets and on tanks (BulletStatus2D,
## BulletExplosion2D). Everything here is a preset.
##   Freeze, Burn, Split  the orbs of an enemy gun fly through a gate, a
##                        BulletZone2D with a Bullet Status. The status says what
##                        it does to them and what happens at its end.
##   Tanks                BulletActor2Ds. Your shots carry a status (Hit Statuses
##                        of the spawn data), several of them stack.
##   1 to 0, with Shift   BulletFactory2D.explode at the mouse, one preset per
##                        key. It hurts the tanks.

var status := 0
var statuses: Array[BulletStatus2D] = []
var explosions: Array[BulletExplosion2D] = []
@onready var gun: BulletSpawner2D = $Player/Weapons/StatusGun


func _ready() -> void:
	super()
	hud.set_weapons([])
	hud.set_hint("Space / click  fire      Q / E  status      1 - 0  explosion      Shift + 1 - 0  more")
	for preset in range(1, BulletStatus2D.get_preset_names().size()):
		statuses.append(BulletStatus2D.create_preset(preset))
	# Announce the surfaces together so the tanks start with one complete shader.
	var shots := BulletVolleyData2D.new()
	shots.hit_statuses = statuses
	factory.warm_up(shots)
	for preset in range(1, BulletExplosion2D.get_preset_names().size()):
		var explosion := BulletExplosion2D.create_preset(preset)
		explosion.collision_mask = ENEMY_LAYER
		factory.warm_up(explosion)
		explosions.append(explosion)
	choose(0)
	for lane: Node2D in [$Freeze, $Burn, $Split]:
		var ended := [0]
		lane.get_node("Turret/Spawner").bullet_status_ended.connect(func(_volley: BulletVolley2D, _bullet: int, _status: BulletStatus2D) -> void:
			ended[0] += 1
			lane.get_node("Sign").show_number(ended[0]))
	var next := 0
	for tank: BulletActor2D in $Tanks.get_children(): # two different ones each: they stack
		for i in 2:
			tank.add_status(statuses[next % statuses.size()], 0.0)
			next += 3


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if not event.pressed or event.echo:
		return
	var key: int = event.physical_keycode
	if key == KEY_Q or key == KEY_E:
		choose(status + (1 if key == KEY_E else -1))
	elif key >= KEY_0 and key <= KEY_9:
		explode((key - KEY_1 if key != KEY_0 else 9) + (10 if event.shift_pressed else 0))


## The status your shots carry.
func choose(index: int) -> void:
	status = posmod(index, statuses.size())
	gun.spawn_data.hit_statuses = [statuses[status]] as Array[BulletStatus2D]
	hud.set_counter("status", "Your shots:", BulletStatus2D.get_preset_names()[status + 1])


func explode(index: int) -> void:
	factory.explode(explosions[index], get_global_mouse_position())
	hud.set_counter("explosion", "Explosion:", BulletExplosion2D.get_preset_names()[index + 1])
