extends BlastTest
## Preview parity under rotation: dots sit on the rotated track, rotated
## corners land in global space, the fan cone centers on the marker's
## rotation + direction, and the unrotated layout stays exact.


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
		if not d.is_finite():
			continue
		var best := 1e30
		for k in range(track.size() - 1):
			if track[k].is_finite() and track[k + 1].is_finite():
				best = minf(best, _seg_dist(d, track[k], track[k + 1]))
		if best < 1e29:
			worst = maxf(worst, best)
	return worst


func test_rotated_rectangle_dots_on_track() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RECTANGLE, 4)
	sp.helper_rectangle_size = Vector2(300, 200)
	sp.rotation = PI / 4.0
	await idle(8)
	var dots := sp.debug_get_preview_dot_points()
	var track := sp.debug_get_preview_track_points()
	assert_eq(dots.size(), 4, "four dots snapshotted")
	assert_gte(track.size(), 4, "track snapshotted")
	assert_lt(_max_dev(dots, track), 2.0, "dots sit on the rotated track")
	assert_eq(sp.debug_get_preview_layers().size(), 2, "preview layers present")
	# The track is generator-local: unposed (no spin), it draws in the
	# generator's (here the spawner's) frame.
	var drawn := preview_drawn_transform(sp)
	var expected: Vector2 = sp.global_transform * Vector2(150, 100)
	var best := 1e30
	for q in track:
		if q.is_finite():
			best = minf(best, (drawn * q).distance_to(expected))
	assert_lt(best, 2.0, "rotated corner on the global track")


func test_rotated_star_dots_on_track() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 10)
	sp.rotation = PI / 3.0
	await idle(8)
	var dots := sp.debug_get_preview_dot_points()
	var track := sp.debug_get_preview_track_points()
	assert_eq(dots.size(), 10)
	assert_gte(track.size(), 10)
	assert_lt(_max_dev(dots, track), 3.0, "star dots on the rotated track")


func test_fan_cone_centered_in_holder_frame() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_FAN, 5)
	sp.helper_fan_spread = 1.0
	sp.helper_fan_direction_angle = 0.0
	sp.rotation = PI / 4.0
	await idle(8)
	var worst := 0.0
	var counted := 0
	for q in sp.debug_get_preview_track_points():
		if q.is_finite() and q.length() >= 140.0:
			counted += 1
			worst = maxf(worst, absf(angle_difference(q.angle(), 0.0)))
	assert_gt(counted, 0, "cone rim sampled")
	assert_lt(worst, 0.61, "cone centered on holder-frame 0")


func test_unrotated_layout_exact() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RECTANGLE, 4)
	sp.helper_rectangle_size = Vector2(300, 200)
	await idle(8)
	var track := sp.debug_get_preview_track_points()
	assert_lt(_max_dev(sp.debug_get_preview_dot_points(), track), 2.0, "unrotated coincidence exact")
	var nearest := 1e30
	for q in track:
		if q.is_finite():
			nearest = minf(nearest, q.distance_to(Vector2(150, 100)))
	assert_lt(nearest, 2.0, "axis corner on the track")


const ROTATION_SHAPES := ["GRID", "RING", "FAN", "SPIRAL", "LINE", "FLOWER", "ELLIPSE", "RAIN", "STAR_POLYGON",
	"MULTISPIRAL", "CROSS", "STAR", "HEART", "WAVE", "WATERFALL", "LATTICE", "ROSE", "COUNTER_SPIRAL", "LISSAJOUS",
	"CIRCLE", "RECTANGLE", "SQUARE", "POLYGON", "TRIANGLE", "TRAPEZOID", "DIAMOND"]


