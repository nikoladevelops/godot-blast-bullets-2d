extends BlastTest
## Invariant 4 for EVERY pattern source: the preview's base track is drawn
## where the bullets sit. Each preview dot (holder space, the same pipeline as
## the volley) must lie on the drawn track within 1.5 px times pattern_scale
## (dense sweeps are sampled at a fixed density in pattern space). Runs split on INF separators; a run closes only
## when it is the sole run and the track is flagged closed. Checked at two
## amounts (an odd one leaves partial rows and arms) and two generator poses
## (identity, then rotated + pattern-scaled, so marker-local and global
## tracks are both exercised). Children/Self draw no track; Scatter's track is
## the extent ring of its burst disc (dots inside); jittered rain/waterfall
## dots stay within the jitter box of their row.

const TOL := 1.5
const POSED_SCALE := 1.5
const AMOUNTS := [24, 7]


func _configure(sp: BulletSpawner2D, src: int) -> void:
	if src == BulletSpawner2D.PATTERN_FROM_HELPER_AIMED or src == BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR:
		var t := Node2D.new()
		t.position = Vector2(300, -200)
		add(t)
		sp.set_helper_aimed_target(t)
	elif src == BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM:
		sp.set_helper_custom_transforms([Transform2D(0.3, Vector2(10, 0)), Transform2D(-0.2, Vector2(0, 25)), Transform2D(1.0, Vector2(-15, -5))])
	elif src == BulletSpawner2D.PATTERN_FROM_HELPER_PATH2D:
		var path := Path2D.new()
		var c := Curve2D.new()
		for p in [Vector2(0, 0), Vector2(100, 40), Vector2(200, -20), Vector2(320, 30)]:
			c.add_point(p)
		path.curve = c
		add(path)
		sp.set_helper_path2d_node(path)


func _runs(track: PackedVector2Array, closed: bool) -> Array:
	var runs: Array = []
	var cur := PackedVector2Array()
	for p in track:
		if not p.is_finite():
			if not cur.is_empty():
				runs.append(cur)
			cur = PackedVector2Array()
			continue
		cur.append(p)
	if not cur.is_empty():
		runs.append(cur)
	if closed and runs.size() == 1 and (runs[0] as PackedVector2Array).size() > 2:
		var loop: PackedVector2Array = runs[0] # packed arrays copy: write it back
		loop.append(loop[0])
		runs[0] = loop
	return runs


func _seg_dist(p: Vector2, a: Vector2, b: Vector2) -> float:
	var ab := b - a
	var t := 0.0
	if ab.length_squared() > 1e-12:
		t = clampf((p - a).dot(ab) / ab.length_squared(), 0.0, 1.0)
	return p.distance_to(a + ab * t)


func _worst(dots: PackedVector2Array, runs: Array) -> float:
	var worst := 0.0
	for d in dots:
		var best := INF
		for run in runs:
			var r: PackedVector2Array = run
			if r.size() == 1:
				best = minf(best, d.distance_to(r[0]))
			for i in r.size() - 1:
				best = minf(best, _seg_dist(d, r[i], r[i + 1]))
		worst = maxf(worst, best)
	return worst


func _measure(src: int, amount: int, posed: bool, jitter := 0.0, knobs := {}) -> Dictionary:
	var sp := make_preview_spawner(src, amount)
	sp.helper_rain_jitter = jitter
	sp.helper_waterfall_jitter = jitter
	for k in knobs:
		assert_true(k in sp, "knob %s exists (set() ignores unknown names)" % k)
		sp.set(k, knobs[k])
		assert_eq(sp.get(k), knobs[k], "knob %s accepted" % k)
	if posed:
		sp.rotation = 0.7
		sp.pattern_scale = POSED_SCALE
	_configure(sp, src)
	await idle(6)
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	var track: PackedVector2Array = sp.debug_get_preview_track_points()
	var runs := _runs(track, sp.debug_get_preview_track_closed())
	var out := {"dots": dots, "track": track, "runs": runs, "worst": _worst(dots, runs) if not runs.is_empty() else -1.0}
	sp.queue_free()
	return out


