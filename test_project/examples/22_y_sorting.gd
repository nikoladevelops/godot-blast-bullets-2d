extends "res://examples/common/example.gd"
## Bullets that pass behind trees and in front of soldiers: Y-Sorting. The Field
## has Y Sort Enabled on, as in every top-down game made with Godot. The factory's
## Y-Sorting group names it (Y Sort Root) and has Y Sort Bullets on: that is all.
## The factory, its bullets and the spawners stay where they are in the tree.
##
## The shots fly at chest height, 30 px above the feet of who fires them. Their
## Y Sort Offset of 30 sorts them by the ground below them. Tab switches the
## sorting off and on, to see the difference.

const SPEED := 190.0
## Where the soldier may walk.
const GROUND := Rect2(60, 210, 1030, 400)

var downed := 0
var spells: Array[PatternSpawner2D] = []
var chosen := 0
@onready var soldier: Node2D = $Field/Soldier
@onready var hand: Node2D = $Field/Soldier/Hand


func _ready() -> void:
	super()
	hud.set_hint("WASD  walk      Mouse  aim      1-3  weapon      Tab  sorting on / off      Esc  back")
	for gun: PatternSpawner2D in hand.get_children():
		spells.append(gun)
	hud.set_weapons(spells.map(func(gun: PatternSpawner2D) -> String: return String(gun.name).capitalize()))
	choose(0)
	show_sorting()
	# Bullets and beams, whoever fired them.
	factory.area_entered.connect(func(target: Object, volley: BulletVolley2D, bullet: int) -> void:
		if target is HurtboxComponent:
			target.hit(damage_of(volley, bullet)))
	factory.laser_hit.connect(func(target: Object, _laser: LaserVolley2D, _beam: int, _at: Vector2) -> void:
		if target is HurtboxComponent:
			target.hit(1))
	for enemy: HurtboxComponent in get_tree().get_nodes_in_group(&"enemy"):
		enemy.health.died.connect(func() -> void:
			downed += 1
			hud.set_counter("downed", "Downed", downed))


func _physics_process(delta: float) -> void:
	var way := Vector2(Input.get_axis(&"ui_left", &"ui_right"), Input.get_axis(&"ui_up", &"ui_down"))
	way.x += float(Input.is_physical_key_pressed(KEY_D)) - float(Input.is_physical_key_pressed(KEY_A))
	way.y += float(Input.is_physical_key_pressed(KEY_S)) - float(Input.is_physical_key_pressed(KEY_W))
	var there := soldier.position + way.limit_length() * SPEED * delta
	soldier.position = there.clamp(GROUND.position, GROUND.end)
	hand.look_at(get_global_mouse_position())


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventKey and event.pressed and not event.echo:
		var slot: int = event.physical_keycode - KEY_1
		if slot >= 0 and slot < spells.size():
			choose(slot)
		elif event.physical_keycode == KEY_TAB:
			factory.y_sort_bullets = not factory.y_sort_bullets
			show_sorting()


func choose(slot: int) -> void:
	chosen = slot
	for i in spells.size():
		spells[i].shooting_enabled = i == slot
	hud.select_weapon(slot)


func show_sorting() -> void:
	hud.set_counter("sorting", "Sorting", "on" if factory.y_sort_bullets else "off")
