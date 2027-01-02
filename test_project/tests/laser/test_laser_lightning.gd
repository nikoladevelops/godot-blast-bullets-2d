extends BlastTest
## Lightning lasers: LaserData2D.lightning (LaserLightning2D) draws a laser as
## a jagged arc with a hot core, forks and a glow. Only the picture: hits stay
## on the laser and the rolls never touch the game's random numbers. The arc
## touches its laser at both ends and at every corner, stays within its
## jaggedness and sway, holds still between two rolls (interpolated frames
## included) and rolls anew flicker_rate times a second. Colors and shapes come
## as presets that mix freely, textures are ready-made or the user's own. Edits
## reach lasers in flight, a pooled laser keeps nothing, and no setting hands
## the renderer a broken vertex (LIGHTNING_SEEDS=<n> soaks).
## own process: long

const DT := 0.0625 # exact binary ticks


func _data(lightning: LaserLightning2D, length := 400.0) -> LaserData2D:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, length)
	d.lightning = lightning
	return d


func _fire(d: LaserData2D, angle := 0.0, origin := Vector2.ZERO) -> LaserVolley2D:
	var t: Array[Transform2D] = [Transform2D(angle, origin)]
	var l := factory.spawn_laser(d, t)
	assert_not_null(l, "fired")
	return l


## A still arc of one strand, nothing else drawn.
func _plain_arc() -> LaserLightning2D:
	var s := LaserLightning2D.new()
	s.strands = 1
	s.fork_chance = 0.0
	s.core_width_scale = 0.0
	s.halo_strength = 0.0
	s.flare_scale = 0.0
	s.flicker_rate = 0.0
	return s


func _arc(l: LaserVolley2D, fraction := 1.0) -> Dictionary:
	return l.debug_get_lightning(fraction)["arcs"]


## The middle of an arc's strip, bend by bend (_plain_arc: the whole mesh).
func _bends(l: LaserVolley2D, fraction := 1.0) -> PackedVector2Array:
	var points: PackedVector2Array = _arc(l, fraction)["points"]
	var out := PackedVector2Array()
	for i in range(0, points.size(), 2):
		out.push_back((points[i] + points[i + 1]) * 0.5)
	return out


func _distance_to_line(p: Vector2, line: PackedVector2Array) -> float:
	var best := INF
	for i in range(1, line.size()):
		best = minf(best, p.distance_to(Geometry2D.get_closest_point_to_segment(p, line[i - 1], line[i])))
	return best


# ---- The resource -------------------------------------------------------------------


func test_the_defaults_are_the_blue_storm_and_the_ids_never_move() -> void:
	var s := LaserLightning2D.new()
	assert_eq([s.get_matching_color_preset(), s.get_matching_shape_preset()], [LaserLightning2D.COLOR_BLUE, LaserLightning2D.SHAPE_STORM], "defaults")
	var L := ["COLOR_CUSTOM", "COLOR_BLUE", "COLOR_RED", "COLOR_GREEN", "COLOR_PURPLE", "COLOR_GOLD", "COLOR_CYAN", "COLOR_ORANGE", "COLOR_PINK", "COLOR_WHITE"]
	for i in L.size():
		assert_eq(ClassDB.class_get_integer_constant(&"LaserLightning2D", L[i]), i, L[i])
	L = ["SHAPE_CUSTOM", "SHAPE_STORM", "SHAPE_TESLA", "SHAPE_PLASMA", "SHAPE_WHIP", "SHAPE_STATIC", "SHAPE_ZAP"]
	for i in L.size():
		assert_eq(ClassDB.class_get_integer_constant(&"LaserLightning2D", L[i]), i, L[i])
	L = ["TEXTURE_GLOW", "TEXTURE_SHARP", "TEXTURE_PLASMA", "TEXTURE_FILAMENTS", "TEXTURE_PULSES", "TEXTURE_FRAYED"]
	for i in L.size():
		assert_eq(ClassDB.class_get_integer_constant(&"LaserLightning2D", L[i]), i, L[i])
	assert_eq([LaserLightning2D.BLEND_ADD, LaserLightning2D.BLEND_MIX], [0, 1], "blend ids")


