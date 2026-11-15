extends BlastTest
## Zero-cost preview pose: spin and rigid generator motion re-pose the layer
## canvas items (O(1)) instead of rebuilding geometry or re-issuing draw
## commands.
## Regression pins for P1 (track spun twice), P2 (spin hid other changes),
## P3 (pose one frame behind), mirrored-generator pose, P8/P9 inspector.
##
## Preview state: a dead track (zero path width) drops the layer rings while
## the dots survive; seed setters rebuild the gizmo (scatter positions move).
##
## helper_outline_distribution only steers corner-anchored apportionment, so
## the inspector hides it for smooth loops and shows it for corner shapes.

const SMOOTH := [
	BulletSpawner2D.PATTERN_FROM_HELPER_CIRCLE,
	BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE,
	BulletSpawner2D.PATTERN_FROM_HELPER_HEART,
	BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER,
	BulletSpawner2D.PATTERN_FROM_HELPER_ROSE,
	BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS,
]


const CORNER := [
	BulletSpawner2D.PATTERN_FROM_HELPER_RECTANGLE,
	BulletSpawner2D.PATTERN_FROM_HELPER_SQUARE,
	BulletSpawner2D.PATTERN_FROM_HELPER_POLYGON,
	BulletSpawner2D.PATTERN_FROM_HELPER_TRIANGLE,
	BulletSpawner2D.PATTERN_FROM_HELPER_TRAPEZOID,
	BulletSpawner2D.PATTERN_FROM_HELPER_DIAMOND,
	BulletSpawner2D.PATTERN_FROM_HELPER_STAR,
]


## The preview layers of `sp` (canvas items, read as rows: kind, transform =
## the pose, parent = the generator's id, ...): dots first, then arrows.
func _layers(sp: PatternSpawner2D) -> Array:
	return sp.debug_get_preview_layers()


## Where a layer row draws: its generator's global transform times its pose.
func _drawn(row: Dictionary) -> Transform2D:
	return (instance_from_id(int(row["parent"])) as Node2D).get_global_transform() * (row["transform"] as Transform2D)


func _seg_dist(p: Vector2, a: Vector2, b: Vector2) -> float:
	var ab := b - a
	var denom := ab.length_squared()
	if denom <= 0.00000001:
		return p.distance_to(a)
	var t: float = clampf((p - a).dot(ab) / denom, 0.0, 1.0)
	return p.distance_to(a + ab * t)


func _max_dev(dots: PackedVector2Array, track: PackedVector2Array) -> float:
	var worst := 0.0
	for d in dots:
		var best := 1e30
		for k in range(track.size() - 1):
			if track[k].is_finite() and track[k + 1].is_finite():
				best = minf(best, _seg_dist(d, track[k], track[k + 1]))
		if best < 1e29:
			worst = maxf(worst, best)
	return worst


func _spinning_preview(src: int, n: int) -> BulletSpawner2D:
	var sp := make_preview_spawner(src, n)
	sp.position = Vector2(400, 300)
	sp.spin_enabled = true
	sp.spin_speed_deg_per_sec = 90.0
	return sp


func test_spin_never_rebuilds_or_redraws() -> void:
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_HEART, 1500)
	await idle(4)
	var s0: Dictionary = sp.debug_get_preview_stats()
	assert_eq(int(s0["dots_draws"]), 1, "preview drew once")
	await idle(30)
	var s1: Dictionary = sp.debug_get_preview_stats()
	assert_eq(int(s1["rebuilds"]), int(s0["rebuilds"]), "30 spinning frames: zero rebuilds")
	assert_eq(int(s1["dots_draws"]), int(s0["dots_draws"]), "30 spinning frames: zero dot redraws")
	assert_eq(int(s1["arrows_draws"]), int(s0["arrows_draws"]), "30 spinning frames: zero arrow redraws")
	var dots: Dictionary = _layers(sp)[0]
	assert_almost_eq(angle_difference((dots["transform"] as Transform2D).get_rotation(), deg_to_rad(sp.get_spin_angle_deg())), 0.0, 0.0001, "layer pose IS the current spin (P3: no one-frame lag)")


