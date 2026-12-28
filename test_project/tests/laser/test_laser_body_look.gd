extends BlastTest
## The drawn body of a laser (LaserData2D.body_look, LaserBodyLook2D): a shader
## paints flames, ice, water or neon along the beam. Every pattern compiles,
## every preset can be recolored, edits reach the beams in flight, the strip
## follows the beam in any shape and stays finite whatever the numbers, and
## hits, graze and lasers without a look know nothing of it.

const DT := 0.0625 # exact binary ticks


func _fire(look: LaserBodyLook2D, poses: Array[Transform2D] = [Transform2D(0.0, Vector2(100, 50))], data: LaserData2D = null) -> LaserVolley2D:
	if data == null:
		data = H.make_laser()
		data.width = 10.0
	data.body_look = look
	var laser := factory.spawn_laser(data, poses)
	assert_not_null(laser, "fired")
	return laser


func _plain() -> LaserBodyLook2D:
	var look := LaserBodyLook2D.new()
	look.round_ends = false
	look.muzzle_flare = 0.0
	look.tip_flare = 0.0
	look.width_scale = 2.0
	return look


func _box(mesh: Dictionary) -> Rect2:
	var points: PackedVector2Array = mesh.points
	assert_gt(points.size(), 0, "something is drawn")
	var box := Rect2(points[0], Vector2.ZERO)
	for p in points:
		box = box.expand(p)
	return box


func _moment(laser: LaserVolley2D) -> Vector4:
	laser.debug_get_body_look() # drawn now
	return (laser.debug_get_body_look().material as ShaderMaterial).get_shader_parameter("bb_moment")


func _is_finite(mesh: Dictionary) -> bool:
	for p: Vector2 in mesh.points:
		if not p.is_finite():
			return false
	for uv: Vector2 in mesh.uvs:
		if not uv.is_finite():
			return false
	return true


func test_every_pattern_blend_and_hue_compiles() -> void:
	var broken: Array[String] = []
	for pattern in LaserBodyLook2D.PATTERN_CLOUD + 1:
		for blend in 2:
			for hue in [0.0, 90.0]:
				var look := LaserBodyLook2D.new()
				look.pattern = pattern as LaserBodyLook2D.Pattern
				look.blend = blend as LaserBodyLook2D.Blend
				look.hue_cycle_degrees = hue
				var laser := _fire(look)
				var shader := (laser.debug_get_body_look().material as ShaderMaterial).shader
				if shader.get_shader_uniform_list().size() < 5:
					broken.append("pattern %d blend %d hue %s" % [pattern, blend, hue])
				laser.end_laser(true)
	assert_eq(broken, [], "every shader compiles (one that does not has no uniforms)")


func test_presets_are_told_apart_named_and_restore_themselves() -> void:
	var names := LaserBodyLook2D.get_preset_names()
	assert_gt(names.size(), 20, "a shelf full of looks")
	for id in range(1, names.size()):
		var look := LaserBodyLook2D.create_preset(id as LaserBodyLook2D.Preset)
		assert_eq(look.get_matching_preset(), id, "%s is itself" % names[id])
		look.width_scale += 1.0
		assert_eq(look.get_matching_preset(), LaserBodyLook2D.PRESET_CUSTOM, "%s, edited" % names[id])
		look.apply_preset(id as LaserBodyLook2D.Preset)
		assert_eq(look.get_matching_preset(), id, "%s, again" % names[id])
	assert_eq(LaserBodyLook2D.new().get_matching_preset(), LaserBodyLook2D.PRESET_NEON, "a new look is Neon")
	assert_null(LaserBodyLook2D.create_preset(names.size() as LaserBodyLook2D.Preset), "no such preset")
	expect_error_sequence(["LaserBodyLook2D.create_preset: preset must be between 1 and %d, nothing created." % (names.size() - 1)])
	LaserBodyLook2D.new().apply_preset(-1 as LaserBodyLook2D.Preset)
	expect_error_sequence(["LaserBodyLook2D.apply_preset: unknown preset, keeping the old look."])