func test_every_color_mixes_with_every_shape() -> void:
	var problems: Array[String] = []
	for color in range(1, 10):
		for shape in range(1, 7):
			var s := LaserLightning2D.create(color, shape)
			if s.get_matching_color_preset() != color or s.get_matching_shape_preset() != shape:
				problems.append("create(%d, %d)" % [color, shape])
			s.apply_color_preset(1 + color % 9)
			if s.get_matching_shape_preset() != shape:
				problems.append("a new color changed shape %d" % shape)
			var before := s.color
			s.apply_shape_preset(1 + shape % 6)
			if s.color != before or s.get_matching_shape_preset() != 1 + shape % 6:
				problems.append("a new shape changed color %d" % color)
	assert_eq(problems, [], "colors and shapes are independent")
	var tuned := LaserLightning2D.create(LaserLightning2D.COLOR_RED)
	tuned.fork_chance = 0.5
	tuned.color = Color.RED
	assert_eq([tuned.get_matching_color_preset(), tuned.get_matching_shape_preset()], [0, 0], "a tuned knob is Custom")


func test_a_preset_is_one_change_and_a_wrong_one_is_refused() -> void:
	var s := LaserLightning2D.new()
	watch_signals(s)
	s.apply_shape_preset(LaserLightning2D.SHAPE_ZAP)
	s.apply_shape_preset(LaserLightning2D.SHAPE_ZAP)
	s.apply_color_preset(LaserLightning2D.COLOR_GOLD)
	s.apply_color_preset(LaserLightning2D.COLOR_CUSTOM)
	assert_signal_emit_count(s, "changed", 2, "once per preset that changes something")
	s.set("shape_preset", 7)
	s.set("color_preset", -1)
	assert_null(LaserLightning2D.create_texture(6), "no such texture")
	expect_error_sequence([
		"LaserLightning2D: shape_preset must be one of its options (Custom:0,Storm:1,Tesla:2,Plasma:3,Whip:4,Static:5,Zap:6), keeping the old value.",
		"LaserLightning2D: color_preset must be one of its options (Custom:0,Blue:1,Red:2,Green:3,Purple:4,Gold:5,Cyan:6,Orange:7,Pink:8,White:9), keeping the old value.",
		"LaserLightning2D.create_texture: style must be one of the TextureStyle values, nothing created.",
	])
	assert_eq(s.get_matching_shape_preset(), LaserLightning2D.SHAPE_ZAP, "kept")
	for p in s.get_property_list():
		if p.name in ["color_preset", "shape_preset"]:
			assert_eq(p.usage & PROPERTY_USAGE_STORAGE, 0, "%s is a menu, never saved" % p.name)


func test_bad_values_are_refused_and_kept() -> void:
	var s := LaserLightning2D.new()
	s.strands = 17
	s.bend_length = 0.5
	s.fork_chance = 1.5
	s.jaggedness = NAN
	s.color = Color(INF, 0, 0)
	s.flicker_rate = -1.0
	expect_error_sequence([
		"LaserLightning2D: strands must be between 1 and 16, keeping the old value.",
		"LaserLightning2D: bend_length must be a finite number >= 1, keeping the old value.",
		"LaserLightning2D: fork_chance must be between 0 and 1, keeping the old value.",
		"LaserLightning2D: jaggedness must be a finite number >= 0, keeping the old value.",
		"LaserLightning2D: color must be a finite color, keeping the old value.",
		"LaserLightning2D: flicker_rate must be a finite number >= 0 (0 = the arc stands still), keeping the old value.",
	])
	assert_eq([s.get_matching_color_preset(), s.get_matching_shape_preset()], [1, 1], "nothing changed")


func test_the_ready_made_textures_fade_out_across_and_repeat_along() -> void:
	var problems: Array[String] = []
	var looks := {}
	for style in range(0, 6):
		var image := LaserLightning2D.create_texture(style).get_image()
		var w := image.get_width()
		var h := image.get_height()
		looks[image.get_data()] = true
		var seam := 0.0
		var inside := 0.0
		for y in h:
			seam = maxf(seam, absf(image.get_pixel(w - 1, y).a - image.get_pixel(0, y).a))
			for x in range(1, w):
				inside = maxf(inside, absf(image.get_pixel(x, y).a - image.get_pixel(x - 1, y).a))
		if seam > inside + 0.02:
			problems.append("style %d has a seam: %.2f where neighbors differ by %.2f" % [style, seam, inside])
		var brightest := 0.0
		for x in w:
			brightest = maxf(brightest, image.get_pixel(x, h / 2).a)
			if maxf(image.get_pixel(x, 0).a, image.get_pixel(x, h - 1).a) > 0.03:
				problems.append("style %d is lit at its edge" % style)
				break
		if brightest < 0.8:
			problems.append("style %d is dark in the middle: %.2f" % [style, brightest])
	assert_eq(problems, [], "soft edges, no seam")
	assert_eq(looks.size(), 6, "six different textures")