## Every helper either follows its aim ONCE (each bullet turns by the aim's
## turn around the aim and faces that much more) or stays fixed in the world
## (rain: a world direction): nothing turns twice or half-way. The Circle used to put bullet 0 at twice the aim's rotation,
## facing twice as far, the Ellipse ignored the aim, and the Lissajous bullet
## on the center took its facing from the aim. An odd count and an uneven
## angle keep a symmetric ring from hiding it.
func test_every_helper_turns_with_its_aim_once_or_not_at_all() -> void:
	var turn := 0.7
	var problems: Array = []
	var followers: Array = []
	for shape in ROTATION_SHAPES:
		var source: int = ClassDB.class_get_integer_constant("PatternSpawner2D", "PATTERN_FROM_HELPER_" + shape)
		var sp := make_spawner(null, source, 7)
		sp.position = Vector2(300, 200)
		if "helper_%s_seed" % shape.to_lower() in sp:
			sp.set("helper_%s_seed" % shape.to_lower(), 7) # deterministic jitter
		var flat: Array = sp.collect_spawn_transforms()
		var aim0: Transform2D = sp.global_transform
		sp.rotation = turn
		var turned: Array = sp.collect_spawn_transforms()
		var aim1: Transform2D = sp.global_transform
		var follows := flat.size() == turned.size() and not flat.is_empty()
		var fixed := follows
		for i in flat.size():
			var expected: Transform2D = aim1 * aim0.affine_inverse() * (flat[i] as Transform2D)
			var got: Transform2D = turned[i]
			if got.origin.distance_to(expected.origin) > 0.05 or absf(angle_difference(got.get_rotation(), expected.get_rotation())) > 0.001:
				follows = false
			if got.origin.distance_to((flat[i] as Transform2D).origin) > 0.05 or absf(angle_difference(got.get_rotation(), (flat[i] as Transform2D).get_rotation())) > 0.001:
				fixed = false
		if follows:
			followers.append(shape)
		elif not fixed:
			problems.append("%s neither follows its aim once nor stays fixed" % shape)
		sp.free()
	assert_eq("\n".join(problems), "", "no helper turns twice or half-way")
	assert_has(followers, "CIRCLE", "the Circle follows its aim once")
	assert_has(followers, "ELLIPSE", "the Ellipse follows its aim once")
	assert_has(followers, "RING", "Ring follows its aim")
	for shape in ["HEART", "ROSE", "FLOWER", "LISSAJOUS"]:
		assert_has(followers, shape, "%s follows its aim once (rotate_with_marker)" % shape)


## Shapes with a rotate_with_marker knob: off, the shape stays in the world
## (only the marker's position moves it); on, a turned aim adds to the shape's
## own base rotation exactly (the same pose either way).
const ROTATING := {
	"ELLIPSE": "helper_ellipse_rotation",
	"HEART": "helper_heart_base_rotation",
	"ROSE": "helper_rose_base_rotation",
	"FLOWER": "helper_flower_base_rotation",
	"LISSAJOUS": "",
}


func _origins(sp: BulletSpawner2D) -> Array:
	return sp.collect_spawn_transforms().map(func(t): return (t as Transform2D).origin)


func test_rotate_with_marker_off_keeps_each_shape_world_fixed(shape: String = use_parameters(ROTATING.keys())) -> void:
	var source: int = ClassDB.class_get_integer_constant("PatternSpawner2D", "PATTERN_FROM_HELPER_" + shape)
	var sp := make_spawner(null, source, 9)
	var knob: String = "helper_%s_rotate_with_marker" % shape.to_lower()
	assert_true(knob in sp, "%s exists" % knob)
	assert_true(sp.get(knob), "on by default")
	sp.set(knob, false)
	var flat := _origins(sp)
	sp.rotation = 1.1
	var turned := _origins(sp)
	for i in flat.size():
		assert_almost_eq(turned[i], flat[i], Vector2(0.05, 0.05), "%s off: bullet %d stays put" % [shape, i])
	var base: String = ROTATING[shape]
	if base == "":
		return
	sp.set(knob, true)
	sp.rotation = 0.0
	sp.set(base, 0.3)
	var by_knob := _origins(sp)
	sp.set(base, 0.0)
	sp.rotation = 0.3
	var by_aim := _origins(sp)
	for i in by_knob.size():
		assert_almost_eq(by_aim[i], by_knob[i], Vector2(0.05, 0.05), "%s: the aim adds to %s (bullet %d)" % [shape, base, i])