func test_every_source_draws_its_track_under_its_bullets() -> void:
	var problems: Array = []
	var measured := 0
	for s in BulletPatterns2D.get_shapes():
		var src: int = s["id"]
		if src == BulletSpawner2D.PATTERN_FROM_CHILDREN or src == BulletSpawner2D.PATTERN_FROM_SELF or src == BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER:
			continue
		for amount in AMOUNTS:
			for posed in [false, true]:
				var m: Dictionary = await _measure(src, amount, posed)
				measured += 1
				if (m["dots"] as PackedVector2Array).is_empty() or (m["runs"] as Array).is_empty():
					problems.append("%s (amount %d, posed %s): %d dots, %d track points" % [s["name"], amount, posed, (m["dots"] as PackedVector2Array).size(), (m["track"] as PackedVector2Array).size()])
				elif float(m["worst"]) > TOL * (POSED_SCALE if posed else 1.0):
					problems.append("%s (amount %d, posed %s): a dot sits %.2f px off the track" % [s["name"], amount, posed, m["worst"]])
	assert_eq(measured, 30 * AMOUNTS.size() * 2, "30 track-drawing sources x 2 amounts x 2 poses")
	assert_eq(problems, [], "every preview dot lies on its drawn track")


func test_children_and_self_draw_no_track() -> void:
	for src in [BulletSpawner2D.PATTERN_FROM_CHILDREN, BulletSpawner2D.PATTERN_FROM_SELF]:
		var m: Dictionary = await _measure(src, 4, false)
		assert_eq((m["dots"] as PackedVector2Array).size(), 1, "one dot at the generator (source %d)" % src)
		assert_true((m["track"] as PackedVector2Array).is_empty(), "no track (source %d)" % src)


func test_scatter_dots_stay_inside_the_drawn_burst_ring() -> void:
	for posed in [false, true]:
		var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER, 24, posed)
		var ring: PackedVector2Array = m["track"]
		var center := Vector2.ZERO
		for p in ring:
			center += p
		center /= ring.size()
		var radius := 0.0
		for p in ring:
			radius = maxf(radius, p.distance_to(center))
		for d in m["dots"]:
			assert_lte((d as Vector2).distance_to(center), radius + 0.5, "every scatter dot inside the ring (posed %s)" % posed)


func test_jittered_rain_and_waterfall_stay_within_the_jitter_of_their_row() -> void:
	for src in [BulletSpawner2D.PATTERN_FROM_HELPER_RAIN, BulletSpawner2D.PATTERN_FROM_HELPER_WATERFALL]:
		var m: Dictionary = await _measure(src, 24, false, 6.0)
		# Each axis jitters by up to 6 px: at most 6 * sqrt(2) off the row.
		assert_lte(float(m["worst"]), 6.0 * sqrt(2.0) + 0.01, "source %d dots within the jitter box" % src)


## Waterfall rows past the columns x rows capacity repeat their stagger
## phase (row % rows, so the curtain grows seamlessly). The preview track
## must use the same phase, or the overflow rows draw off their bullets.
func test_waterfall_overflow_rows_stay_on_their_track() -> void:
	var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_WATERFALL, 24, false, 0.0,
			{"helper_waterfall_columns": 3, "helper_waterfall_rows": 2})
	assert_lte(float(m["worst"]), TOL, "overflow rows sit on the drawn track")