# ---- The arc ------------------------------------------------------------------------


func test_the_arc_touches_both_ends_and_stays_near_its_laser() -> void:
	var s := _plain_arc()
	s.jaggedness = 10.0
	s.sway = 12.0
	var l := _fire(_data(s, 400.0), 0.6, Vector2(50, 20))
	step_factory(1, DT)
	var bends := _bends(l)
	var line := l.get_beam_points(0)
	assert_almost_eq(bends[0], line[0], Vector2(0.01, 0.01), "starts at the muzzle")
	assert_almost_eq(bends[-1], line[-1], Vector2(0.01, 0.01), "ends at the end")
	assert_gt(bends.size(), 15, "a bend every 20 px")
	var farthest := 0.0
	for p in bends:
		farthest = maxf(farthest, _distance_to_line(p, line))
	assert_between(farthest, 3.0, 22.01, "bends, within jaggedness + sway")


func test_the_arc_touches_every_corner() -> void:
	make_wall(Vector2(300, 0), Vector2(20, 800), 16)
	await idle(2)
	var d := _data(_plain_arc(), 700.0)
	d.wall_mask = 16
	d.reflections = 1
	var l := _fire(d, 0.5)
	step_factory(1, DT)
	var points := l.get_beam_points(0)
	assert_eq(points.size(), 3, "one reflection")
	var corner := points[1]
	var nearest := INF
	for p in _bends(l):
		nearest = minf(nearest, p.distance_to(corner))
	assert_almost_eq(nearest, 0.0, 0.01, "the arc meets the wall where the laser does")


## The first leg gets shorter bit by bit, like in a chain to something that moves, and loses a bend now and then: the
## legs after it keep theirs. (They rolled anew each time: at 240 pictures a second another bolt flashed up for one.)
func test_a_leg_that_changes_its_length_leaves_the_next_ones_alone() -> void:
	make_wall(Vector2(310, 300), Vector2(20, 2000), 8)
	var d := _data(_plain_arc(), 900.0)
	d.wall_mask = 8
	d.reflections = 1
	d.follow_spawner = true
	var anchor := Node2D.new()
	add(anchor)
	await physics(2)
	var way := Vector2.from_angle(0.5)
	var l := factory.spawn_laser(d, [Transform2D(0.5, Vector2.ZERO)] as Array[Transform2D], anchor)
	var corner := way * (300.0 / way.x)
	var before := PackedVector2Array()
	var amounts := {}
	for i in 120:
		anchor.position = way * 0.5 * i
		await physics(1)
		var bends := _bends(l)
		var at := 0
		while at < bends.size() and bends[at].distance_to(corner) > 1.0:
			at += 1
		assert_lt(at, bends.size() - 8, "the corner, step %d" % i)
		amounts[at] = true
		var next := bends.slice(at, at + 8)
		if not before.is_empty():
			assert_lt(_farthest_apart(before, next, Vector2.ZERO), 1.0, "the leg behind the corner, step %d" % i)
		before = next
	assert_gt(amounts.size(), 1, "the first leg lost a bend")


func test_one_moment_is_one_arc_and_the_next_roll_is_another() -> void:
	var s := _plain_arc()
	s.flicker_rate = 4.0 # every 4 ticks
	var l := _fire(_data(s))
	step_factory(1, DT)
	var rolls := {}
	var changes := 0
	var last := PackedVector2Array()
	for i in 32:
		var now := _bends(l)
		assert_eq(_bends(l), now, "the same moment, the same arc")
		if now != last:
			changes += 1
		last = now
		rolls[now] = true
		step_factory(1, DT)
	assert_between(changes, 8, 9, "2 seconds, 4 rolls each")
	assert_eq(rolls.size(), changes, "never the same arc again")
	s.flicker_rate = 0.0
	var still := _bends(l)
	step_factory(20, DT)
	assert_eq(_bends(l), still, "0: it stands still")


