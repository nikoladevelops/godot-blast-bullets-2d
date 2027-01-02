class_name YSortProbe
extends RefCounted
## Reads BulletFactory2D's Y-Sorting back and says what is painted over what: the
## rows of the factory and the nodes of the sorted world in the order Godot draws
## them (z index, then y, then the place among the siblings: Godot's own rule in
## renderer_canvas_cull.cpp; tools/showcase checks it against real pixels).

## BulletFactory2D's debug_get_y_sort_rows().kind (YSortKind2D).
enum Kind { BULLET, TRAIL, ATTACHMENT, LASER, LASER_GLOW, LASER_ARC, LASER_SPRITE, EFFECT = 11, BURST = 12, SHELL = 13 }

var factory: BulletFactory2D
var world: Node2D


func _init(of_factory: BulletFactory2D, in_world: Node2D) -> void:
	factory = of_factory
	world = in_world


func rows(kind: int) -> Array:
	return Array(factory.debug_get_y_sort_rows()).filter(func(row: Dictionary) -> bool: return row.kind == kind)


## Everything the rows draw as quads: [global pose, row y, color, row].
func drawn(kind := Kind.BULLET) -> Array:
	var out := []
	var back: float = factory.debug_get_look_stats().get("back", 0.0)
	for row: Dictionary in rows(kind):
		var b: PackedFloat32Array = row.buffer
		var stride: int = row.stride
		for i: int in row.bullets:
			var k := i * stride
			var pose := Transform2D(Vector2(b[k], b[k + 4]), Vector2(b[k + 1], b[k + 5]), Vector2(b[k + 3], b[k + 7]))
			var color := Color(b[k + 8], b[k + 9], b[k + 10], b[k + 11]) if row.has_colors else Color.WHITE
			if kind == Kind.BULLET: # a dressed bullet's shader takes the rest of its step off
				pose.origin -= back * Vector2(b[k + 2], b[k + 6])
			out.append([world.global_transform * pose, float(row.y), color, row])
	return out


## The height something at this place is sorted at in the world.
func height_of(at: Vector2) -> float:
	return (world.global_transform.affine_inverse() * at).y


## Whether something at `height` belongs in the row at `row_y`: never above it, at
## most a step (and the pixel rows are rounded to) below.
static func fits(row_y: float, height: float, step: float) -> bool:
	var fuzz := 0.01 + absf(height) * 1e-5
	return row_y >= height - fuzz and row_y <= height + step + 1.0 + fuzz


## What is wrong with the rows, checked against the bullets themselves.
func problems(volleys: Array, step := 8.0) -> Array:
	var out := []
	var want := []
	var seen := {}
	for v: BulletVolley2D in volleys:
		if not is_instance_valid(v) or seen.has(v) or v.is_queued_for_deletion() or not v.is_visible_in_tree():
			continue
		seen[v] = true
		for i in v.get_amount_bullets():
			if v.is_bullet_status_enabled(i):
				want.append([v.get_bullet_drawn_transform(i), v.y_sort_offset])
	var got := drawn()
	if got.size() != want.size():
		return ["%d bullets drawn, %d alive" % [got.size(), want.size()]]
	for w: Array in want:
		var pose: Transform2D = w[0]
		var tolerance := 0.01 + pose.origin.length() * 1e-5
		var height := height_of(pose.origin) + float(w[1])
		var found := -1
		for k in got.size():
			if (got[k][0] as Transform2D).origin.distance_to(pose.origin) < tolerance:
				found = k
				if fits(got[k][1], height, step):
					break # (two bullets on one spot may sit in different rows)
		if found < 0:
			out.append("nobody draws the bullet at %s" % pose.origin)
			continue
		if not fits(got[found][1], height, step):
			out.append("a bullet sorted at %.2f is in the row of %.2f" % [height, got[found][1]])
		got.remove_at(found)
	return out


## Bottom to top: {who, kind (-1: a node), at (global), color, z, y}.
func painted() -> Array:
	var out := []
	_collect(world, world.global_transform.affine_inverse(), 0, out)
	var last := out.size()
	var sorted_rows := Array(factory.debug_get_y_sort_rows())
	for row: Dictionary in sorted_rows:
		var entry := {who = null, kind = row.kind, z = row.get("z_index", 0), y = row.y, place = last + int(row.index), sub = 0}
		if row.has("node"):
			if (row.node as Node2D).visible: # one in the pool waits hidden
				out.append(entry.merged({who = row.node, at = (row.node as Node2D).global_position}, true))
			continue
		var b: PackedFloat32Array = row.buffer
		for i: int in row.bullets:
			var k: int = i * int(row.stride)
			var color := Color(b[k + 8], b[k + 9], b[k + 10], b[k + 11]) if row.has_colors else Color.WHITE
			out.append(entry.merged({at = world.global_transform * Vector2(b[k + 3], b[k + 7]), color = color, sub = i}, true))
	out.sort_custom(func(a: Dictionary, b: Dictionary) -> bool:
		if a.z != b.z:
			return a.z < b.z
		if not is_equal_approx(a.y, b.y):
			return a.y < b.y
		return a.place < b.place if a.place != b.place else a.sub < b.sub)
	return out


## The children of a y-sorted node, those of y-sorted children among them.
func _collect(node: Node, to_world: Transform2D, z: int, out: Array) -> void:
	for child: Node in node.get_children():
		var item := child as Node2D
		if item == null or item == factory or not item.visible:
			continue
		var own := item.z_index + (z if item.z_as_relative else 0)
		out.append({who = item, kind = -1, at = item.global_position, color = Color.WHITE, z = own, y = (to_world * item.global_transform).origin.y, place = out.size(), sub = 0})
		if item.y_sort_enabled:
			_collect(item, to_world, own, out)


## Where in a painting the first thing the filter picks is (-1: nowhere).
static func place_of(painting: Array, pick: Callable) -> int:
	for i in painting.size():
		if pick.call(painting[i]):
			return i
	return -1
