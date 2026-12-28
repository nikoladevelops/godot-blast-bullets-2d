extends BlastTest
## The spawner's Shape Burst group: the pattern grows (or shrinks) as one
## shape. Contracts: at every moment the bullets stand on the pattern, scaled
## (and turned) by ONE factor, whatever the source, the generator's pose or the
## speed's own story (acceleration, top speed, curve, factors); the farthest
## bullet flies at the spawn data's speed; Shrink brings all of them into the
## middle at the same moment; Start Scale only moves where they begin; the
## preview, collect_spawn_transforms() and the shot agree; Off changes nothing.

const DT := 1.0 / 60.0
const MIDDLE := Vector2(300, -120)
const SCENE_PATH := "user://shape_burst_round_trip.tscn"
## Sources that need something around the spawner get it from _gun.
const SOURCES := [
	BulletSpawner2D.PATTERN_FROM_HELPER_GRID, BulletSpawner2D.PATTERN_FROM_HELPER_RING,
	BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL, BulletSpawner2D.PATTERN_FROM_HELPER_LINE,
	BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE,
	BulletSpawner2D.PATTERN_FROM_HELPER_STAR_POLYGON, BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL,
	BulletSpawner2D.PATTERN_FROM_HELPER_CROSS, BulletSpawner2D.PATTERN_FROM_HELPER_STAR,
	BulletSpawner2D.PATTERN_FROM_HELPER_HEART, BulletSpawner2D.PATTERN_FROM_HELPER_WAVE,
	BulletSpawner2D.PATTERN_FROM_HELPER_LATTICE, BulletSpawner2D.PATTERN_FROM_HELPER_ROSE,
	BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS, BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM,
	BulletSpawner2D.PATTERN_FROM_HELPER_CIRCLE, BulletSpawner2D.PATTERN_FROM_HELPER_SQUARE,
	BulletSpawner2D.PATTERN_FROM_HELPER_TRIANGLE, BulletSpawner2D.PATTERN_FROM_HELPER_DIAMOND,
	BulletSpawner2D.PATTERN_FROM_CHILDREN,
]


func _gun(source: int = BulletSpawner2D.PATTERN_FROM_HELPER_HEART, n := 24, speed := 200.0) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(n, speed, 20.0), source, n)
	sp.position = MIDDLE
	sp.helper_custom_transforms = [Transform2D(0.0, Vector2(80, 0)), Transform2D(1.0, Vector2(-30, 40)), Transform2D(2.0, Vector2(0, -60))]
	if source == BulletSpawner2D.PATTERN_FROM_CHILDREN:
		for at: Vector2 in [Vector2(50, 0), Vector2(-20, 70), Vector2(-10, -30)]:
			var marker := Marker2D.new()
			marker.position = at
			sp.add_child(marker)
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_GROW
	return sp


func _fire(sp: BulletSpawner2D) -> BulletVolley2D:
	var got: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fires")
	return got[0] if got.size() > 0 else null


## The pattern as it is without a burst, around the middle.
func _shape(sp: BulletSpawner2D, middle := MIDDLE) -> PackedVector2Array:
	var mode := sp.shape_burst_mode
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_OFF
	var out := PackedVector2Array()
	for t: Transform2D in sp.collect_spawn_transforms():
		out.append(t.origin - middle)
	sp.shape_burst_mode = mode
	return out


func _farthest(shape: PackedVector2Array) -> int:
	var best := 0
	for i in shape.size():
		if shape[i].length_squared() > shape[best].length_squared():
			best = i
	return best


## How the volley stands on `shape`: [scale, turn in degrees, the worst
## distance of a bullet from its place on the scaled, turned shape].
func _fit(v: BulletVolley2D, shape: PackedVector2Array, middle := MIDDLE) -> Array:
	var far := _farthest(shape)
	var now := v.get_bullet_transform(far).origin - middle
	var size := now.length() / shape[far].length()
	var turn := shape[far].angle_to(now) if size > 0.0 else 0.0
	var worst := 0.0
	for i in shape.size():
		worst = maxf(worst, (v.get_bullet_transform(i).origin - middle).distance_to(shape[i].rotated(turn) * size))
	return [size, rad_to_deg(turn), worst]


