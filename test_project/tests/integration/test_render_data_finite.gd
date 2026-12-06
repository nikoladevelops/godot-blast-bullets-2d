extends BlastTest
## What the plugin hands the GPU is always sane: every float of every MultiMesh
## buffer it owns (bullet volleys, effect and trail shards, the collision
## debugger), every laser body vertex and every laser look pose is finite, in
## the demo's own setups (hit and kill sparks, the test lab's reflecting
## Lock On laser against a body, the collision debugger) and under hostile
## input (1e30 velocities, 8e35 teleports, rejected NaN/INF writes, huge
## shapes). Ordinary play also stays inside +-1e6 px. A non-finite vertex is
## what a GPU driver may hang on (a session crash once followed a GPU hang:
## the plugin's data was proven clean). The chaos fuzz runs the same check
## after every step (render_data_problems).

const SANE := 1.0e6
# The test lab's player bullet effects (test_lab/player/player_data_node.gd).
const HIT_SPARK := preload("res://test_lab/effects/player_hit_spark_effect.tres")
const KILL_SPARK := preload("res://test_lab/effects/player_kill_spark_effect.tres")
const MUZZLE_FLASH := preload("res://test_lab/effects/muzzle_flash_effect.tres")


## The test lab's reflecting Lock On laser, saved as a fixture: a test never
## reads the hand-edited benchmark scene (it may differ from the committed one).
func _benchmark_laser() -> LaserData2D:
	return load("res://tests/scenes/test_lab_laser.tres") as LaserData2D


func test_the_demo_setups_hand_the_gpu_sane_data() -> void:
	handle_events(factory)
	factory.is_debugger_enabled = true
	var wall := make_wall(Vector2(400, 0), Vector2(40, 400), 5) # layers 1 and 3: a laser wall and a bullet target
	await idle(2)
	var d := H.make_volley_data(8, 600.0, 3.0)
	d.collision_mask = 4
	d.monitorable = true
	d.effect_layers = [HIT_SPARK, KILL_SPARK, MUZZLE_FLASH]
	var problems: Array = []
	for shot in 6:
		factory.spawn_volley(d)
		for k in 8:
			await physics(1)
			problems.append_array(render_data_problems(factory, SANE))
	var laser_data := _benchmark_laser()
	assert_not_null(laser_data, "the test lab's laser data")
	var t: Array[Transform2D] = [Transform2D(0.3, Vector2.ZERO)]
	var laser := factory.spawn_laser(laser_data, t)
	laser.set_beam_target(0, wall)
	for k in 90:
		await physics(1)
		problems.append_array(render_data_problems(factory, SANE))
	assert_eq(problems.slice(0, 5), [], "sparks, the reflecting laser and the debugger stay finite and on screen")
	factory.is_debugger_enabled = false


func test_hostile_input_never_reaches_the_gpu_as_nan_or_inf() -> void:
	handle_events(factory)
	factory.is_debugger_enabled = true
	var d := H.make_volley_data(6, 1.0e30, 3.0)
	d.effect_layers = [KILL_SPARK]
	var circle := CircleShape2D.new()
	circle.radius = 1.0e6
	d.collision_shape = circle
	var v := factory.spawn_volley(d)
	v.teleport_bullet(1, Vector2(8e35, -8e35))
	v.bullet_set_velocity(2, Vector2(1e38, -1e38))
	v.bullet_set_velocity(3, Vector2(NAN, 0))
	v.teleport_bullet(4, Vector2(INF, 0))
	v.set_bullet_scale(5, Vector2(NAN, 1))
	expect_error_sequence([
		"bullet_set_velocity: new_velocity magnitude is too large to hold (its square overflows), keeping the old value.",
		"bullet_set_velocity: new_velocity must be finite.",
		"teleport_bullet: new_global_pos must be finite (NaN/Inf is rejected).",
		"set_bullet_scale: new_scale must be finite and non-zero on both axes, keeping the old scale.",
	])
	var problems: Array = []
	for k in 20:
		await physics(1)
		problems.append_array(render_data_problems(factory, INF))
	assert_eq(problems.slice(0, 5), [], "finite everywhere, however far the bullets went")
	factory.is_debugger_enabled = false