func test_every_preset_takes_a_color_and_keeps_its_shape() -> void:
	for id in range(1, LaserBodyLook2D.get_preset_names().size()):
		var plain := LaserBodyLook2D.create_preset(id as LaserBodyLook2D.Preset)
		var red := LaserBodyLook2D.create_preset(id as LaserBodyLook2D.Preset, Color.RED)
		assert_eq(Color(red.color, 1.0), Color.RED, "preset %d in red" % id)
		assert_eq(red.color.a, plain.color.a, "preset %d stays as dense" % id)
		assert_gt(red.core_color.g, red.color.g, "preset %d has a hotter core" % id)
		assert_eq([red.pattern, red.width_scale, red.blend], [plain.pattern, plain.width_scale, plain.blend], "preset %d has its shape" % id)
	var look := LaserBodyLook2D.new()
	look.recolor(Color(NAN, 0, 0))
	expect_error_sequence(["LaserBodyLook2D.recolor: color must be finite, keeping the old colors."])


func test_the_strip_covers_the_beam_at_the_look_s_width() -> void:
	var laser := _fire(_plain())
	step_factory(1, DT)
	var box := _box(laser.debug_get_body_look(1.0))
	assert_almost_eq(box.position, Vector2(100, 40), Vector2(0.01, 0.01), "10 px wide, drawn twice as wide")
	assert_almost_eq(box.size, Vector2(400, 20), Vector2(0.01, 0.01), "over the whole length")


func test_muzzle_and_tip_width_make_a_cone() -> void:
	var look := _plain()
	look.muzzle_width = 0.5
	look.tip_width = 2.0
	var laser := _fire(look)
	step_factory(1, DT)
	var points: PackedVector2Array = laser.debug_get_body_look(1.0).points
	var widest := {}
	for p in points:
		widest[roundi(p.x) - 100] = maxf(widest.get(roundi(p.x) - 100, 0.0), absf(p.y - 50.0))
	assert_almost_eq(float(widest[0]), 5.0, 0.01, "narrow at the muzzle")
	assert_almost_eq(float(widest[400]), 20.0, 0.01, "wide at the tip")
	for x: int in widest:
		assert_almost_eq(float(widest[x]), 5.0 + 15.0 * x / 400.0, 0.05, "and even in between")


func test_round_ends_and_flares_reach_past_the_beam() -> void:
	var look := _plain()
	look.round_ends = true
	var laser := _fire(look)
	step_factory(1, DT)
	assert_true(_box(laser.debug_get_body_look(1.0)).is_equal_approx(Rect2(90, 40, 420, 20)), "round ends")
	look.muzzle_flare = 3.0
	assert_true(_box(laser.debug_get_body_look(1.0)).is_equal_approx(Rect2(70, 20, 440, 60)), "a flare at the muzzle")


func test_edits_reach_a_beam_in_flight() -> void:
	var look := _plain()
	var laser := _fire(look)
	step_factory(1, DT)
	var material := laser.debug_get_body_look().material as ShaderMaterial
	var plain_shader := material.shader
	look.pattern = LaserBodyLook2D.PATTERN_FLAMES
	look.width_scale = 4.0
	step_factory(1, DT)
	assert_same(laser.debug_get_body_look().material, material, "the same material")
	assert_ne(material.shader, plain_shader, "another picture")
	assert_almost_eq(_box(laser.debug_get_body_look(1.0)).size.y, 40.0, 0.01, "wider")
	laser.get_laser_data().body_look = null
	step_factory(1, DT)
	assert_eq(laser.debug_get_body_look(), {}, "taken off")
	laser.get_laser_data().body_look = LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_PLASMA)
	step_factory(1, DT)
	assert_gt((laser.debug_get_body_look().points as PackedVector2Array).size(), 0, "and another one put on")