func test_every_pattern_grows_as_itself(source: int = use_parameters(SOURCES)) -> void:
	var sp := _gun(source)
	var shape := _shape(sp)
	var reach := shape[_farthest(shape)].length()
	var v := _fire(sp)
	assert_eq(v.get_amount_bullets(), shape.size(), "every bullet")
	for i in shape.size():
		assert_almost_eq(v.get_bullet_transform(i).origin, MIDDLE + shape[i], Vector2.ONE * 0.01, "starts on the pattern")
	step_factory(90)
	var fit := _fit(v, shape)
	assert_almost_eq(fit[0], (reach + 200.0 * 90 * DT) / reach, 0.01, "the farthest bullet flies at the data's speed")
	assert_almost_eq(fit[1], 0.0, 0.05, "straight out")
	assert_lt(fit[2], 0.25, "the same shape, only larger")
	expect_no_errors()


func test_it_holds_for_every_kind_of_speed(kind: String = use_parameters(["accelerating", "stopping", "top speed", "curve", "roll and modifier"])) -> void:
	var sp := _gun(BulletSpawner2D.PATTERN_FROM_HELPER_STAR)
	var speed := H.make_speed(120.0)
	speed.max_speed = 0.0
	var want := 0.0 # how far the farthest bullet gets in 60 ticks
	match kind:
		"accelerating":
			speed.acceleration = 300.0
		"stopping":
			speed.acceleration = -60.0
		"top speed":
			speed.acceleration = 600.0
			speed.max_speed = 260.0
		"curve":
			var curves := BulletCurvesData2D.new()
			curves.movement_speed_curve = H.make_flat_curve(150.0)
			sp.spawn_data.shared_bullet_curves_data = curves
			want = 150.0
		"roll and modifier":
			sp.bullet_speed_scale_min = 1.5
			sp.bullet_speed_scale_max = 1.5
			var faster := BulletModifiers2D.new()
			faster.speed_scale = 2.0
			sp.modifiers = [faster]
			want = 360.0
	sp.spawn_data.all_bullet_speed_data = []
	sp.spawn_data.shared_bullet_speed_data = speed
	var shape := _shape(sp)
	var reach := shape[_farthest(shape)].length()
	var v := _fire(sp)
	step_factory(60)
	var fit := _fit(v, shape)
	assert_lt(fit[2], 0.25, "the same shape")
	assert_gt(fit[0], 1.1, "it grew")
	if want > 0.0:
		assert_almost_eq((fit[0] - 1.0) * reach, want, 0.5, "as far as the speed says")


func test_an_angle_turns_the_shape_while_it_grows() -> void:
	var sp := _gun()
	sp.shape_burst_angle_degrees = 90.0
	var shape := _shape(sp)
	var reach := shape[_farthest(shape)].length()
	var v := _fire(sp)
	step_factory(60)
	# Every bullet flies square to its own radius: the shape turns by
	# atan(way / radius) and grows by the hypotenuse.
	var fit := _fit(v, shape)
	assert_almost_eq(fit[1], rad_to_deg(atan2(200.0, reach)), 0.1, "turned")
	assert_almost_eq(fit[0], Vector2(reach, 200.0).length() / reach, 0.01, "grown")
	assert_lt(fit[2], 0.25, "the same shape")


func test_shrink_meets_in_the_middle_at_one_moment() -> void:
	var sp := _gun(BulletSpawner2D.PATTERN_FROM_HELPER_HEART, 40, 240.0)
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_SHRINK
	var shape := _shape(sp)
	var reach := shape[_farthest(shape)].length()
	var v := _fire(sp)
	step_factory(20)
	assert_almost_eq(_fit(v, shape)[0], (reach - 240.0 * 20 * DT) / reach, 0.01, "smaller")
	assert_lt(_fit(v, shape)[2], 0.25, "the same shape")
	var ticks := int(reach / (240.0 * DT))
	step_factory(ticks - 20)
	for i in v.get_amount_bullets():
		assert_lt(v.get_bullet_transform(i).origin.distance_to(MIDDLE), 240.0 * DT + 0.1, "all there at once")