func test_a_flowing_arc_moves_without_jumps() -> void:
	var s := _plain_arc()
	s.flicker_rate = 4.0
	s.flowing = true
	var l := _fire(_data(s))
	step_factory(1, DT)
	var before := _bends(l)
	var biggest := 0.0
	var moved := 0.0
	for i in 64:
		step_factory(1, 1.0 / 64.0)
		for k in 5: # frames between the ticks too
			var now := _bends(l, 0.2 * (k + 1))
			for p in now.size():
				biggest = maxf(biggest, absf(now[p].y - before[p].y))
				moved += absf(now[p].y - before[p].y)
			before = now
	assert_lt(biggest, 3.0, "80 frames per roll: small steps")
	assert_gt(moved, 100.0, "but it moves")


func test_between_two_ticks_the_arc_rides_the_interpolated_laser() -> void:
	var s := _plain_arc()
	var d := _data(s)
	d.sweep_speed_degrees = 160.0
	var l := _fire(d)
	step_factory(3, DT)
	for f in [0.0, 0.25, 0.7, 1.0]:
		var line: PackedVector2Array = l.debug_get_draw_state(f)[0]["points"]
		var bends := _bends(l, f)
		assert_almost_eq(bends[-1], line[-1], Vector2(0.01, 0.01), "the end at %.2f" % f)


func test_a_growing_beam_keeps_its_arc() -> void:
	var s := _plain_arc()
	var d := _data(s, 600.0)
	d.extend_speed = 800.0
	var l := _fire(d)
	step_factory(6, DT) # 300 px
	var short := _bends(l)
	step_factory(3, DT)
	var longer := _bends(l)
	assert_gt(longer.size(), short.size(), "it grew")
	for i in range(3, short.size() - 5): # past the calm ends
		assert_almost_eq(longer[i], short[i], Vector2(0.01, 0.01), "bend %d stays" % i)


func test_every_laser_type_draws_its_arc() -> void:
	for type in [LaserData2D.LASER_BEAM, LaserData2D.LASER_BOLT, LaserData2D.LASER_CURVY]:
		var d := _data(LaserLightning2D.create(LaserLightning2D.COLOR_GREEN, LaserLightning2D.SHAPE_TESLA), 160.0)
		d.type = type
		d.speed = 500.0
		d.wave_amplitude = 40.0
		d.ignore_despawn_bounds = true
		var l := _fire(d, 0.3, Vector2(0, 200 * type))
		step_factory(12, DT)
		var line: PackedVector2Array = l.debug_get_draw_state(1.0)[0]["points"]
		var points: PackedVector2Array = _arc(l)["points"]
		assert_gt(points.size(), 40, "type %d draws" % type)
		var farthest := 0.0
		for p in points:
			farthest = maxf(farthest, _distance_to_line(p, line))
		assert_lt(farthest, 90.0, "type %d: along its body (forks included)" % type)
		l.end_laser(true)


func test_forks_strands_core_halo_and_flares_are_switches() -> void:
	var s := _plain_arc()
	var l := _fire(_data(s))
	step_factory(1, DT)
	var plain: int = _arc(l)["points"].size()
	s.strands = 3
	assert_eq(_arc(l)["points"].size(), plain * 3, "three strands")
	s.strands = 1
	s.core_width_scale = 0.5
	assert_eq(_arc(l)["points"].size(), plain * 2, "a core along the arc")
	s.core_width_scale = 0.0
	s.fork_chance = 1.0
	assert_gt(_arc(l)["points"].size(), plain * 3, "a fork at every bend")
	s.fork_chance = 0.0
	var glow: Dictionary = l.debug_get_lightning(1.0)["glow"]
	assert_eq(glow["points"].size(), 0, "no halo, no flares")
	s.halo_strength = 0.5
	var halo: int = l.debug_get_lightning(1.0)["glow"]["points"].size()
	assert_gt(halo, 0, "a halo")
	s.flare_scale = 5.0
	assert_gt(l.debug_get_lightning(1.0)["glow"]["points"].size(), halo, "flares at both ends")