func test_pose_matches_the_volley() -> void:
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	await idle(20)
	var layer: Dictionary = _layers(sp)[0]
	var shots: Array = sp.collect_spawn_transforms()
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	assert_eq(dots.size(), shots.size())
	for i in dots.size():
		var drawn: Vector2 = _drawn(layer) * dots[i]
		assert_almost_eq(drawn, (shots[i] as Transform2D).origin, Vector2(0.05, 0.05), "dot %d drawn where bullet %d spawns" % [i, i])


func test_mirrored_generator_pose_follows_global_spin() -> void:
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	sp.scale = Vector2(-1, 1)
	await idle(20)
	var layer: Dictionary = _layers(sp)[0]
	var shots: Array = sp.collect_spawn_transforms()
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	for i in dots.size():
		assert_almost_eq(_drawn(layer) * dots[i], (shots[i] as Transform2D).origin, Vector2(0.05, 0.05), "mirrored: dot %d on its bullet" % i)


func test_rigid_parent_move_never_rebuilds() -> void:
	var ship: Node2D = add(Node2D.new())
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.set_homing_enabled(false)
	sp.set_spawn_data(H.make_volley_data(1, 0.0, 60.0))
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	sp.helper_bullets_amount = 500
	sp.show_pattern_preview = true
	sp.show_preview_during_runtime = true
	ship.add_child(sp)
	sp.set_bullet_factory(factory)
	await idle(4)
	var r0: int = sp.debug_get_preview_stats()["rebuilds"]
	for i in 20:
		ship.position += Vector2(7, 3)
		ship.rotation += 0.05
		await idle(1)
	assert_eq(int(sp.debug_get_preview_stats()["rebuilds"]), r0, "rigidly moving parent: no rebuild (canvas items ride along)")
	var layer: Dictionary = _layers(sp)[0]
	var shots: Array = sp.collect_spawn_transforms()
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	assert_almost_eq(_drawn(layer) * dots[7], (shots[7] as Transform2D).origin, Vector2(0.05, 0.05), "still exactly where the shot spawns")


func test_world_anchored_source_still_rebuilds_on_move() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 5)
	var tgt: Node2D = add(Node2D.new())
	tgt.position = Vector2(800, 0)
	sp.set_helper_aimed_target(tgt)
	await idle(4)
	var r0: int = sp.debug_get_preview_stats()["rebuilds"]
	sp.position += Vector2(0, 100)
	await idle(2)
	assert_gt(int(sp.debug_get_preview_stats()["rebuilds"]), r0, "aimed (target-dependent) pattern rebuilds when the spawner moves")


func test_spin_does_not_hide_target_moves() -> void:
	# P2: the spin branch used to return early from the dirty check.
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 5)
	var tgt: Node2D = add(Node2D.new())
	tgt.position = Vector2(800, 300)
	sp.set_helper_aimed_target(tgt)
	await idle(4)
	var r0: int = sp.debug_get_preview_stats()["rebuilds"]
	tgt.position = Vector2(400, 900)
	await idle(2)
	assert_gt(int(sp.debug_get_preview_stats()["rebuilds"]), r0, "target move detected while spinning")


func test_rebuild_mid_spin_keeps_track_under_dots() -> void:
	# P1: a rebuild during spin used to spin the track at build time AND at
	# draw time. Both snapshots are now unspun holder-local data.
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	sp.helper_star_points = 5
	await idle(23) # ~34 deg into the spin: not a multiple of the 72 deg symmetry
	sp.preview_dot_radius = sp.preview_dot_radius + 1.0 # forces a rebuild now
	await idle(1)
	assert_lt(_max_dev(sp.debug_get_preview_dot_points(), sp.debug_get_preview_track_points()), 1.0, "dots sit on the star outline after a mid-spin rebuild")