## Knob settings where a sampler once drifted from its generator (each curve
## now has ONE shared formula in patterns/pattern_curves2d.hpp).
const VARIANTS := [
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 0}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 1, "helper_flower_inner_radius_scale": 0.3}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 3}],
	# Roller == radius pins the hypotrochoid centre: a circle of radius pen.
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 3, "helper_flower_radius": 140.0, "helper_flower_spiro_roller": 140.0, "helper_flower_spiro_pen": 60.0}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 4, "helper_flower_super_lobes": 7.0, "helper_flower_super_fullness": 0.6}],
	# 1:1 at phase 0 is a back-and-forth line: an OPEN run.
	[BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS, {"helper_lissajous_freq_x": 1.0, "helper_lissajous_freq_y": 1.0, "helper_lissajous_phase": 0.0}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS, {"helper_lissajous_freq_x": 3.0, "helper_lissajous_freq_y": 2.0, "helper_lissajous_phase": 0.4}],
	# Odd petal counts close after half a turn.
	[BulletSpawner2D.PATTERN_FROM_HELPER_ROSE, {"helper_rose_petals": 5, "helper_rose_lobe_sharpness": 2.0}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_HEART, {"helper_heart_size": 90.0, "helper_heart_base_rotation": 0.6}],
	# Formula pairs computed at different precision on the two sides (the
	# generator in float, the sampler in double, or vice versa): they must
	# still agree far below a pixel.
	[BulletSpawner2D.PATTERN_FROM_HELPER_RING, {"helper_ring_arc": TAU - 0.05}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_RING, {"helper_ring_arc": -TAU, "helper_ring_y_scale": 0.6}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 4, "helper_flower_inner_radius_scale": 0.9995}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, {"helper_flower_type": 0, "helper_flower_petal_spread": 1.7}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_ROSE, {"helper_rose_petals": 7, "helper_rose_base_rotation": 1.1}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_WATERFALL, {"helper_waterfall_columns": 7, "helper_waterfall_rows": 5, "helper_waterfall_stagger": 0.37, "helper_waterfall_rain_direction": Vector2(0.3, 1.0)}],
	[BulletSpawner2D.PATTERN_FROM_HELPER_RAIN, {"helper_rain_drop_spacing": 37.0, "helper_rain_direction": Vector2(-0.4, 1.0)}],
]


func test_curve_variants_draw_their_track_under_their_bullets() -> void:
	var problems: Array = []
	for row in VARIANTS:
		for posed in [false, true]:
			var m: Dictionary = await _measure(row[0], 24, posed, 0.0, row[1])
			if (m["runs"] as Array).is_empty():
				problems.append("%s posed %s: no track" % [row[1], posed])
			elif float(m["worst"]) > TOL * (POSED_SCALE if posed else 1.0):
				problems.append("%s posed %s: a dot sits %.2f px off the track" % [row[1], posed, m["worst"]])
	assert_eq("\n".join(problems), "", "every curve variant draws the curve its bullets sit on")


func test_phyllotaxis_dots_stay_inside_the_drawn_disc_rim() -> void:
	# A Vogel disc has no outline curve: the track is its rim, dots fill it.
	for posed in [false, true]:
		var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, 24, posed, 0.0, {"helper_flower_type": 2})
		var rim: PackedVector2Array = m["track"]
		assert_gt(rim.size(), 2, "a rim is drawn (posed %s)" % posed)
		var center := Vector2.ZERO
		for p in rim:
			center += p
		center /= rim.size()
		var radius := 0.0
		for p in rim:
			radius = maxf(radius, p.distance_to(center))
		for d in m["dots"]:
			assert_lte((d as Vector2).distance_to(center), radius + 0.5, "every phyllotaxis dot inside the rim (posed %s)" % posed)


func test_a_far_aimed_target_draws_the_full_cone_arc() -> void:
	# The tip arc gets one segment per 8 px (8..64): a target far enough to
	# overflow an int (1e11 px) still draws the full 64, never the floor.
	var counts: Array = []
	for far in [Vector2(4000, 0), Vector2(1e11, 0)]:
		var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 5)
		sp.helper_aimed_spread = 1.0
		var t: Node2D = add(Node2D.new())
		t.position = far
		sp.set_helper_aimed_target(t)
		await idle(6)
		counts.append(sp.debug_get_preview_track_points().size())
	assert_gt(counts[0], 64, "a near target draws the full arc")
	assert_eq(counts[1], counts[0], "a far target too: %s" % [counts])