func test_the_arc_fades_with_the_laser() -> void:
	var s := _plain_arc()
	var d := _data(s)
	d.active_sec = 0.25
	d.fade_sec = 0.5
	var l := _fire(d)
	step_factory(2, DT)
	var full: Color = _arc(l)["colors"][10]
	step_factory(6, DT) # halfway through the fade
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_FADING, "fading")
	var fading: Color = _arc(l)["colors"][10]
	assert_almost_eq(fading.a / full.a, 0.5, 0.01, "half as bright")


func test_the_laser_tints_its_lightning() -> void:
	var s := _plain_arc()
	s.color = Color(0.5, 1.0, 1.0)
	s.brightness = 2.0
	var d := _data(s)
	d.modulate = Color(1.0, 0.5, 1.0, 0.5)
	var ramp := Gradient.new()
	ramp.set_color(0, Color.WHITE)
	ramp.set_color(1, Color(0, 0, 0, 1))
	d.color_ramp = ramp
	var l := _fire(d)
	step_factory(1, DT)
	var colors: PackedColorArray = _arc(l)["colors"]
	assert_almost_eq(colors[0].r, 1.0, 0.001, "color x brightness")
	assert_almost_eq(colors[0].g, 1.0, 0.001, "x modulate")
	assert_almost_eq(colors[0].a, 0.5, 0.001, "x its alpha")
	assert_almost_eq(colors[-1].r, 0.0, 0.001, "the ramp runs along the arc")


# ---- In a game ----------------------------------------------------------------------


func test_lightning_replaces_the_plain_body_unless_it_is_kept() -> void:
	var s := LaserLightning2D.new()
	var d := _data(s)
	var l := _fire(d)
	step_factory(1, DT)
	assert_eq(l.debug_get_body_mesh(1.0)["points"].size(), 0, "no plain body")
	s.keep_body = true
	assert_gt(l.debug_get_body_mesh(1.0)["points"].size(), 0, "kept")
	d.lightning = null
	step_factory(1, DT)
	assert_eq(l.debug_get_lightning(1.0), {}, "taken away in flight")
	assert_gt(l.debug_get_body_mesh(1.0)["points"].size(), 0, "the plain laser again")
	d.lightning = s
	step_factory(1, DT)
	assert_gt(_arc(l)["points"].size(), 0, "and back")


func test_edits_reach_a_laser_in_flight() -> void:
	var s := LaserLightning2D.new()
	var l := _fire(_data(s))
	step_factory(1, DT)
	var shown := l.debug_get_lightning(1.0)
	assert_eq(shown["material"].blend_mode, CanvasItemMaterial.BLEND_MODE_ADD, "adds its light")
	s.blend = LaserLightning2D.BLEND_MIX
	var own := ImageTexture.create_from_image(Image.create(32, 8, false, Image.FORMAT_RGBA8))
	s.custom_texture = own
	step_factory(1, DT)
	shown = l.debug_get_lightning(1.0)
	assert_eq([shown["material"].blend_mode, shown["texture"]], [CanvasItemMaterial.BLEND_MODE_MIX, own], "both changed")
	var mine := CanvasItemMaterial.new()
	s.material = mine
	var sheet := AtlasTexture.new()
	sheet.atlas = own
	sheet.region = Rect2(8, 0, 16, 8)
	s.custom_texture = sheet
	step_factory(1, DT)
	shown = l.debug_get_lightning(1.0)
	assert_eq(shown["material"], mine, "the user's own material")
	assert_eq(shown["texture"].get_size(), Vector2(16, 8), "an atlas region is that region, never the whole sheet")


func test_a_pooled_laser_keeps_no_lightning() -> void:
	var s := LaserLightning2D.new()
	var watched: WeakRef = weakref(s)
	var d := _data(s)
	d.active_sec = 0.1
	var l := _fire(d)
	step_factory(4, DT)
	assert_false(l.is_laser_active(), "finished and pooled")
	d.lightning = null
	d = null
	s = null
	assert_null(watched.get_ref(), "the pool holds nothing of it")
	var again := _fire(H.make_laser(0.0, 0.0, 0.0))
	assert_eq(again, l, "the same laser")
	step_factory(1, DT)
	assert_eq(again.debug_get_lightning(1.0), {}, "a plain laser")