func test_inspector_refresh_signals() -> void:
	# P8: setters whose values gate other properties' visibility must emit
	# property_list_changed so the inspector refreshes.
	var sp := make_spawner()
	watch_signals(sp)
	sp.helper_flower_type = BulletPatterns2D.FLOWER_RHODONEA
	assert_signal_emit_count(sp, "property_list_changed", 1, "flower type refreshes the inspector")
	sp.homing_target_selection = BulletSpawner2D.HOMING_SELECT_RANDOM
	assert_signal_emit_count(sp, "property_list_changed", 2, "target selection refreshes the inspector")
	sp.show_pattern_preview = true
	assert_signal_emit_count(sp, "property_list_changed", 3, "preview toggle refreshes the inspector")
	sp.show_preview_during_runtime = true
	assert_signal_emit_count(sp, "property_list_changed", 4, "runtime preview toggle refreshes the inspector")


func test_layer_start_offset_hidden_outside_outline_sources() -> void:
	# P9: missing `relevant &&` guard leaked the knob into every mode.
	var sp := make_spawner(null, BulletSpawner2D.PATTERN_FROM_HELPER_GRID)
	sp.helper_outline_placement = BulletPatterns2D.OUTLINE_LAYERS
	sp.helper_outline_layer_fill = BulletPatterns2D.OUTLINE_LAYER_SEQUENTIAL
	assert_false(is_editor_visible(sp, &"helper_outline_layer_start_offset"), "hidden for GRID")
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_CIRCLE
	assert_true(is_editor_visible(sp, &"helper_outline_layer_start_offset"), "shown for an outline source in LAYERS + sequential")


func test_dead_track_drops_rings_keeps_dots() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 24)
	sp.helper_ring_radius = 120.0
	sp.helper_outline_placement = BulletPatterns2D.OUTLINE_LAYERS
	sp.helper_outline_layer_count = 3
	await idle(8)
	assert_eq(sp.debug_get_layer_rings().size(), 2, "two rings while live")
	assert_false(sp.debug_get_preview_dot_points().is_empty(), "dots present while live")
	sp.preview_path_width = 0.0
	await idle(8)
	assert_true(sp.debug_get_layer_rings().is_empty(), "rings dropped when the track dies")
	assert_false(sp.debug_get_preview_dot_points().is_empty(), "dots survive")


func test_scatter_seed_rebuilds_dots() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER, 12)
	sp.helper_scatter_burst_radius = 130.0
	sp.helper_scatter_seed = 11
	await idle(8)
	var before := sp.debug_get_preview_dot_points()
	assert_eq(before.size(), 12)
	sp.helper_scatter_seed = 77
	await idle(8)
	var after := sp.debug_get_preview_dot_points()
	assert_eq(after.size(), 12)
	var moved := false
	for i in mini(before.size(), after.size()):
		if before[i].distance_to(after[i]) > 0.5:
			moved = true
	assert_true(moved, "seeded layout refreshed the dots")


func _visible_for(src: int) -> bool:
	var sp := make_spawner()
	sp.helper_outline_placement = BulletPatterns2D.OUTLINE_ON_OUTLINE
	sp.pattern_source = src as PatternSpawner2D.PatternSource
	return is_editor_visible(sp, &"helper_outline_distribution")


func test_hidden_for_smooth_loops() -> void:
	for src in SMOOTH:
		assert_false(_visible_for(src), "distribution hidden for smooth source %d" % src)


func test_shown_for_corner_shapes() -> void:
	for src in CORNER:
		assert_true(_visible_for(src), "distribution shown for corner source %d" % src)