func test_a_huge_outline_track_keeps_the_densest_sweep() -> void:
	# One sample per 8 px of perimeter (32..256): a perimeter past the int
	# range (radius 1e10) still sweeps the densest 256, never the floor.
	var near: int = (BulletPatterns2D.helper_sample_outline_circle(1e4)["points"] as PackedVector2Array).size()
	var far: int = (BulletPatterns2D.helper_sample_outline_circle(1e10)["points"] as PackedVector2Array).size()
	assert_gte(near, 256, "a big circle sweeps the densest track")
	assert_eq(far, near, "a huge one too")
	var ring_near: int = (BulletPatterns2D.helper_sample_outline_ring(1e4, TAU, 1.0, 0.0)["points"] as PackedVector2Array).size()
	var ring_far: int = (BulletPatterns2D.helper_sample_outline_ring(1e10, TAU, 1.0, 0.0)["points"] as PackedVector2Array).size()
	assert_eq(ring_far, ring_near, "the ring track too")


## A corridor door as wide as the wall (or wider) is clamped to half the
## width by the generator; the track draws that clamped door too, under the
## bullets, instead of vanishing.
func test_a_corridor_door_wider_than_the_wall_draws_the_clamped_track() -> void:
	for posed in [false, true]:
		var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR, 24, posed, 0.0, {"helper_corridor_width": 200.0, "helper_corridor_gap_width": 300.0})
		assert_false((m["dots"] as PackedVector2Array).is_empty(), "posed %s: bullets drawn" % posed)
		assert_eq((m["runs"] as Array).size(), 2, "posed %s: two strips beside the clamped door" % posed)
		if not (m["runs"] as Array).is_empty():
			assert_lte(float(m["worst"]), TOL * (POSED_SCALE if posed else 1.0), "posed %s: every dot on the track" % posed)


## Grid rows_per_column near INT_MAX overflowed the sampler's
## (amount + rows_per_column - 1) int math once: columns_amount wrapped to 0
## and the track vanished while the generator (float ceil) fills one column.
func test_grid_rows_per_column_near_int_max_still_draws_its_track() -> void:
	var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_GRID, 24, false, 0.0, {"helper_grid_rows_per_column": 2147483647})
	assert_false((m["dots"] as PackedVector2Array).is_empty(), "bullets drawn")
	assert_false((m["runs"] as Array).is_empty(), "the track exists")
	assert_lte(float(m["worst"]), TOL, "every dot on the track")


## A lattice/waterfall product past the grid-slot limit fires no bullets
## (dispatch guard), so the preview must draw neither dots nor a track. The
## sampler once ignored the guard and swept columns x rows points anyway.
func test_a_refused_grid_product_draws_no_track() -> void:
	var cases := [
		[BulletSpawner2D.PATTERN_FROM_HELPER_LATTICE, {"helper_lattice_columns": 300, "helper_lattice_rows": 300}],
		[BulletSpawner2D.PATTERN_FROM_HELPER_WATERFALL, {"helper_waterfall_columns": 300, "helper_waterfall_rows": 300}],
	]
	for row in cases:
		var m: Dictionary = await _measure(row[0], 24, false, 0.0, row[1])
		assert_true((m["dots"] as PackedVector2Array).is_empty(), "%s: no bullets fire" % row[1])
		assert_true((m["track"] as PackedVector2Array).is_empty(), "%s: no track drawn" % row[1])