func test_lightning_never_touches_the_games_dice_or_the_hits() -> void:
	var hits := []
	factory.laser_hit.connect(func(target: Object, _l: Object, _b: int, at: Vector2) -> void: hits.append([target.name, at]))
	var area := make_area(Vector2(200, 0), Vector2(20, 20))
	make_area(Vector2(300, 30), Vector2(20, 20)) # the arc may cross it, the laser does not
	area.name = "struck"
	await idle(2)
	var runs := []
	for lightning in [null, LaserLightning2D.create(LaserLightning2D.COLOR_RED, LaserLightning2D.SHAPE_STATIC)]:
		hits.clear()
		seed(77)
		var l := _fire(_data(lightning))
		step_factory(10, DT)
		_arc(l) if lightning != null else null
		runs.append([hits.duplicate(), randi()])
		l.end_laser(true)
		step_factory(1, DT)
	assert_eq(runs[0], runs[1], "same hits, same dice")
	assert_eq(runs[0][0].size(), 1, "only what the laser touches")


func test_two_lasers_and_two_beams_never_flash_in_step() -> void:
	var s := _plain_arc()
	var d := _data(s)
	var two: Array[Transform2D] = [Transform2D(), Transform2D(0.0, Vector2(0, 100))]
	var l := factory.spawn_laser(d, two)
	var other := _fire(d)
	step_factory(1, DT)
	var bends := _bends(l)
	var half := bends.size() / 2
	assert_gt(_farthest_apart(bends.slice(0, half), bends.slice(half), Vector2(0, 100)), 2.0, "two beams of one laser")
	assert_gt(_farthest_apart(bends.slice(0, half), _bends(other), Vector2.ZERO), 2.0, "two lasers")


## The largest distance between the bends of one arc and another one's.
func _farthest_apart(a: PackedVector2Array, b: PackedVector2Array, shift: Vector2) -> float:
	var out := 0.0
	for i in mini(a.size(), b.size()):
		out = maxf(out, a[i].distance_to(b[i] - shift))
	return out


# ---- Hostile settings ---------------------------------------------------------------


## What of a mesh the renderer must never see ("" for a sound one).
func _what_is_broken(mesh: Dictionary) -> String:
	for i in mesh["points"].size():
		var p: Vector2 = mesh["points"][i]
		if not p.is_finite():
			return "point %d of %d is %s" % [i, mesh["points"].size(), p]
	for i in mesh["uvs"].size():
		var p: Vector2 = mesh["uvs"][i]
		if not p.is_finite():
			return "uv %d is %s" % [i, p]
	for i in mesh["colors"].size():
		var c: Color = mesh["colors"][i]
		if not (is_finite(c.r) and is_finite(c.g) and is_finite(c.b) and is_finite(c.a)):
			return "color %d is %s" % [i, c]
	for i in mesh["indices"]:
		if i < 0 or i >= mesh["points"].size():
			return "index %d of %d points" % [i, mesh["points"].size()]
	return ""


func test_an_absurd_beam_is_cut_into_a_bounded_number_of_bends() -> void:
	var s := LaserLightning2D.new()
	s.bend_length = 1.0
	s.strands = 16
	s.fork_chance = 1.0
	s.fork_length = 1.0e30
	var l := _fire(_data(s, 1.0e9))
	step_factory(1, DT)
	var before := work_msec()
	var drawn := l.debug_get_lightning(1.0)
	assert_lt(work_msec() - before, time_budget_ms(400), "one drawing")
	assert_lt(drawn["arcs"]["points"].size(), 250000, "1024 bends a strand, 32 a fork")
	assert_eq(_what_is_broken(drawn["arcs"]) + _what_is_broken(drawn["glow"]), "", "every vertex is sound")


