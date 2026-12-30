extends "res://examples/common/example.gd"
## Bullets that pass behind trees and in front of soldiers: Y-Sorting. The Field
## has Y Sort Enabled on, as in every top-down game made with Godot. The factory's
## Y-Sorting group names it (Y Sort Root) and has Y Sort Bullets on: that is all.
## The factory, its bullets and the spawners stay where they are in the tree.
##
## The shots fly at chest height, 30 px above the feet of who fires them. Their
## Y Sort Offset of 30 sorts them by the ground below them. Tab switches the
## sorting off and on, to see the difference.

var downed := 0


func _ready() -> void:
	super()
	hud.set_hint("WASD  walk      Mouse  aim      1-3  weapon      Tab  sorting on / off")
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


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseMotion: # the soldier stands upright, only the rifle turns
		$Field/Soldier/Weapons.look_at(get_global_mouse_position())
	elif event is InputEventKey and event.pressed and not event.echo and event.physical_keycode == KEY_TAB:
		factory.y_sort_bullets = not factory.y_sort_bullets
		show_sorting()


func show_sorting() -> void:
	hud.set_counter("sorting", "Sorting", "on" if factory.y_sort_bullets else "off")