func test_start_scale_only_moves_the_start(start: float = use_parameters([0.0, 0.25, 2.0])) -> void:
	var sp := _gun()
	sp.shape_burst_start_scale = start
	var shape := _shape(sp)
	var reach := shape[_farthest(shape)].length()
	var v := _fire(sp)
	for i in shape.size():
		assert_almost_eq(v.get_bullet_transform(i).origin, MIDDLE + shape[i] * start, Vector2.ONE * 0.01, "starts scaled")
		if shape[i].length() > 1.0:
			assert_almost_eq(absf(angle_difference(v.get_bullet_transform(i).get_rotation(), shape[i].angle())), 0.0, 0.001, "and aims outward")
	step_factory(60)
	assert_almost_eq(_fit(v, shape)[0], start + 200.0 / reach, 0.01, "grown from there")
	assert_lt(_fit(v, shape)[2], 0.25, "into the shape")


## A turned, mirrored and stretched generator, a spin and a muzzle offset: the
## shape is what the spawner fires there, and so is its middle.
func test_it_follows_the_generator() -> void:
	var sp := _gun(BulletSpawner2D.PATTERN_FROM_HELPER_STAR)
	sp.rotation = 0.7
	sp.scale = Vector2(-1.5, 0.75)
	sp.set_spin_angle_deg(40.0)
	sp.spawn_position_offset = Vector2(35, -10)
	var shape := _shape(sp)
	var v := _fire(sp)
	step_factory(60)
	assert_lt(_fit(v, shape, MIDDLE + Vector2(35, -10))[2], 0.25, "the same shape around the muzzle")


func test_shoot_from_bursts_around_the_given_pose() -> void:
	var sp := _gun()
	var shape := _shape(sp)
	var got: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: got.append(v))
	var at := Vector2(-900, 40)
	assert_true(sp.shoot_from(Transform2D(PI / 2.0, at)))
	step_factory(60)
	var fit := _fit(got[0], shape, at)
	assert_almost_eq(fit[1], 90.0, 0.05, "turned with the pose")
	assert_lt(fit[2], 0.25, "around it")


## A bullet in the very middle has no way out: it stays there and keeps its aim.
func test_a_bullet_in_the_middle_stays() -> void:
	var sp := _gun(BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM)
	sp.helper_custom_transforms = [Transform2D(1.25, Vector2.ZERO), Transform2D(0.0, Vector2(100, 0))]
	var v := _fire(sp)
	assert_almost_eq(v.get_bullet_transform(0).get_rotation(), 1.25, 0.001, "its own aim")
	step_factory(30)
	assert_almost_eq(v.get_bullet_transform(0).origin, MIDDLE, Vector2.ONE * 0.01, "stays")
	assert_almost_eq(v.get_bullet_transform(1).origin, MIDDLE + Vector2(200, 0), Vector2.ONE * 0.01, "flies")


## Nothing to grow (one bullet on the generator, a stacked pattern): an
## ordinary shot, never a standing one.
func test_a_pattern_without_a_size_is_an_ordinary_shot() -> void:
	var sp := _gun(BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.position = Vector2(80000, -65000) # where float32 rounds by 0.008 px
	sp.rotation = 0.5
	var v := _fire(sp)
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(200, 0).rotated(0.5), Vector2.ONE * 0.01, "flies its own way")
	# A hair of rounding between the slots is no shape either.
	var stacked := _gun(BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM)
	stacked.position = Vector2.ZERO
	stacked.helper_custom_transforms = [Transform2D(1.0, Vector2(0.0004, 0)), Transform2D(2.0, Vector2(0, -0.0002))]
	v = _fire(stacked)
	for i in 2:
		assert_almost_eq(v.get_bullet_velocity(i), Vector2(200, 0).rotated(1.0 + i), Vector2.ONE * 0.01, "a stack flies its own ways")


