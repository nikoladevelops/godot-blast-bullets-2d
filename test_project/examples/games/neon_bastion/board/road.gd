@tool
extends Path2D
## The toy railway the creeps follow: a Path2D (edit its curve in the editor)
## with a recessed slate-iron trench (Line2D children behind the parent) and
## timber sleepers + twin satin-brass rails drawn along the curve.

const SLEEPER_STEP_PX := 16.0
const SLEEPER_HALF_WIDTH := 22.5
const RAIL_OFFSET_PX := 16.5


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
	if curve == null:
		return
	var length := curve.get_baked_length()
	if length <= 1.0:
		return

	# 1. Cross-tie sleepers recessed inside the track bed.
	var d := 10.0
	while d <= length - 10.0:
		var p := curve.sample_baked(d)
		var p0 := curve.sample_baked(maxf(d - 4.0, 0.0))
		var p1 := curve.sample_baked(minf(d + 4.0, length))
		var v0 := (p - p0).normalized()
		var v1 := (p1 - p).normalized()
		if v0.length_squared() > 0.5 and v1.length_squared() > 0.5 and v0.dot(v1) > 0.85:
			var tan_v := (p1 - p0).normalized()
			var n := Vector2(-tan_v.y, tan_v.x)
			draw_line(p - n * (SLEEPER_HALF_WIDTH + 1.2), p + n * (SLEEPER_HALF_WIDTH + 1.2), Color(0.04, 0.05, 0.07, 0.72), 7.4)
			draw_line(p - n * SLEEPER_HALF_WIDTH, p + n * SLEEPER_HALF_WIDTH, Color(0.24, 0.19, 0.14, 0.96), 5.0)
			# Small iron rail-chair plates under each rail.
			for side: float in [-1.0, 1.0]:
				var c := p + n * (side * RAIL_OFFSET_PX)
				draw_line(c - n * 2.8, c + n * 2.8, Color(0.42, 0.32, 0.18, 0.9), 3.6)
		d += SLEEPER_STEP_PX

	# 2. Simplified polyline for crisp mitered satin-brass rails.
	var simplified := _simplify_points(curve.get_baked_points())
	if simplified.size() < 2:
		return

	for side: float in [-RAIL_OFFSET_PX, RAIL_OFFSET_PX]:
		var rail := _offset_polyline(simplified, side)
		draw_polyline(rail, Color(0.04, 0.05, 0.07, 0.86), 5.6, true)
		draw_polyline(rail, Color(0.68, 0.50, 0.22, 0.98), 3.2, true)
		draw_polyline(rail, Color(0.88, 0.72, 0.38, 0.86), 1.2, true)

	# 3. Brass tie-plates at sharp corners.
	for i in range(1, simplified.size() - 1):
		var a := (simplified[i] - simplified[i - 1]).normalized()
		var b := (simplified[i + 1] - simplified[i]).normalized()
		if a.dot(b) < 0.85:
			draw_circle(simplified[i], 4.0, Color(0.48, 0.36, 0.17, 0.75))
			draw_circle(simplified[i], 1.8, Color(0.82, 0.66, 0.34, 0.85))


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