## Laser looks that overflow when combined (each setter accepts its own
## finite value): width x body_width_scale past what a float holds, a
## subnormal width, a huge length, a huge warning width while charging, and a
## tiled body scrolled at the largest speed a real_t holds (its product with
## the laser's own clock overflows: body_scroll_speed accepts every value that
## fits a float, so ~1.1 s of scroll turns the UV INF). The body strip, its
## UVs and the warning line stay finite (the body is clamped or not drawn);
## NaN vertices once reached canvas_item_add_triangle_array.
func test_overflowing_laser_looks_never_hand_the_gpu_nan() -> void:
	handle_events(factory)
	var cases: Array = []
	var wide := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	wide.width = 12.0
	wide.body_width_scale = 1.0e38
	cases.append(wide)
	var thin := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	thin.width = 1.0e-40
	cases.append(thin)
	var far := H.make_laser(0.0, 0.0, 0.0, 0.0, 3.0e38)
	cases.append(far)
	var warn := H.make_laser(1.0, 0.0, 0.0, 0.0, 200.0)
	warn.warning_width = 1.0e38
	cases.append(warn)
	var scrolled := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	scrolled.body_frames = H.make_sprite_frames()
	scrolled.body_mode = LaserData2D.BODY_TILE
	scrolled.body_scroll_speed = 3.4e38 # the largest scale a real_t holds (the setter refuses more)
	cases.append(scrolled)
	var problems: Array = []
	var tiled_uvs := 0
	for d in cases:
		var l := factory.spawn_laser(d, [Transform2D.IDENTITY] as Array[Transform2D])
		step_factory(18, 1.0 / 16.0) # 1.125 s: the scroll speed x the clock overflows real_t
		var mesh: Dictionary = l.debug_get_body_mesh(1.0)
		for p in (mesh["points"] as PackedVector2Array):
			if not p.is_finite():
				problems.append("width %s scale %s length %s: vertex %s" % [d.width, d.body_width_scale, d.length, p])
				break
		var uvs: PackedVector2Array = mesh["uvs"]
		for uv in uvs:
			if not uv.is_finite():
				problems.append("width %s scale %s body_mode %d: uv %s" % [d.width, d.body_width_scale, d.body_mode, uv])
				break
		if d.body_mode == LaserData2D.BODY_TILE:
			tiled_uvs += uvs.size()
		problems.append_array(render_data_problems(factory, INF))
		l.end_laser(false)
		step_factory(1, 1.0 / 16.0)
	assert_gt(tiled_uvs, 0, "the tiled body was drawn: its UVs were actually tested")
	assert_eq(problems, [], "every laser body vertex and UV stays finite")


## A finite muzzle plus a finite length whose sum overflows real_t (a beam
## 1e38 px away and 3e38 px long): every accepted input is finite, so every
## beam point must stay finite too (the invariant check, the readouts and the
## charging warning polyline all carry them). A zero-length or huge-but-finite
## beam is fine; an INF vertex is not.
func test_a_huge_finite_muzzle_and_length_keep_the_beam_points_finite() -> void:
	handle_events(factory)
	var d := H.make_laser(0.5, 0.0, 0.0, 0.0, 3.0e38) # charging: the warning line draws the points
	var t: Array[Transform2D] = [Transform2D(0.0, Vector2(1.0e38, 0.0))]
	var l := factory.spawn_laser(d, t)
	assert_not_null(l, "the laser fired")
	_check_finite_beam(l, "right after the spawn")
	step_factory(1, 1.0 / 16.0)
	_check_finite_beam(l, "after a tick")
	assert_eq(l.debug_check_invariants(), "", "the beam geometry is a valid state")
	var books: Dictionary = factory.debug_assert_no_dangling()
	assert_true(books["ok"], str(books["error"]))
	l.end_laser(false)
	step_factory(1, 1.0 / 16.0)
	expect_no_errors()


func _check_finite_beam(l: LaserVolley2D, where: String) -> void:
	var bad: Array = []
	for p in l.get_beam_points(0):
		if not p.is_finite():
			bad.append(p)
	assert_eq(bad, [], "every beam point stays finite %s" % where)


## A far bullet under a down-scaled ancestor (anisotropic: the determinant
## stays above the invertibility floor): the node inverse times a 3.5e34 px
## pose overflows float32. The local pose written into the MultiMesh buffer
## must stay finite; the conversion falls back to the raw pose instead of
## handing the GPU an INF instance.
func test_a_down_scaled_ancestor_and_a_far_bullet_stay_finite() -> void:
	handle_events(factory)
	var d := H.make_volley_data(2, 0.0, 30.0)
	d.monitorable = true
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.scale = Vector2(1.0e-4, 2.0e-4) # the node inverse is 1e4/5e3 (det above the floor)
	v.teleport_bullet(0, Vector2(3.5e34, 0.0)) # finite; the converted pose is not
	var problems: Array = []
	for k in 4:
		await physics(1)
		problems.append_array(render_data_problems(factory, INF))
	assert_eq(problems.slice(0, 5), [], "the converted poses stay finite")
	expect_no_errors()


## Preview glyphs grow with pattern_scale x transforms_scale. Both accept any
## finite value, so their product may overflow a float while the dots stay
## finite: such a glyph is hidden, never handed to the canvas as INF.
func test_an_overflowing_preview_scale_never_draws_inf_glyphs() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 6)
	sp.pattern_scale = 1e19
	sp.transforms_scale = 1e19
	await idle(6)
	var stats: Dictionary = sp.debug_get_preview_stats()
	var bad := []
	for k in ["dot_radius", "arrow_length", "arrow_width", "arrow_head_length", "arrow_head_width"]:
		if not stats.has(k) or not is_finite(float(stats[k])):
			bad.append("%s = %s" % [k, stats.get(k)])
	assert_eq(bad, [], "every drawn glyph size is finite")
	assert_eq((sp.debug_get_preview_dot_points() as PackedVector2Array).size(), 6, "the dots themselves are finite and drawn")
	sp.pattern_scale = 2.0
	sp.transforms_scale = 1.5
	await idle(6)
	assert_almost_eq(float(sp.debug_get_preview_stats()["dot_radius"]), sp.preview_dot_radius * 3.0, 0.001, "ordinary scales still grow the glyphs")