func test_off_changes_nothing_and_leaves_nothing_behind() -> void:
	var sp := _gun()
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_OFF
	sp.shape_burst_start_scale = 0.0
	sp.shape_burst_angle_degrees = 45.0
	var plain := make_spawner(H.make_volley_data(24, 200.0, 20.0), BulletSpawner2D.PATTERN_FROM_HELPER_HEART, 24)
	plain.position = MIDDLE
	assert_eq(Array(sp.collect_spawn_transforms()), Array(plain.collect_spawn_transforms()), "Off: the pattern to the bit")
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_GROW
	var v := _fire(sp)
	v.clear_all_bullets()
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_OFF
	var again := _fire(sp)
	assert_eq(again, v, "reused")
	for i in 24:
		assert_eq(again.get_bullet_speed(i), 200.0, "full speed again")


## Placement rolls come after: the shape's way and speed are the unrolled ones.
func test_position_jitter_does_not_tear_the_shape() -> void:
	var sp := _gun()
	sp.bullet_random_seed = 7
	sp.bullet_position_jitter_max = 6.0
	var shape := _shape(sp)
	var v := _fire(sp)
	var starts := origins(v)
	step_factory(60)
	var reach := shape[_farthest(shape)].length()
	for i in shape.size():
		var moved: Vector2 = v.get_bullet_transform(i).origin - starts[i]
		assert_almost_eq(moved, shape[i] * (200.0 / reach), Vector2.ONE * 0.05, "the way of its place in the shape")


func test_a_formation_that_takes_fewer_bullets_cuts_the_shot() -> void:
	var f := make_formation(5, Vector2(-500, -500))
	var sp := _gun()
	sp.formation_path = sp.get_path_to(f)
	sp.formation_fill_only = true
	var v := _fire(sp)
	assert_eq(v.get_amount_bullets(), 5, "cut to the free slots")
	step_factory(5)
	expect_no_errors()


func test_bad_values_are_refused() -> void:
	var sp := _gun()
	sp.shape_burst_angle_degrees = 30.0
	sp.shape_burst_start_scale = 0.5
	sp.set("shape_burst_mode", 3)
	sp.set("shape_burst_mode", -1)
	sp.shape_burst_angle_degrees = NAN
	sp.shape_burst_angle_degrees = 1e300
	sp.shape_burst_start_scale = -0.1
	sp.shape_burst_start_scale = INF
	expect_error_sequence([
		"BulletSpawner2D: shape_burst_mode must be 0 (Off), 1 (Grow) or 2 (Shrink), keeping the old value.",
		"BulletSpawner2D: shape_burst_mode must be 0 (Off), 1 (Grow) or 2 (Shrink), keeping the old value.",
		"BulletSpawner2D: shape_burst_angle_degrees must be finite, keeping the old value.",
		"BulletSpawner2D: shape_burst_angle_degrees must be finite, keeping the old value.",
		"BulletSpawner2D: shape_burst_start_scale must be finite and >= 0, keeping the old value.",
		"BulletSpawner2D: shape_burst_start_scale must be finite and >= 0, keeping the old value.",
	])
	assert_eq([sp.shape_burst_mode, sp.shape_burst_angle_degrees, sp.shape_burst_start_scale], [1, 30.0, 0.5], "kept")


## Finite but absurd: no broken bullet, no crash.
func test_huge_values_stay_finite(case: Array = use_parameters([[1e30, 0.0], [1e38, 1e30], [3.0, 1e38]])) -> void:
	var sp := _gun()
	sp.shape_burst_start_scale = case[0]
	sp.shape_burst_angle_degrees = case[1]
	sp.pattern_scale = 3.0
	sp.shoot_once()
	step_factory(3)
	for v: BulletVolley2D in sp.get_live_volleys():
		assert_eq(broken_bullets(v), [], "finite")
	sp.collect_spawn_transforms()
	for err in get_errors(): # a shot out of the world may be refused, loudly
		err.handled = true