func test_a_gradient_takes_over_from_the_colors_live() -> void:
	var look := _plain()
	var laser := _fire(look)
	step_factory(1, DT)
	var material := laser.debug_get_body_look().material as ShaderMaterial
	var gradient := Gradient.new()
	gradient.colors = [Color.BLUE, Color.RED]
	look.gradient = gradient
	step_factory(1, DT)
	var ramp := (laser.debug_get_body_look().material as ShaderMaterial).get_shader_parameter("bb_ramp") as Texture2D
	assert_eq(ramp.get_image().get_pixel(0, 0), Color.BLUE, "cold end")
	assert_eq(ramp.get_image().get_pixel(63, 0), Color.RED, "hot end")
	gradient.set_color(0, Color.GREEN)
	step_factory(1, DT)
	laser.debug_get_body_look()
	ramp = material.get_shader_parameter("bb_ramp")
	assert_eq(ramp.get_image().get_pixel(0, 0), Color.GREEN, "an edit inside the gradient")


func test_the_inspector_shows_what_counts() -> void:
	var shown := func(look: LaserBodyLook2D, property: String) -> bool:
		for p in look.get_property_list():
			if p.name == property:
				return (p.usage & PROPERTY_USAGE_EDITOR) != 0
		return false
	var look := LaserBodyLook2D.new()
	assert_false(shown.call(look, "pattern_strength"), "Plain has nothing to be strong")
	look.pattern = LaserBodyLook2D.PATTERN_RINGS
	assert_true(shown.call(look, "pattern_strength"), "Rings have")
	assert_true(shown.call(look, "core_color"), "colors count")
	look.gradient = Gradient.new()
	assert_false(shown.call(look, "core_color"), "a gradient covers them")
	var data := H.make_laser()
	var data_shows := func(property: String) -> bool:
		for p in data.get_property_list():
			if p.name == property:
				return (p.usage & PROPERTY_USAGE_EDITOR) != 0
		return false
	assert_true(data_shows.call("body_frames"), "frames draw the body")
	data.body_look = look
	assert_false(data_shows.call("body_frames"), "the look draws it")


func test_the_plain_body_rests_while_a_look_is_on() -> void:
	var laser := _fire(null)
	step_factory(1, DT)
	assert_eq(laser.debug_get_body_look(), {}, "no look, nothing to draw by one")
	var hits := []
	factory.laser_hit.connect(func(target: Object, _l: LaserVolley2D, _b: int, _p: Vector2) -> void: hits.append(target))
	var target: Area2D = make_area(Vector2(300, 64), Vector2(20, 20)) # its edge is inside the 10 px beam
	await idle(2)
	laser.get_laser_data().body_look = LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_HOLY)
	step_factory(2, DT)
	var with_look := hits.size()
	assert_gt(with_look, 0, "still hits")
	target.position.y = 50 + 200
	await idle(2)
	hits.clear()
	step_factory(2, DT)
	assert_eq(hits, [], "a wide picture hits nothing more")


func test_beams_of_every_kind_wear_it() -> void:
	for type in 3:
		var data := H.make_laser()
		data.type = type as LaserData2D.LaserType
		data.length = 120.0
		data.speed = 300.0
		data.wave_amplitude = 12.0
		var laser := _fire(LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_FLAME_JET), [Transform2D(0.4, Vector2(100, 50)), Transform2D(-1.0, Vector2(300, 80))], data)
		step_factory(6, DT)
		var mesh := laser.debug_get_body_look(0.5)
		assert_gt((mesh.points as PackedVector2Array).size(), 12, "type %d is drawn" % type)
		assert_true(_is_finite(mesh), "type %d is finite" % type)
		laser.end_laser(true)


