extends "res://examples/common/example.gd"
## Bullets around bullets: BulletEscort2D. Every child of Wand is a weapon, a
## BulletSpawner2D with its Escorts group on. That group names another spawner
## (its shooting is off) whose pattern flies around each bullet fired:
##   IceSwarm     five splinters. They shoot needles (Emitter Bullets), break
##                away to circle the first tank in reach and come back.
##   Napalm       four flames that dive at tanks, and scatter when it bursts.
##   Atom         six electrons on flattened, tilted rings.
##   DoubleOrbit  satellites with moons: escorts that have escorts.
## All of them wear looks (BulletLook2D, drawn by the graphics card). C gives
## the chosen weapon another color, white and dark parts stay what they are.

var downed := 0
var spells: Array[BulletSpawner2D] = []
var chosen := 0


func _ready() -> void:
	super()
	hud.set_hint("Mouse  aim      1-4  weapon      C  another color      Esc  back")
	for weapon: BulletSpawner2D in $Wand.get_children():
		spells.append(weapon)
	hud.set_weapons(spells.map(func(weapon: BulletSpawner2D) -> String: return String(weapon.name).capitalize()))
	choose(0)
	# No spawner has a handler of its own, so the factory reports every hit.
	factory.area_entered.connect(func(target: Object, volley: BulletVolley2D, bullet: int) -> void:
		if target is HurtboxComponent:
			target.hit(damage_of(volley, bullet)))
	for tank: HurtboxComponent in $Drones.get_children():
		tank.health.died.connect(func() -> void:
			downed += 1
			hud.set_counter("downed", "Downed", downed))


func _physics_process(_delta: float) -> void:
	$Wand.look_at(get_global_mouse_position())
	$Barrel.rotation = $Wand.rotation # every child of Wand is a weapon, so the picture is not one


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		var slot: int = event.physical_keycode - KEY_1
		if slot >= 0 and slot < spells.size():
			choose(slot)
		elif event.physical_keycode == KEY_C:
			recolor(Color.from_hsv(randf(), 0.75, 1.0))


func choose(slot: int) -> void:
	chosen = slot
	for i in spells.size():
		spells[i].shooting_enabled = i == slot
	hud.select_weapon(slot)


## One property per look; the bullets already flying change with it.
func recolor(color: Color) -> void:
	for spawner: BulletSpawner2D in [spells[chosen]] + spells[chosen].find_children("*", "BulletSpawner2D", false, false):
		var look := spawner.spawn_data.look
		look.gradient = null
		look.recolor = true
		look.color = color
