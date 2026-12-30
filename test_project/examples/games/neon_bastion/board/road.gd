@tool
extends Path2D
## The dirt road the creeps follow: a Path2D (edit its curve in the editor).
## Its Line2D children are the shoulder and the packed dirt; the two worn track
## marks are drawn along the curve.

const TRACK_OFFSET := 13.0
const TRACK_WIDTH := 7.0
const CLEAT_STEP := 9.0
const TRACK_COLOR := Color(0.175, 0.152, 0.12)
const CLEAT_COLOR := Color(0.145, 0.126, 0.1)


func _ready() -> void:
	if curve != null:
		curve.changed.connect(_redraw_lines)
	_redraw_lines()


func _redraw_lines() -> void:
	if curve == null:
		return
	var points := curve.get_baked_points()
	for line in get_children():
		if line is Line2D:
			line.points = points
	queue_redraw()


func _draw() -> void:
	if curve == null or curve.get_baked_length() <= 1.0:
		return
	var middle := _simplify_points(curve.get_baked_points())
	if middle.size() < 2:
		return
	for side: float in [-TRACK_OFFSET, TRACK_OFFSET]:
		var track := _offset_polyline(middle, side)
		draw_polyline(track, TRACK_COLOR, TRACK_WIDTH, true)
		for i in track.size() - 1:
			_draw_cleats(track[i], track[i + 1])


## The marks the links of a track leave behind, across the way.
func _draw_cleats(from: Vector2, to: Vector2) -> void:
	var way := (to - from).normalized()
	var across := way.orthogonal() * (TRACK_WIDTH * 0.5)
	for i in int(from.distance_to(to) / CLEAT_STEP):
		var at := from + way * (i + 0.5) * CLEAT_STEP
		draw_line(at - across, at + across, CLEAT_COLOR, 2.0)


func _simplify_points(raw: PackedVector2Array) -> PackedVector2Array:
	var out := PackedVector2Array()
	if raw.size() < 2:
		return raw
	out.append(raw[0])
	for i in range(1, raw.size() - 1):
		var prev := out[out.size() - 1]
		var curr := raw[i]
		var nxt := raw[i + 1]
		if curr.distance_squared_to(prev) < 0.25:
			continue
		var d0 := (curr - prev).normalized()
		var d1 := (nxt - curr).normalized()
		if d0.dot(d1) < 0.9992:
			out.append(curr)
	out.append(raw[raw.size() - 1])
	return out


func _offset_polyline(pts: PackedVector2Array, offset: float) -> PackedVector2Array:
	var out := PackedVector2Array()
	var n_pts := pts.size()
	for i in n_pts:
		if i == 0:
			var t := (pts[1] - pts[0]).normalized()
			out.append(pts[0] + Vector2(-t.y, t.x) * offset)
		elif i == n_pts - 1:
			var t := (pts[n_pts - 1] - pts[n_pts - 2]).normalized()
			out.append(pts[n_pts - 1] + Vector2(-t.y, t.x) * offset)
		else:
			var t0 := (pts[i] - pts[i - 1]).normalized()
			var t1 := (pts[i + 1] - pts[i]).normalized()
			var n0 := Vector2(-t0.y, t0.x)
			var n1 := Vector2(-t1.y, t1.x)
			var miter := (n0 + n1)
			if miter.length_squared() < 0.001:
				out.append(pts[i] + n0 * offset)
			else:
				miter = miter.normalized()
				var denom := maxf(miter.dot(n0), 0.35)
				out.append(pts[i] + miter * (offset * clampf(1.0 / denom, 1.0, 2.2)))
	return out