func test_absurd_numbers_never_break_the_picture() -> void:
	var look := LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_FLAME_JET)
	var laser := _fire(look)
	step_factory(1, DT)
	for value: float in [0.0, 1.0e-30, 0.01, 1.0e6, 1.0e30]:
		for property in ["width_scale", "muzzle_width", "tip_width", "muzzle_flare", "tip_flare", "pattern_length", "pattern_speed", "brightness", "softness", "wobble", "pulse_rate", "hue_cycle_degrees", "hue_along_degrees"]:
			if value >= 0.01 or property not in ["softness", "pattern_length"]:
				look.set(property, value)
		assert_true(_is_finite(laser.debug_get_body_look()), "%s everywhere" % value)
		var material := laser.debug_get_body_look().material as ShaderMaterial
		for uniform: String in ["bb_shape", "bb_flow", "bb_moment"]:
			assert_true((material.get_shader_parameter(uniform) as Vector4).is_finite(), "%s with %s" % [uniform, value])


func test_its_clock_is_the_bullets_world() -> void:
	var look := _plain()
	look.pattern = LaserBodyLook2D.PATTERN_LIQUID
	look.pattern_length = 1.0
	look.pattern_speed = 1.0
	var laser := _fire(look)
	step_factory(1, DT)
	var before := _moment(laser).x
	step_factory(4, DT)
	assert_almost_eq(_moment(laser).x - before, 4.0 * DT, 0.0001, "flows a width per second")
	factory.time_scale = 0.5
	before = _moment(laser).x
	step_factory(4, DT)
	assert_almost_eq(_moment(laser).x - before, 2.0 * DT, 0.0001, "slow motion")
	factory.time_scale = 0.0
	before = _moment(laser).x
	step_factory(4, DT)
	assert_eq(_moment(laser).x, before, "stands still")


func test_a_pooled_laser_forgets_its_look() -> void:
	var look := LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_FREEZE_RAY)
	var laser := _fire(look)
	var weak: WeakRef = weakref(look)
	step_factory(1, DT)
	laser.end_laser(true)
	step_factory(1, DT)
	assert_true(laser.is_pooled(), "in the pool")
	look = null
	assert_null(weak.get_ref(), "nothing holds the look")
	var next := _fire(null)
	assert_same(next, laser, "the same laser")
	step_factory(1, DT)
	assert_eq(next.debug_get_body_look(), {}, "plain again")


func test_beams_of_one_spawner_go_on_with_one_picture() -> void:
	var places := {}
	var sp := LaserSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.laser_data = H.make_laser(0.0, 0.0, 0.1)
	sp.laser_data.body_look = _plain()
	sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_FAN
	sp.helper_bullets_amount = 1
	add(sp)
	await idle(1)
	for k in 5:
		assert_true(sp.shoot_once(), "shot %d" % k)
		await idle(3)
		var laser: LaserVolley2D = sp.get_live_lasers()[0]
		places[(laser.debug_get_body_look(1.0).uvs as PackedVector2Array)[0].x] = true
	assert_eq(places.size(), 1, "the picture goes on from beam to beam")


func test_a_look_whose_script_frees_the_factory_is_survived() -> void:
	var look := _plain()
	var laser := _fire(look)
	step_factory(1, DT)
	var bomb := func() -> void:
		if is_instance_valid(factory):
			factory.free()
	look.changed.connect(bomb)
	look.width_scale = 3.0
	assert_false(is_instance_valid(laser) and laser.is_inside_tree() and not laser.is_queued_for_deletion(), "gone with its factory")
	await idle(2)


func test_y_sorting_cuts_it_into_rows_of_the_same_picture() -> void:
	var stage := Node2D.new()
	stage.y_sort_enabled = true
	add(stage)
	factory.y_sort_root = factory.get_path_to(stage)
	factory.y_sort_step = 16.0
	factory.y_sort_bullets = true
	var laser := _fire(_plain(), [Transform2D(PI * 0.5, Vector2(100, 50))])
	step_factory(1, DT)
	var stats: Dictionary = factory.debug_get_y_sort_stats()
	assert_gt(int(stats.rows), 20, "400 px of beam in rows of 16 px")
	assert_true(_is_finite(laser.debug_get_body_look()), "and whole for itself")