func test_every_flower_type_follows_its_aim_once(flower_type: int = use_parameters([0, 1, 2, 3, 4])) -> void:
	var sp := make_spawner(null, BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, 11)
	sp.helper_flower_type = flower_type as BulletPatterns2D.FlowerBloom
	sp.position = Vector2(300, 200)
	var flat: Array = sp.collect_spawn_transforms()
	var aim0: Transform2D = sp.global_transform
	sp.rotation = 0.7
	var aim1: Transform2D = sp.global_transform
	var turned: Array = sp.collect_spawn_transforms()
	for i in flat.size():
		var expected: Transform2D = aim1 * aim0.affine_inverse() * (flat[i] as Transform2D)
		assert_almost_eq((turned[i] as Transform2D).origin, expected.origin, Vector2(0.05, 0.05), "type %d bullet %d moves around the aim" % [flower_type, i])
		assert_almost_eq(angle_difference((turned[i] as Transform2D).get_rotation(), expected.get_rotation()), 0.0, 0.001, "type %d bullet %d turns once" % [flower_type, i])


## base_rotation turns the rose and the rhodonea bloom: it used to shift the
## curve's parameter inside the radius as well, which traced the identical
## curve (the property did nothing).
func test_base_rotation_turns_the_rose_and_the_rhodonea_bloom() -> void:
	for setup in [["ROSE", "helper_rose_base_rotation", {"helper_rose_petals": 3}], ["ROSE", "helper_rose_base_rotation", {"helper_rose_petals": 4}], ["FLOWER", "helper_flower_base_rotation", {"helper_flower_type": 1, "helper_flower_petals": 5}]]:
		var source: int = ClassDB.class_get_integer_constant("PatternSpawner2D", "PATTERN_FROM_HELPER_" + setup[0])
		var sp := make_spawner(null, source, 15)
		for k in setup[2]:
			sp.set(k, setup[2][k])
		var flat := _origins(sp)
		sp.set(setup[1], 0.4)
		var turned := _origins(sp)
		var off: Array = []
		for i in flat.size():
			if (turned[i] as Vector2).distance_to((flat[i] as Vector2).rotated(0.4)) > 0.05:
				off.append(i)
		assert_eq(off, [], "%s %s: every bullet turned by base_rotation" % [setup[0], setup[2]])
		sp.free()


func test_ellipse_stays_world_fixed_with_rotate_with_marker_off() -> void:
	var sp := make_spawner(null, BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE, 7)
	sp.helper_ellipse_rotate_with_marker = false
	sp.helper_ellipse_rotation = 0.3
	var flat: Array = sp.collect_spawn_transforms()
	sp.rotation = 1.1
	var turned: Array = sp.collect_spawn_transforms()
	for i in flat.size():
		assert_almost_eq((turned[i] as Transform2D).origin, (flat[i] as Transform2D).origin, Vector2(0.05, 0.05), "bullet %d stays put" % i)
	sp.rotation = 0.0
	sp.helper_ellipse_rotate_with_marker = true
	sp.helper_ellipse_rotation = 0.0
	var aligned: Array = sp.collect_spawn_transforms()
	sp.helper_ellipse_rotation = 0.3
	var by_knob: Array = sp.collect_spawn_transforms()
	sp.helper_ellipse_rotation = 0.0
	sp.rotation = 0.3
	var by_aim: Array = sp.collect_spawn_transforms()
	for i in aligned.size():
		assert_almost_eq((by_aim[i] as Transform2D).origin, (by_knob[i] as Transform2D).origin, Vector2(0.05, 0.05), "the aim adds to ellipse_rotation, bullet %d" % i)


