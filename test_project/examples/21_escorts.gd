extends "res://examples/common/example.gd"
## Bullets around bullets: BulletEscort2D. Every child of Player/Weapons is a
## BulletSpawner2D with its Escorts group on. That group names another spawner
## (its shooting is off) whose pattern flies around each bullet fired:
##   FrostShells  five splinters. They shoot needles (Emitter Bullets), break
##                away to circle the first tank in reach and come back.
##   Napalm       four flames that dive at tanks, and scatter when it bursts.
##   Atom         six electrons on flattened, tilted rings.
##   DoubleOrbit  satellites with moons: escorts that have escorts.
## All of them wear looks (BulletLook2D, drawn by the graphics card). C gives
## the chosen weapon another color, white and dark parts stay what they are.

var downed := 0


func _ready() -> void:
	super()
	hud.set_hint("WASD  move      Mouse  aim      1-4  weapon      C  another color")
	# No spawner has a handler of its own, so the factory reports every hit.
	factory.area_entered.connect(func(target: Object, volley: BulletVolley2D, bullet: int) -> void:
		if target is HurtboxComponent:
			target.hit(damage_of(volley, bullet)))
	for tank: HurtboxComponent in $Tanks.get_children():
		tank.health.died.connect(func() -> void:
			downed += 1
			hud.set_counter("downed", "Downed", downed))


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo and event.physical_keycode == KEY_C:
		recolor(Color.from_hsv(randf(), 0.75, 1.0))


## One property per look; the bullets already flying change with it.
func recolor(color: Color) -> void:
	var gun: BulletSpawner2D = player.weapons[player.weapon]
	for spawner: BulletSpawner2D in [gun] + gun.find_children("*", "BulletSpawner2D", false, false):
		var look := spawner.spawn_data.look
		look.gradient = null
		look.recolor = true
		look.color = color