func test_the_knobs_show_while_it_is_on_and_survive_a_scene() -> void:
	var sp := _gun()
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_OFF
	assert_true(is_editor_visible(sp, &"shape_burst_mode"), "the switch")
	for knob: StringName in [&"shape_burst_angle_degrees", &"shape_burst_start_scale"]:
		assert_false(is_editor_visible(sp, knob), "%s hides while off" % knob)
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_SHRINK
	for knob: StringName in [&"shape_burst_angle_degrees", &"shape_burst_start_scale"]:
		assert_true(is_editor_visible(sp, knob), "%s shows while on" % knob)
	sp.shape_burst_angle_degrees = 12.5
	sp.shape_burst_start_scale = 0.25
	var scene := PackedScene.new()
	for child in sp.get_children():
		child.owner = sp
	assert_eq(scene.pack(sp), OK, "packed")
	assert_eq(ResourceSaver.save(scene, SCENE_PATH), OK, "saved")
	var loaded := ResourceLoader.load(SCENE_PATH, "", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	DirAccess.remove_absolute(ProjectSettings.globalize_path(SCENE_PATH))
	var back := loaded.instantiate() as BulletSpawner2D
	assert_eq([back.shape_burst_mode, back.shape_burst_angle_degrees, back.shape_burst_start_scale], [2, 12.5, 0.25], "loaded")
	back.free()


## The dots stand where the bullets start, the arrows show the way they fly,
## the outline stays the full shape.
func test_the_preview_shows_the_burst() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_SQUARE, 8)
	await idle(6)
	var track := sp.debug_get_preview_track_points()
	sp.shape_burst_mode = BulletSpawner2D.SHAPE_BURST_GROW
	sp.shape_burst_start_scale = 0.5
	sp.shape_burst_angle_degrees = 30.0
	await idle(6)
	var dots := sp.debug_get_preview_dot_points()
	var fired: Array = sp.collect_spawn_transforms()
	var dirs: PackedVector2Array = sp.debug_get_preview_arrows()["dirs"]
	assert_eq(dots.size(), 8, "a dot per bullet")
	for i in dots.size():
		assert_almost_eq(dots[i], (fired[i] as Transform2D).origin - sp.global_position, Vector2.ONE * 0.01, "where it starts")
		assert_almost_eq(dirs[i], dots[i].normalized().rotated(deg_to_rad(30.0)), Vector2.ONE * 0.001, "the way it flies")
	assert_eq(sp.debug_get_preview_track_points(), track, "the outline is the full shape")
	var before: int = sp.debug_get_preview_stats()["rebuilds"]
	sp.shape_burst_start_scale = 0.5
	await idle(3)
	assert_eq(int(sp.debug_get_preview_stats()["rebuilds"]), before, "the same value draws nothing anew")


## Emitter bullets fire a template's burst where they are: a rocket that
## becomes a heart.
func test_a_rocket_bursts_into_a_shape() -> void:
	var heart := _gun()
	var shape := _shape(heart)
	var rocket := make_spawner(H.make_volley_data(1, 100.0, 5.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	rocket.emitter_enabled = true
	rocket.emitter = BulletEmitterData2D.new()
	rocket.emitter.start_delay_sec = 0.5
	rocket.emitter.max_shots = 1
	rocket.emitter_spawner_path = rocket.get_path_to(heart)
	var fired: Array = []
	heart.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: fired.append([v, v.get_bullet_transform(0).origin - shape[0]]))
	assert_true(rocket.shoot_once())
	step_factory(60)
	assert_eq(fired.size(), 1, "one burst")
	assert_lt(_fit(fired[0][0], shape, fired[0][1])[2], 0.25, "a heart around the rocket")