## An arms knob far past the bullet count once made the spiral sampler run
## arms x amount iterations and draw one INF separator per arm, empty or not.
## Only arms that hold a bullet may draw a strip.
func test_a_spiral_arm_count_past_the_bullets_draws_only_its_strips() -> void:
	var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, 24, false, 0.0, {"helper_multispiral_arms": 100000})
	var track: PackedVector2Array = m["track"]
	assert_false((m["runs"] as Array).is_empty(), "the track exists")
	assert_lte(track.size(), 24 + 24, "one point per bullet + one separator per drawn strip")
	assert_lte(float(m["worst"]), TOL, "every dot on the track")


## The worst knob combination used to sweep 6.4e9 points: each side caps at
## the grid-slot limit (80000), so the product guard refuses it. The rebuild
## must finish instantly and draw nothing, never freeze the editor.
func test_extreme_grid_dimensions_never_freeze_the_preview() -> void:
	var cases := [
		[BulletSpawner2D.PATTERN_FROM_HELPER_LATTICE, {"helper_lattice_columns": 80000, "helper_lattice_rows": 80000}],
		[BulletSpawner2D.PATTERN_FROM_HELPER_WATERFALL, {"helper_waterfall_columns": 80000, "helper_waterfall_rows": 80000}],
	]
	for row in cases:
		var started := Time.get_ticks_msec()
		var m: Dictionary = await _measure(row[0], 24, false, 0.0, row[1])
		assert_true((m["track"] as PackedVector2Array).is_empty(), "%s: a refused product draws nothing" % row[1])
		assert_lt(float(Time.get_ticks_msec() - started), time_budget_ms(3000.0), "%s: the rebuild stays instant" % row[1])


## arms near INT_MAX (the knob allows it): the sampler must stay O(amount),
## like the generator, not O(arms x amount).
func test_an_extreme_spiral_arm_count_never_freezes_the_preview() -> void:
	var started := Time.get_ticks_msec()
	var m: Dictionary = await _measure(BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, 24, false, 0.0, {"helper_multispiral_arms": 2147483647})
	assert_lt(float(Time.get_ticks_msec() - started), time_budget_ms(3000.0), "the rebuild stays instant")
	assert_false((m["runs"] as Array).is_empty(), "the track exists")
	assert_lte(float(m["worst"]), TOL, "every dot on the track")


## The spawner's node scale (uniform and not) scales dots and track alike.
func test_a_node_scaled_spawner_draws_its_track_under_its_bullets() -> void:
	var problems: Array = []
	for scl in [Vector2(2, 2), Vector2(2, 0.5)]:
		for s in BulletPatterns2D.get_shapes():
			var src: int = s["id"]
			if src == BulletSpawner2D.PATTERN_FROM_CHILDREN or src == BulletSpawner2D.PATTERN_FROM_SELF or src == BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER:
				continue
			var sp := make_preview_spawner(src, 24)
			sp.helper_rain_jitter = 0.0
			sp.helper_waterfall_jitter = 0.0
			sp.scale = scl
			sp.rotation = 0.7
			_configure(sp, src)
			await idle(6)
			var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
			var runs := _runs(sp.debug_get_preview_track_points(), sp.debug_get_preview_track_closed())
			if dots.is_empty() or runs.is_empty():
				problems.append("%s (scale %s): %d dots, %d runs" % [s["name"], scl, dots.size(), runs.size()])
			else:
				var worst := _worst(dots, runs)
				if worst > TOL:
					problems.append("%s (scale %s): a dot sits %.2f px off the track" % [s["name"], scl, worst])
			sp.queue_free()
			await idle(1)
	assert_eq(problems, [], "node scale moves dots and track together")