## Two spawners on ONE external generator each own their preview: turning
## one preview off (which deletes its holder) never deletes the other's,
## the other keeps spinning on live nodes, and each draws its own dots.
func test_spawners_sharing_a_generator_own_separate_previews() -> void:
	var gen: Node2D = add(Node2D.new())
	gen.position = Vector2(300, 200)
	var a := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	var b := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 6)
	a.set_transforms_generator(gen)
	b.set_transforms_generator(gen)
	await idle(4)
	assert_eq(a.debug_get_preview_dot_points().size(), 10, "A draws its 10 dots")
	assert_eq(b.debug_get_preview_dot_points().size(), 6, "B draws its own 6 dots")
	a.show_pattern_preview = false
	for k in 10:
		await idle(1)
	assert_eq(b.debug_get_preview_dot_points().size(), 6, "B's preview survives A turning its own off")
	assert_eq(_layers(a), [], "A's preview is down")
	var rows := _layers(b)
	assert_eq(rows.size(), 2, "B's layers still draw")
	if rows.size() == 2:
		assert_eq(int(rows[0]["parent"]), gen.get_instance_id(), "under the generator")
		assert_almost_eq(angle_difference((rows[0]["transform"] as Transform2D).get_rotation(), deg_to_rad(b.get_spin_angle_deg())), 0.0, 0.0001, "B keeps posing its live layer")


## A spawner without a runtime preview that enters the tree on a generator
## another spawner already previews never takes that live preview down.
func test_a_late_spawner_never_takes_another_spawners_preview_down() -> void:
	var gen: Node2D = add(Node2D.new())
	var b := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 6)
	b.set_transforms_generator(gen)
	await idle(4)
	assert_eq(_layers(b).size(), 2, "B draws under the generator")
	var a := BulletSpawner2D.new()
	a.set_shooting_enabled(false)
	a.set_spawn_data(H.make_volley_data(1))
	a.set_transforms_generator_path(gen.get_path())
	add(a) # A's _ready on the shared generator
	assert_eq(_layers(b).size(), 2, "B's preview survives A's _ready")
	await idle(2)
	assert_eq(b.debug_get_preview_dot_points().size(), 6, "B still draws")


## A script that clears the external generator's children (the Children
## marker source invites it) finds no preview node (the layers are canvas
## items): the spinning spawner and a muzzle-offset edit keep drawing.
func test_clearing_the_generator_children_never_touches_a_freed_preview() -> void:
	var gen: Node2D = add(Node2D.new())
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	sp.set_transforms_generator(gen)
	await idle(4)
	assert_eq(sp.debug_get_preview_dot_points().size(), 10, "preview drawn under the generator")
	for c in gen.get_children(true):
		c.free()
	sp.spawn_position_offset = Vector2(5, 0)
	assert_eq(sp.debug_get_preview_dot_points().size(), 10, "the edit rebuilt the lost preview")
	for c in gen.get_children(true):
		c.free()
	await idle(3)
	assert_eq(sp.debug_get_preview_dot_points().size(), 10, "spinning rebuilt the lost preview")
	var stats: Dictionary = sp.debug_get_preview_stats()
	assert_gt(int(stats["dots_draws"]), 0, "stats read live layers")


