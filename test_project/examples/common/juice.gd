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
## call does it: BulletFactory2D.hit_stop.
static func hit_stop(factory: BulletFactory2D, seconds := 0.07, scale := 0.05) -> void:
	# The factory's own hit-stop: real-time countdown, overlapping calls keep
	# the longest and strongest, the scale it had comes back afterwards.
	if is_instance_valid(factory):
		factory.hit_stop(seconds, scale)


## A bright flash on a sprite that eases back (values above 1 bloom).
static func flash(item: CanvasItem, color := Color(3.0, 3.0, 3.0), seconds := 0.12) -> void:
	if not is_instance_valid(item):
		return
	var back: Color = item.get_meta(&"flash_base", item.modulate)
	item.set_meta(&"flash_base", back)
	item.modulate = color
	item.create_tween().tween_property(item, "modulate", back, seconds)