func test_circle_and_ellipse_reuse_their_bake_on_a_turning_aim() -> void:
	for source in [BulletSpawner2D.PATTERN_FROM_HELPER_CIRCLE, BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE, BulletSpawner2D.PATTERN_FROM_HELPER_HEART, BulletSpawner2D.PATTERN_FROM_HELPER_ROSE, BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS]:
		var sp := make_spawner(null, source, 16)
		sp.collect_spawn_transforms()
		var info: Dictionary = sp.debug_get_pattern_cache_info()
		assert_eq(int(info["shot_class"]), 2, "source %d is classified RIGID (2)" % source)
		var hits0: int = info["hits"]
		for k in 5:
			sp.rotation = 0.37 * (k + 1)
			sp.collect_spawn_transforms()
		info = sp.debug_get_pattern_cache_info()
		assert_eq(int(info["hits"]) - hits0, 5, "source %d: every turned shot is served from the bake" % source)
		sp.free()


## An aimed pattern under a scaled, squashed or mirrored generator still flies
## at its target, and the preview track points where the shot flies (the node
## scale map turned the aim away: up to 28 deg off under a plain (0.5, 2)).
## BulletPatterns2D.generate takes the same path.
func test_aimed_shots_hit_through_a_non_uniform_or_mirrored_generator(sc: Vector2 = use_parameters([Vector2(1, 1), Vector2(2.0, 0.5), Vector2(0.5, 2.0), Vector2(-1.5, 2.0)])) -> void:
	var holder := Node2D.new()
	holder.position = Vector2(200, 200)
	add(holder)
	var gen := Node2D.new()
	holder.add_child(gen)
	var target := Node2D.new()
	target.position = Vector2(500, 260)
	add(target)
	var sp := make_spawner(H.make_volley_data(1, 200.0, 3.0), BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 1)
	sp.set_transforms_generator(gen)
	sp.set_helper_aimed_target(target)
	sp.helper_aimed_spread = 0.0
	sp.helper_aimed_centered = true
	holder.scale = sc
	await idle(2)
	var t: Transform2D = sp.collect_spawn_transforms()[0]
	var want := (target.global_position - t.origin).angle()
	assert_almost_eq(angle_difference(want, t.x.angle()), 0.0, 0.001, "%s: the slot faces the target" % sc)
	sp.shoot_once()
	var v: BulletVolley2D = factory.get_active_volleys()[0]
	var p0 := v.get_bullet_transform(0).origin
	factory.debug_advance_time(1.0 / 60.0)
	var flown := (v.get_bullet_transform(0).origin - p0).angle()
	assert_almost_eq(angle_difference((target.global_position - p0).angle(), flown), 0.0, 0.001, "%s: flies at the target" % sc)
	var out: Array = BulletPatterns2D.generate(BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 1, gen.global_transform, {"aim_position": target.global_position})
	var g: Transform2D = out[0]
	assert_almost_eq(angle_difference((target.global_position - g.origin).angle(), g.x.angle()), 0.0, 0.001, "%s: generate() faces it too" % sc)


## A generator mirrored with scale.x = -1 (a turret turned to face left)
## mirrors every pattern left-right, also the ones that keep their facing in
## the world (rain, line, wave, waterfall, lattice, cross...): each slot is the
## mirror image of the unmirrored one (those used to come out upside down,
## rain falling up).
func test_a_left_facing_generator_mirrors_every_pattern_left_right() -> void:
	var problems: Array = []
	for source in range(BulletSpawner2D.PATTERN_FROM_LAST):
		if source in [BulletSpawner2D.PATTERN_FROM_CHILDREN, BulletSpawner2D.PATTERN_FROM_SELF, BulletSpawner2D.PATTERN_FROM_HELPER_PATH2D, BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM]:
			continue
		var holder := Node2D.new()
		holder.position = Vector2(300, 200)
		add(holder)
		var sp := make_spawner(null, source, 7)
		sp.reparent(holder, false)
		sp.position = Vector2.ZERO
		for knob in sp.get_property_list():
			if String(knob.name).ends_with("_seed") and String(knob.name).begins_with("helper_"):
				sp.set(knob.name, 7) # deterministic jitter
		var plain: Array = sp.collect_spawn_transforms()
		holder.scale = Vector2(-1, 1)
		var mirrored: Array = sp.collect_spawn_transforms()
		if plain.size() != mirrored.size():
			problems.append("%d: %d vs %d slots" % [source, plain.size(), mirrored.size()])
		for i in mini(plain.size(), mirrored.size()):
			var a: Transform2D = plain[i]
			var b: Transform2D = mirrored[i]
			var want := Vector2(600.0 - a.origin.x, a.origin.y)
			if b.origin.distance_to(want) > 0.05 or absf(angle_difference(b.x.angle(), PI - a.x.angle())) > 0.001:
				problems.append("%d slot %d: %s facing %.1f, want %s facing %.1f" % [source, i, b.origin, rad_to_deg(b.x.angle()), want, rad_to_deg(PI - a.x.angle())])
				break
		holder.free()
	assert_eq("\n".join(problems), "", "every pattern mirrors left-right")