## A freed external generator takes its canvas item along (the layers lose
## their parent): the spawner falls back to drawing on itself (the shots'
## fallback too) and the preview draws again, spinning, without an error.
func test_a_freed_generator_moves_the_preview_to_the_spawner() -> void:
	var gen: Node2D = add(Node2D.new())
	gen.position = Vector2(300, 0)
	var sp := _spinning_preview(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	sp.set_transforms_generator(gen)
	await idle(4)
	assert_true(_layers(sp).all(func(r): return int(r["parent"]) == gen.get_instance_id()), "drawn under the generator")
	gen.free()
	await idle(3)
	var rows := _layers(sp)
	assert_eq(rows.size(), 2, "both layers draw again")
	assert_true(rows.all(func(r): return int(r["parent"]) == sp.get_instance_id()), "on the spawner now")
	assert_eq(sp.debug_get_preview_dot_points().size(), 10, "every dot")
	var shots: Array = sp.collect_spawn_transforms()
	assert_almost_eq(_drawn(rows[0]) * sp.debug_get_preview_dot_points()[3], (shots[3] as Transform2D).origin, Vector2(0.05, 0.05), "where the shot spawns")


## reset_spin_angle() re-poses the preview at once, like set_spin_angle_deg
## (a script reading the gizmo right after the call sees the new pose).
func test_reset_spin_angle_reposes_the_preview_at_once() -> void:
	var sp := make_preview_spawner()
	await idle(6)
	sp.set_spin_angle_deg(90.0)
	assert_almost_eq((_layers(sp)[0]["transform"] as Transform2D).get_rotation(), PI / 2.0, 0.0001, "posed at 90 degrees")
	sp.reset_spin_angle()
	assert_almost_eq((_layers(sp)[0]["transform"] as Transform2D).get_rotation(), 0.0, 0.0001, "back at 0 at once")


## show_pattern_preview switched on at runtime (runtime preview allowed)
## wakes the loop like show_preview_during_runtime does: marker moves keep
## refreshing the gizmo.
func test_show_pattern_preview_at_runtime_wakes_the_loop() -> void:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 60.0))
	sp.show_pattern_preview = false
	sp.show_preview_during_runtime = true
	await idle(2)
	assert_false(sp.is_processing(), "nothing to do: asleep")
	sp.show_pattern_preview = true
	assert_true(sp.is_processing(), "the preview wakes the loop")


## show_preview_during_runtime switched off at runtime takes the preview down
## (the rebuild used to bail out before removing it: it stayed drawn).
func test_runtime_preview_off_takes_the_preview_down() -> void:
	var sp := make_preview_spawner()
	await idle(6)
	assert_eq(_layers(sp).size(), 2, "drawn")
	sp.show_preview_during_runtime = false
	assert_eq(_layers(sp), [], "gone at once")
	assert_eq(sp.debug_get_preview_dot_points().size(), 0, "no dots left to read")


## A spawner that leaves the tree takes its preview off an external
## generator (it stayed drawn there once); back in the tree it rebuilds it.
## A freed spawner frees its canvas items (the runner's leak gate reports a
## leaked RID).
func test_leaving_the_tree_takes_the_preview_off_an_external_generator(how: String = use_parameters(["remove", "free"])) -> void:
	var gen: Node2D = add(Node2D.new())
	gen.position = Vector2(200, 0)
	var sp := make_preview_spawner()
	sp.set_transforms_generator(gen)
	await idle(6)
	var rows := _layers(sp)
	assert_eq(rows.size(), 2, "drawn")
	assert_true(rows.all(func(r): return int(r["parent"]) == gen.get_instance_id()), "under the generator")
	if how == "remove":
		var parent := sp.get_parent()
		parent.remove_child(sp)
		assert_eq(_layers(sp), [], "taken down with the spawner")
		await idle(1)
		parent.add_child(sp)
		await idle(6)
		rows = _layers(sp)
		assert_eq(rows.size(), 2, "back in the tree: drawn again")
		assert_true(rows.all(func(r): return int(r["parent"]) == gen.get_instance_id()), "under the generator again")
	else:
		sp.free()
		await idle(1)
		assert_true(is_instance_valid(gen), "the generator stays")


## A laser spawner's preview beams are as long in the world as its beams,
## under a scaled generator too (they used to be scaled with the holder).
func test_laser_preview_beams_keep_their_world_length_under_a_scaled_generator() -> void:
	var gen: Node2D = add(Node2D.new())
	gen.scale = Vector2(2, 2)
	var sp := LaserSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.laser_data = H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_RING
	sp.helper_bullets_amount = 4
	sp.show_pattern_preview = true
	sp.show_preview_during_runtime = true
	add(sp)
	sp.set_transforms_generator(gen)
	await idle(6)
	var arrows: Dictionary = sp.debug_get_preview_arrows()
	assert_almost_eq(float(arrows["beam_length"]) * 2.0, 200.0, 0.001, "holder-local length x the generator scale = the beam's 200 px")
	assert_almost_eq(float(arrows["beam_width"]) * 2.0, sp.laser_data.width, 0.001, "and its world width")


