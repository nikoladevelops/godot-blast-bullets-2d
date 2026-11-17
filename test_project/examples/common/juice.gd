extends RefCounted
## Game feel shared by the examples and the games: screen shake, hit-stop
## and flashes. Everything is a static call that needs only a node in the tree.

const SHAKE_GROUP := &"shake_camera"


## Shakes the scene's ShakeCamera (examples/common/shake_camera.tscn); a
## scene without one ignores it. `amount` 0.2 is a hit, 0.6 a big explosion.
static func shake(from: Node, amount: float) -> void:
	if not is_instance_valid(from) or not from.is_inside_tree():
		return
	for camera in from.get_tree().get_nodes_in_group(SHAKE_GROUP):
		if camera.get_viewport() == from.get_viewport():
			camera.add_trauma(amount)


## A hit-stop: the whole bullet world (bullets, lasers, timers, effects)
## slows to `scale` for `seconds` of real time, then resumes. One factory
## property does it: BulletFactory2D.time_scale.
static func hit_stop(factory: BulletFactory2D, seconds := 0.07, scale := 0.05) -> void:
	if not is_instance_valid(factory) or not factory.is_inside_tree() or factory.has_meta(&"hit_stop"):
		return # one at a time: the first decides when it ends
	var before := factory.time_scale
	factory.set_meta(&"hit_stop", true)
	factory.time_scale = scale
	# A tween owned by the factory: it dies with it (a scene change mid hit-stop
	# leaves nothing behind) and ignores Engine.time_scale.
	var t := factory.create_tween().set_ignore_time_scale(true)
	t.tween_interval(seconds)
	t.tween_callback(func() -> void:
		factory.time_scale = before
		factory.remove_meta(&"hit_stop"))


## A bright flash on a sprite that eases back (values above 1 bloom).
static func flash(item: CanvasItem, color := Color(3.0, 3.0, 3.0), seconds := 0.12) -> void:
	if not is_instance_valid(item):
		return
	var back: Color = item.get_meta(&"flash_base", item.modulate)
	item.set_meta(&"flash_base", back)
	item.modulate = color
	item.create_tween().tween_property(item, "modulate", back, seconds)