## The facing arrows (and a laser spawner's preview beams, built from the
## same directions) point where each shot flies under any generator scale:
## mirrored and non-uniform too. They undid only the holder's rotation, so a
## mirrored spawner drew every arrow backwards (dots were already exact).
func test_preview_arrows_follow_the_flight_under_any_scale(cls: String = use_parameters(["BulletSpawner2D", "LaserSpawner2D"])) -> void:
	var sp: PatternSpawner2D = ClassDB.instantiate(cls)
	sp.set_shooting_enabled(false)
	if sp is BulletSpawner2D:
		sp.spawn_data = H.make_volley_data(1, 0.0, 60.0)
	else:
		sp.laser_data = H.make_laser(0.0, 0.0, 5.0, 0.0)
	sp.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
	sp.helper_bullets_amount = 8
	sp.helper_ring_radius = 150.0
	sp.helper_ring_face_outward = true
	sp.helper_ring_facing_offset_deg = 30.0 # not radial: a mirror shows
	sp.show_pattern_preview = true
	sp.show_preview_during_runtime = true
	sp.position = Vector2(400, 300)
	sp.rotation = 0.4
	add(sp)
	await idle(6)
	var report := []
	for scale_v: Vector2 in [Vector2(1, 1), Vector2(2, 0.5), Vector2(-1, 1), Vector2(1, -1), Vector2(-1.5, -0.75)]:
		sp.scale = scale_v
		await idle(5)
		var arrows_drawn := preview_drawn_transform(sp, 1)
		var dirs: PackedVector2Array = sp.debug_get_preview_arrows()["dirs"]
		var shots: Array = sp.collect_spawn_transforms()
		var worst := 0.0
		for i in shots.size():
			var drawn: Vector2 = arrows_drawn.basis_xform(dirs[i]).normalized()
			var flight := Vector2.from_angle((shots[i] as Transform2D).get_rotation())
			worst = maxf(worst, absf(rad_to_deg(drawn.angle_to(flight))))
		if worst > 0.01:
			report.append("%s: %.2f deg" % [scale_v, worst])
	assert_eq(", ".join(report), "", "every drawn arrow points along its shot's flight")


## An extremely stretched generator (every finite scale is legal) whose frame
## map is singular in float32: the Aimed and Corridor aims stay as they are,
## never an engine "det == 0" error per rebuild and per shot.
func test_a_numerically_singular_generator_aims_without_engine_errors(source: int = use_parameters([BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR])) -> void:
	var gen: Node2D = add(Node2D.new())
	gen.position = Vector2(100, 300)
	gen.scale = Vector2(0.00001, 10000.0)
	gen.rotation = 0.001
	var target: Node2D = add(Node2D.new())
	target.position = Vector2(500, 300)
	var sp := make_preview_spawner(source, 12)
	sp.set_transforms_generator(gen)
	if source == BulletSpawner2D.PATTERN_FROM_HELPER_AIMED:
		sp.helper_aimed_target = sp.get_path_to(target)
	await idle(4)
	gen.rotation = 0.5
	await idle(4)
	sp.collect_spawn_transforms()
	expect_no_errors()