## A preview z-order write is a LOOKUP, not a build: it must never rename or
## free an unrelated child that merely carries the internal layer name.
func test_a_z_order_write_never_frees_a_foreign_same_named_child() -> void:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 5.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	var foreign := Node2D.new()
	foreign.name = "~BlastBulletsGrazePreview"
	sp.add_child(foreign)
	sp.set_preview_z_index(5)
	await idle(2) # a queue_free would land here
	assert_true(is_instance_valid(foreign), "a z-order write leaves a foreign child alone")


## A shot fired from user code inside a preview rebuild (the aimed target's
## get_velocity) must wear the spin: the unspun snapshot is a collect
## parameter, not shared state the nested shot could inherit.
func test_a_shot_fired_from_a_preview_rebuild_is_spun() -> void:
	var target := Node2D.new()
	target.position = Vector2(200, 0)
	add(target)
	var probe := GDScript.new()
	probe.source_code = """
extends Node2D
var action: Callable
var calls := 0
func get_velocity() -> Vector2:
	calls += 1
	if calls == 1 and action.is_valid():
		action.call()
	return Vector2.ZERO
"""
	assert_eq(probe.reload(), OK, "the probe compiles")
	target.set_script(probe)
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 4)
	sp.helper_aimed_prediction = 1.0
	sp.helper_aimed_prediction_time = 0.5
	sp.set_spin_angle_deg(45.0) # a static spin: the shot must use it
	var fired: Array = []
	sp.volley_fired.connect(func(volley: BulletVolley2D, _n: int) -> void: fired.append(volley))
	target.action = func() -> void: sp.shoot_once()
	sp.set_helper_aimed_target(target) # marks the preview dirty: its rebuild reads get_velocity
	for i in 20:
		await idle(1)
		if not fired.is_empty():
			break
	assert_eq(fired.size(), 1, "the preview rebuild fired one shot")
	var v: BulletVolley2D = fired[0]
	# Reference: the same pattern at 0 degrees (the spin is the only change).
	sp.set_spin_angle_deg(0.0)
	var unspun: Array = sp.collect_spawn_transforms()
	assert_eq(unspun.size(), v.get_amount_bullets(), "same bullet count")
	var max_gap := 0.0
	for i in v.get_amount_bullets():
		max_gap = maxf(max_gap, absf(angle_difference(v.get_bullet_transform(i).get_rotation(), unspun[i].get_rotation())))
	assert_gt(max_gap, 0.1, "the nested shot is spun (its basis carries the angle the preview snapshot dropped)")


## The drawn track's closedness is a property of the shape CLASS: loop shapes
## close their track, strips / rows / arms / rays / cones / paths stay open.
const CLOSED_SOURCES := [
	BulletSpawner2D.PATTERN_FROM_HELPER_CIRCLE,
	BulletSpawner2D.PATTERN_FROM_HELPER_SQUARE,
	BulletSpawner2D.PATTERN_FROM_HELPER_RECTANGLE,
	BulletSpawner2D.PATTERN_FROM_HELPER_TRIANGLE,
	BulletSpawner2D.PATTERN_FROM_HELPER_DIAMOND,
	BulletSpawner2D.PATTERN_FROM_HELPER_TRAPEZOID,
	BulletSpawner2D.PATTERN_FROM_HELPER_POLYGON,
	BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE,
	BulletSpawner2D.PATTERN_FROM_HELPER_RING,
	BulletSpawner2D.PATTERN_FROM_HELPER_STAR,
	BulletSpawner2D.PATTERN_FROM_HELPER_HEART,
	BulletSpawner2D.PATTERN_FROM_HELPER_STAR_POLYGON,
	BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER,
	BulletSpawner2D.PATTERN_FROM_HELPER_ROSE,
	BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS,
	BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER,
]
const OPEN_SOURCES := [
	BulletSpawner2D.PATTERN_FROM_HELPER_PATH2D,
	BulletSpawner2D.PATTERN_FROM_HELPER_AIMED,
	BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM,
	BulletSpawner2D.PATTERN_FROM_HELPER_LINE,
	BulletSpawner2D.PATTERN_FROM_HELPER_GRID,
	BulletSpawner2D.PATTERN_FROM_HELPER_LATTICE,
	BulletSpawner2D.PATTERN_FROM_HELPER_RAIN,
	BulletSpawner2D.PATTERN_FROM_HELPER_WATERFALL,
	BulletSpawner2D.PATTERN_FROM_HELPER_WAVE,
	BulletSpawner2D.PATTERN_FROM_HELPER_FAN,
	BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR,
	BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL,
	BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL,
	BulletSpawner2D.PATTERN_FROM_HELPER_COUNTER_SPIRAL,
	BulletSpawner2D.PATTERN_FROM_HELPER_CROSS,
]