## A knob may legally hold 0 (a radius of 0 stacks the bullets on the
## marker) where a public helper_sample_outline_* sampler refuses: the
## preview then draws no track, silently. It pushed the sampler's error on
## every rebuild while the shot fired fine. Every source x every numeric
## helper knob the setter accepts at 0: the preview reports nothing the shot
## path does not report itself.
func test_a_legal_zero_knob_never_makes_the_preview_report_an_error(src: int = use_parameters(range(BulletSpawner2D.PATTERN_FROM_LAST))) -> void:
	var probe_sp := make_preview_spawner(src, 8)
	var knobs := []
	for p in probe_sp.get_property_list():
		var n := str(p["name"])
		if n.begins_with("helper_") and p["type"] in [TYPE_INT, TYPE_FLOAT, TYPE_VECTOR2] and (p["usage"] & PROPERTY_USAGE_EDITOR):
			knobs.append(n)
	probe_sp.queue_free()
	await idle(1)
	var problems := []
	for knob in knobs:
		var sp := make_preview_spawner(src, 8)
		await idle(2)
		var zero: Variant = type_convert(0, typeof(sp.get(knob)))
		var start := get_errors().size()
		sp.set(knob, zero)
		var accepted: bool = sp.get(knob) == zero
		var shot_from := get_errors().size()
		sp.collect_spawn_transforms()
		var shot_to := get_errors().size()
		await idle(6) # the preview rebuilds
		var errs := get_errors()
		var shot_texts := []
		for i in range(shot_from, shot_to):
			shot_texts.append(str(errs[i].code))
		for i in range(start, errs.size()):
			var text := str(errs[i].code)
			if accepted and (i < shot_from or i >= shot_to) and not errs[i].is_push_warning() and not (text in shot_texts):
				problems.append("%s = 0: %s" % [knob, text])
		for i in range(start, errs.size()):
			errs[i].handled = true # the shot path's own reports are its knobs' contract, pinned elsewhere
		sp.queue_free()
		await idle(1)
	gut.p("source %d: %d knobs" % [src, knobs.size()]) # Children/Self have none
	assert_eq("\n".join(problems), "", "source %d: the preview reports only what the shot reports" % src)


## A legal knob state the generator itself refuses (Fill Inside with no room,
## a zero radius or arc under Fill Inside, wall gaps covering the wall) draws
## no preview, silently: the editor printed the generator's error on every
## rebuild (one per frame while a slider is dragged). The shot still reports.
func test_a_refusing_generator_keeps_the_preview_silent(case: int = use_parameters([0, 1, 2, 3])) -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 8)
	await idle(2)
	var shot_error := ""
	match case:
		0:
			sp.helper_outline_placement = BulletPatterns2D.OUTLINE_FILL_INSIDE
			for margin in [200.0, 201.0, 202.0, 203.0]: # a slider drag: one rebuild per write
				sp.helper_outline_fill_margin = margin
				await idle(2)
			shot_error = "helper_generate_transforms_ring: fill inside found no room for bullets (fill_margin too large for the shape?)."
		1:
			sp.helper_ring_radius = 0.0
			sp.helper_outline_placement = BulletPatterns2D.OUTLINE_FILL_INSIDE
			shot_error = "helper_generate_transforms_ring: fill inside needs a usable loop interior (degenerate outline)."
		2:
			sp.helper_ring_arc = 0.0
			sp.helper_outline_placement = BulletPatterns2D.OUTLINE_FILL_INSIDE
			shot_error = "helper_generate_transforms_ring: fill inside needs a usable loop interior (degenerate outline)."
		3:
			sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE
			sp.helper_ellipse_mode = BulletPatterns2D.ELLIPSE_WALL
			sp.helper_ellipse_gap_count = 64
			sp.helper_ellipse_gap_width = 60.0
			shot_error = "helper_generate_transforms_ellipse: the gaps cover the whole wall (lower gap_width or gap_count)."
	await idle(6) # the preview rebuilds
	expect_no_errors()
	assert_eq(sp.debug_get_preview_dot_points().size(), 0, "nothing drawn")
	assert_eq(sp.collect_spawn_transforms().size(), 0, "the shot path refuses too")
	expect_error_sequence([shot_error])