func test_no_setting_draws_a_broken_vertex() -> void:
	var seeds := int(OS.get_environment("LIGHTNING_SEEDS")) if OS.has_environment("LIGHTNING_SEEDS") else 60
	var sizes := [0.0, 1.0e-30, 0.3, 1.0, 7.0, 40.0, 900.0, 1.0e6, 1.0e19, 1.0e30, 3.0e38]
	var knobs := []
	for p in ClassDB.class_get_property_list(&"LaserLightning2D", true):
		if p.type in [TYPE_FLOAT, TYPE_INT, TYPE_BOOL] and p.usage & PROPERTY_USAGE_STORAGE:
			knobs.append(p.name)
	assert_gt(knobs.size(), 20, "every number and switch")
	var problems: Array[String] = []
	for n in seeds:
		var dice := RandomNumberGenerator.new()
		dice.seed = n + 1
		var s := LaserLightning2D.new()
		for k in knobs:
			if dice.randf() < 0.4:
				s.set(k, sizes[dice.randi() % sizes.size()])
		var d := _data(s, sizes[2 + dice.randi() % (sizes.size() - 2)])
		d.width = sizes[1 + dice.randi() % (sizes.size() - 1)]
		d.type = dice.randi() % 3
		d.speed = 400.0 if dice.randf() < 0.7 else 1.0e18
		d.sweep_speed_degrees = 50.0
		d.grow_sec = 0.1
		d.ignore_despawn_bounds = true
		var l := _fire(d, dice.randf() * TAU, Vector2(dice.randf() * 1.0e3, 1.0e30 if dice.randf() < 0.1 else 5.0))
		for i in 5:
			step_factory(1, DT)
			if not l.is_laser_active():
				break
			for f in [0.0, 0.4, 1.0]:
				var drawn := l.debug_get_lightning(f)
				var broken := _what_is_broken(drawn["arcs"]) + _what_is_broken(drawn["glow"])
				if broken != "":
					problems.append("seed %d tick %d: %s" % [n, i, broken])
		if l.is_laser_active():
			l.end_laser(true)
		step_factory(1, DT)
	expect_errors_containing("LaserLightning2D: ", get_errors().size()) # refused knobs
	assert_eq("\n".join(problems.slice(0, 12)), "", "every vertex, color and index is sound")


func test_flare_count_tracks_pierces_and_pool_reuse() -> void:
	# Isolate canvas statistics from the test UI. HDR always uses triangles.
	var viewport := SubViewport.new()
	viewport.size = Vector2i(512, 128)
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	viewport.use_hdr_2d = false
	add(viewport)
	factory.reparent(viewport)
	var targets: Array[Area2D] = []
	for k in 38:
		var target := make_area(Vector2(30 + k * 9, 0), Vector2(4, 20))
		target.reparent(viewport)
		targets.append(target)
	await idle(2)
	var s := _plain_arc()
	s.flare_scale = 1.0
	var d := _data(s)
	d.max_hits_per_beam = 48
	var l := _fire(d)
	var base := -1
	var per_flare := 0
	var counts := [11, 12, 40, 12, 11, 40, 40]
	for i in counts.size():
		var count: int = counts[i]
		if i == counts.size() - 1:
			s.material = CanvasItemMaterial.new()
		for k in targets.size():
			targets[k].position.y = 0 if k < count - 2 else 200
		await idle(3)
		assert_eq(l.get_pierced_targets(0).size(), count - 2)
		var glow := l.debug_get_lightning(1.0)["glow"] as Dictionary
		var triangles: int = glow["indices"].size() / 3
		var drawn := viewport.get_render_info(Viewport.RENDER_INFO_TYPE_CANVAS, Viewport.RENDER_INFO_PRIMITIVES_IN_FRAME)
		if base == -1:
			per_flare = triangles / 11
			assert_gt(per_flare, 0)
			base = drawn - triangles
		assert_eq(triangles, count * per_flare)
		# The dummy renderer has no counters. With a renderer, also check
		# that only the used instances of the growing buffer were submitted.
		if DisplayServer.get_name() != "headless":
			assert_eq(drawn - base, triangles, "%d flares" % count)
	factory.clear_active_lasers(false)
	await idle(3)
	assert_eq(viewport.get_render_info(Viewport.RENDER_INFO_TYPE_CANVAS, Viewport.RENDER_INFO_PRIMITIVES_IN_FRAME), 0, "pooled laser draws nothing")
	await idle(2)
	var again := _fire(H.make_laser(0.0, 0.0, 0.0))
	assert_eq(again, l)
	await idle(2)
	assert_eq(again.debug_get_lightning(1.0), {})