## Every source that draws a track draws exactly helper_bullets_amount dots;
## the sources needing scene input get it (aimed/corridor a target, custom a
## transform per bullet, path2d a curve).
func test_dot_count_and_track_closedness_by_source_class() -> void:
	var wrong_dots: Array = []
	var wrong_closed: Array = []
	for src in CLOSED_SOURCES + OPEN_SOURCES:
		var sp := make_preview_spawner(src, 24)
		_configure_preview_input(sp, src)
		await idle(6)
		var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
		if dots.size() != 24:
			wrong_dots.append("%d: %d dots" % [src, dots.size()])
		if sp.debug_get_preview_track_closed() != (src in CLOSED_SOURCES):
			wrong_closed.append("%d: closed=%s" % [src, sp.debug_get_preview_track_closed()])
		sp.queue_free()
	assert_eq("\n".join(wrong_dots), "", "every track source draws exactly helper_bullets_amount dots")
	assert_eq("\n".join(wrong_closed), "", "loop shapes close their track, strips/arms/cones stay open")


func _configure_preview_input(sp: BulletSpawner2D, src: int) -> void:
	if src == BulletSpawner2D.PATTERN_FROM_HELPER_AIMED or src == BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR:
		var t := Node2D.new()
		t.position = Vector2(300, -200)
		add(t)
		sp.set_helper_aimed_target(t)
	elif src == BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM:
		var list: Array = []
		for i in 24:
			list.append(Transform2D(0.01 * i, Vector2(6.0 * i, 0)))
		sp.set_helper_custom_transforms(list)
	elif src == BulletSpawner2D.PATTERN_FROM_HELPER_PATH2D:
		var path := Path2D.new()
		var curve := Curve2D.new()
		for p in [Vector2(0, 0), Vector2(100, 40), Vector2(200, -20), Vector2(320, 30)]:
			curve.add_point(p)
		path.curve = curve
		add(path)
		sp.set_helper_path2d_node(path)


## A geometry edit forces a rebuild in the middle of the spin: the fresh track
## keeps its class and every dot still sits on it (both snapshots are unspun:
## a rebuild during spin must not double-spin the track). The closed tracks
## are measured including their closing segment, which _max_dev skips.
func _max_dev_on_track(dots: PackedVector2Array, track: PackedVector2Array, closed: bool) -> float:
	var worst := 0.0
	for d in dots:
		var best := 1e30
		for k in track.size() - (0 if closed else 1):
			var a := track[k]
			var b := track[(k + 1) % track.size()]
			if a.is_finite() and b.is_finite():
				best = minf(best, _seg_dist(d, a, b))
		if best < 1e29:
			worst = maxf(worst, best)
	return worst


func test_a_mid_spin_rebuild_keeps_the_dots_on_a_closed_and_an_open_track() -> void:
	var cases := [
		[BulletSpawner2D.PATTERN_FROM_HELPER_STAR, true],
		[BulletSpawner2D.PATTERN_FROM_HELPER_WAVE, false],
	]
	for row in cases:
		var sp := _spinning_preview(row[0], 24)
		await idle(23) # ~34 deg into the 90 deg/s spin: not a symmetry angle
		if row[0] == BulletSpawner2D.PATTERN_FROM_HELPER_STAR:
			sp.helper_star_points = 5
		else:
			sp.helper_wave_waves = 3.0
		await idle(1)
		assert_eq(sp.debug_get_preview_dot_points().size(), 24, "source %d still draws every dot" % row[0])
		assert_eq(sp.debug_get_preview_track_closed(), row[1], "source %d keeps its track class after the rebuild" % row[0])
		assert_lt(_max_dev_on_track(sp.debug_get_preview_dot_points(), sp.debug_get_preview_track_points(), row[1]), 1.0, "source %d: every dot sits on the freshly rebuilt track" % row[0])


## The despawn-bounds preview and the laser debug overlay are found the same
## way as the graze rings: a pure lookup (a z-order write, a despawn setter
## while the preview is off) must never rename or free a foreign child that
## carries their internal name (both freed it).
func test_a_factory_lookup_never_frees_a_foreign_same_named_child(layer: String = use_parameters(["~BlastBulletsDespawnPreview", "~BlastBulletsLaserDebug"])) -> void:
	var foreign := Node2D.new()
	foreign.name = layer
	factory.add_child(foreign)
	if layer == "~BlastBulletsDespawnPreview":
		factory.despawn_bounds_preview_z_index = -3
		factory.despawn_bounds_enabled = false
	else:
		factory.set_debugger_z_index(7)
	await idle(2) # a queue_free would land here
	assert_true(is_instance_valid(foreign), "a lookup leaves a foreign child alone")
	assert_eq(str(foreign.name), layer, "and its name")


## A rebuild inside a shoot_from (or emitter) shot - a shot handler edits a
## knob - draws where the generator is, never at the shot's pose: the dirty
## checks compare the real generator, so the gizmo stuck at the shot pose.
## Both spawner types.
func test_a_rebuild_inside_a_posed_shot_draws_at_the_generator(cls: String = use_parameters(["BulletSpawner2D", "LaserSpawner2D"])) -> void:
	var sp: PatternSpawner2D
	if cls == "BulletSpawner2D":
		sp = make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 8)
		sp.pre_shoot.connect(func(_v, _n) -> void: sp.helper_ring_radius = 70.0)
	else:
		var ls := LaserSpawner2D.new()
		ls.set_shooting_enabled(false)
		ls.laser_data = H.make_laser(0.0, 0.0, 0.1, 0.0)
		ls.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_RING
		ls.helper_bullets_amount = 8
		ls.show_preview_during_runtime = true
		add(ls)
		ls.set_bullet_factory(factory)
		ls.laser_fired.connect(func(_l, _n) -> void: ls.helper_ring_radius = 70.0)
		sp = ls
	sp.position = Vector2(100, 100)
	sp.helper_ring_radius = 90.0
	await idle(8)
	assert_true(sp.shoot_from(Transform2D(0.0, Vector2(700, 400)), 0.0), "the posed shot fires")
	await idle(4)
	var layer: Dictionary = _layers(sp)[0]
	var shots: Array = sp.collect_spawn_transforms()
	var dots: PackedVector2Array = sp.debug_get_preview_dot_points()
	assert_eq(dots.size(), shots.size(), "a dot per bullet")
	for i in mini(dots.size(), shots.size()):
		assert_almost_eq(_drawn(layer) * dots[i], (shots[i] as Transform2D).origin, Vector2(0.05, 0.05), "dot %d drawn where bullet %d spawns" % [i, i])


## A broken generator transform draws nothing in the preview, silently (like
## the shot fires nothing): it reported the marker error once per frame from
## a spawner that never fired.
func test_a_non_finite_generator_never_makes_the_preview_report_every_frame() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 6)
	await idle(6)
	sp.rotation = NAN
	await idle(8)
	expect_no_errors()
	sp.rotation = 0.0
	await idle(4)
	assert_eq(sp.debug_get_preview_dot_points().size(), 6, "drawn again once the transform is finite")
