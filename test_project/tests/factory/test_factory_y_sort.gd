extends BlastTest
## BulletFactory2D's Y-Sorting: bullets drawn in rows among the children of a
## y-sorted node. Pinned here: every bullet is in exactly one row, where it is and
## at the height it is; what shares a row; which node they are sorted in; and what
## happens as nodes, looks and switches come and go. (How it looks on a screen:
## tools/showcase, checked in a window.)

var world: Node2D


func before_each() -> void:
	await super()
	world = Node2D.new()
	world.y_sort_enabled = true
	add(world)


func after_each() -> void:
	if is_instance_valid(factory):
		factory.y_sort_bullets = false # a freed world is no missing one
	await super()


func _sort(step := 8.0) -> void:
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_step = step
	factory.y_sort_bullets = true


## A volley of still bullets at these places.
func _at(points: Array, change := Callable()) -> BulletVolley2D:
	var d := H.make_volley_data(points.size(), 0.0, 60.0)
	d.transforms = H.transforms_at(points)
	if change.is_valid():
		change.call(d)
	return factory.spawn_volley(d)


## Resumes at the end of a frame: everything it shows is there.
func _frame(count := 1) -> void:
	for i in count:
		await get_tree().create_timer(0.0).timeout


func _drawn() -> Array:
	return YSortProbe.new(factory, world).drawn()


func _problems(volleys: Array, step := 8.0) -> Array:
	return YSortProbe.new(factory, world).problems(volleys, step)


func test_every_bullet_is_in_the_row_of_its_height() -> void:
	_sort()
	var points := []
	for i in 200:
		points.append(Vector2(i * 7 % 311, (i * 53) % 401 - 200))
	var v := _at(points)
	await idle(2)
	assert_eq(_problems([v]), [], "in their rows")
	var ys := []
	for row: Dictionary in factory.debug_get_y_sort_rows():
		ys.append(row.y)
		assert_eq(row.has_colors, false, "nobody asked for colors")
	var sorted := ys.duplicate()
	sorted.sort()
	assert_eq(ys, sorted, "described from top to bottom")
	var stats := factory.debug_get_y_sort_stats()
	assert_eq([stats.active, stats.root, stats.looks, stats.rows, stats.bullets], [true, world, 1, ys.size(), 200], "the books")


func test_moving_bullets_change_rows_and_the_empty_ones_hide() -> void:
	_sort()
	var d := H.make_volley_data(6, 240.0, 60.0)
	d.transforms = H.transforms_at([Vector2.ZERO, Vector2(10, 0), Vector2(20, 3), Vector2(30, -9), Vector2(40, 0), Vector2(50, 0)])
	var v := factory.spawn_volley(d)
	v.set_bullet_direction(0, Vector2.DOWN)
	v.set_bullet_direction(1, Vector2.UP)
	for i in 150: # farther than a hidden row is kept for
		await idle(1)
		assert_eq(_problems([v]), [], "frame %d" % i)
	assert_lt(factory.debug_get_y_sort_stats().rows, 7, "no row without a bullet")


func test_bullets_that_look_the_same_share_rows() -> void:
	_sort()
	var a := H.make_volley_data(3, 0.0, 60.0)
	a.transforms = H.transforms_at([Vector2(0, 4), Vector2(9, 4), Vector2(18, 4)])
	a.texture = H.make_texture(8)
	var first := factory.spawn_volley(a)
	var second := factory.spawn_volley(a)
	await idle(2)
	var stats := factory.debug_get_y_sort_stats()
	assert_eq([stats.looks, stats.rows, stats.bullets], [1, 1, 6], "two volleys of the same data: one row")
	second.z_index = 3
	second.teleport_bullet(0, Vector2(0, 5))
	await idle(2)
	stats = factory.debug_get_y_sort_stats()
	assert_eq([stats.looks, stats.rows], [2, 2], "another z index is another look")
	assert_eq(factory.debug_get_y_sort_rows().map(func(row: Dictionary) -> int: return row.z_index), [0, 3], "each with its own")
	assert_eq(_problems([first, second]), [], "nobody is lost")


## A volley that fades or is tinted needs no rows of its own.
func test_modulate_and_bullet_colors_go_into_the_bullets() -> void:
	_sort()
	get_viewport().use_hdr_2d = false
	var plain := _at([Vector2(0, 100)])
	var tinted := _at([Vector2(10, 100)])
	tinted.modulate = Color(1, 0.5, 0.25, 0.5)
	tinted.self_modulate = Color(0.5, 1, 1, 1)
	var colored := _at([Vector2(20, 100), Vector2(30, 100)], func(d: BulletVolleyData2D) -> void:
		d.use_bullet_colors = true
		d.bullet_colors = PackedColorArray([Color.RED, Color.BLUE]))
	colored.modulate = Color(1, 1, 1, 0.5)
	await idle(2)
	var by_x := {}
	for one: Array in _drawn():
		by_x[roundi((one[0] as Transform2D).origin.x)] = one[2]
	assert_eq(by_x, {0: Color.WHITE, 10: Color(0.5, 0.5, 0.25, 0.5), 20: Color(1, 0, 0, 0.5), 30: Color(0, 0, 1, 0.5)}, "multiplied")
	assert_eq(_problems([plain, tinted, colored]), [], "all there")
	get_viewport().use_hdr_2d = true
	tinted.teleport_bullet(0, Vector2(10, 101))
	await idle(2)
	var here := _drawn().filter(func(one: Array) -> bool: return roundi((one[0] as Transform2D).origin.x) == 10)
	assert_eq(here[0][2], Color(0.5, 0.5, 0.25, 0.5).srgb_to_linear(), "a modulate is sRGB to an HDR viewport, the color of a bullet is not")


func test_where_the_sorted_node_and_the_volley_stand_does_not_matter() -> void:
	world.position = Vector2(300, -70)
	world.rotation = 0.4
	world.scale = Vector2(2, 0.5)
	_sort()
	var v := _at([Vector2(0, 0), Vector2(100, 0), Vector2(0, 100), Vector2(-40, 77)])
	v.set_bullet_transform(1, Transform2D(1.0, Vector2(2, 3), 0.0, Vector2(100, 0)))
	await idle(2)
	assert_eq(_problems([v]), [], "a node that is moved, turned and stretched")
	var poses := _drawn().map(func(one: Array) -> Transform2D: return one[0])
	for i in 4:
		var pose := v.get_bullet_transform(i)
		# Drawn through the inverse of the node and back: 0.00003 px of rounding on arm64.
		assert_true(poses.any(func(t: Transform2D) -> bool: return same_pose(t, pose)), "bullet %d is turned and sized as ever: %s in %s" % [i, pose, poses])
	world.position += Vector2(0, 500)
	await idle(3)
	assert_eq(_problems([v]), [], "it moved on, the bullets did not")
	world.scale = Vector2.ZERO
	await idle(2)
	assert_eq(_drawn(), [], "nothing can be shown in a node of no size")
	world.scale = Vector2.ONE
	await idle(2)
	assert_eq(_problems([v]), [], "and back")


func test_the_offset_counts_for_the_order_only() -> void:
	_sort()
	var v := _at([Vector2(0, 100)], func(d: BulletVolleyData2D) -> void: d.y_sort_offset = 40.0)
	await idle(2)
	assert_eq(v.y_sort_offset, 40.0, "from the data")
	assert_almost_eq(float(_drawn()[0][1]), 144.0, 4.0, "sorted 40 px farther down")
	assert_eq((_drawn()[0][0] as Transform2D).origin, Vector2(0, 100), "drawn where it is")
	v.y_sort_offset = -20.0
	await idle(1)
	assert_almost_eq(float(_drawn()[0][1]), 84.0, 4.0, "in flight")
	v.y_sort_offset = NAN
	expect_error_sequence(["BulletVolley2D: y_sort_offset must be finite, keeping the old value."])
	assert_eq(v.y_sort_offset, -20.0)


func test_the_nearest_sorting_node_above_is_found() -> void:
	var own := BulletFactory2D.new()
	own.y_sort_bullets = true
	var between := Node.new() # no CanvasItem: the search goes on above it
	world.add_child(between)
	between.add_child(own)
	await idle(2)
	assert_eq(own.debug_get_y_sort_stats().root, world, "through a plain node")
	var nearer := Node2D.new()
	nearer.y_sort_enabled = true
	world.add_child(nearer)
	own.reparent(nearer)
	await idle(2)
	assert_eq(own.debug_get_y_sort_stats().root, nearer, "the nearest one")
	nearer.y_sort_enabled = false
	await idle(2)
	assert_eq(own.debug_get_y_sort_stats().root, world, "its sorting was switched off")
	own.y_sort_enabled = true
	world.y_sort_enabled = false
	await idle(2)
	assert_eq(own.debug_get_y_sort_stats().root, own, "at last the factory itself")
	expect_warning_sequence([])


func test_without_a_sorting_node_the_bullets_are_drawn_as_ever() -> void:
	factory.y_sort_bullets = true
	await idle(3)
	expect_warning_sequence([], "nothing to say while nobody shoots")
	var v := _at([Vector2(0, 50)])
	await idle(4)
	expect_warning_sequence(["BulletFactory2D: y_sort_bullets is on but no node above the factory has Y Sort Enabled on: the bullets are drawn unsorted. Switch it on for the node that holds your characters and put the factory below it, or point y_sort_root at that node."])
	assert_eq(factory.debug_get_y_sort_stats().active, false)
	assert_eq(v.multimesh.buffer.size(), 8, "it draws itself")
	assert_eq(v.multimesh.buffer[7], 50.0, "it draws itself")
	factory.y_sort_root = ^"nowhere"
	await idle(3)
	expect_warning_sequence(["BulletFactory2D: y_sort_bullets is on but y_sort_root (nowhere) names no CanvasItem in the tree with Y Sort Enabled on: the bullets are drawn unsorted."])
	factory.y_sort_root = factory.get_path_to(world)
	world.y_sort_enabled = false
	await idle(3)
	expect_warning_sequence(["BulletFactory2D: y_sort_bullets is on but y_sort_root (%s) names no CanvasItem in the tree with Y Sort Enabled on: the bullets are drawn unsorted." % factory.y_sort_root])
	world.y_sort_enabled = true # the game got around to it
	await idle(3)
	assert_eq(_problems([v]), [], "sorted from then on")


func test_switched_on_and_off_in_flight() -> void:
	var v := _at([Vector2(0, 100), Vector2(0, 200)])
	await idle(2)
	_sort()
	await idle(2)
	assert_eq(_problems([v]), [], "on")
	assert_true(v.visible, "the node never says it is hidden")
	v.teleport_bullet(0, Vector2(5, 300))
	await idle(2)
	assert_eq(_problems([v]), [], "moved")
	factory.y_sort_bullets = false
	await idle(2)
	assert_eq(factory.debug_get_y_sort_rows().size(), 0, "off")
	assert_eq(v.multimesh.buffer[7], 300.0, "it draws itself again, where it is now")


func test_the_sorted_node_goes_and_another_comes() -> void:
	_sort()
	var v := _at([Vector2(0, 100)])
	await idle(2)
	world.free()
	await idle(3)
	expect_warning_sequence(["BulletFactory2D: y_sort_bullets is on but y_sort_root ("])
	assert_eq(factory.debug_get_y_sort_rows().size(), 0, "nowhere to be sorted in")
	assert_eq(v.multimesh.buffer[7], 100.0, "it draws itself")
	world = Node2D.new()
	world.y_sort_enabled = true
	add(world)
	factory.y_sort_root = factory.get_path_to(world)
	await idle(2)
	assert_eq(_problems([v]), [], "the next level")


func test_the_factory_moves_to_another_place() -> void:
	_sort()
	var v := _at([Vector2(0, 100)])
	await idle(2)
	var parent := factory.get_parent()
	parent.remove_child(factory)
	assert_eq(factory.debug_get_y_sort_rows().size(), 0, "nothing stays behind in the world")
	parent.add_child(factory)
	await idle(3)
	assert_eq(_problems([v]), [], "sorted again")


func test_hidden_cleared_and_parked_volleys_show_nothing() -> void:
	_sort()
	var v := _at([Vector2(0, 100), Vector2(0, 200)])
	var other := _at([Vector2(50, 100)])
	await idle(2)
	v.visible = false
	await idle(1)
	assert_eq(_drawn().size(), 1, "hidden by a script")
	v.visible = true
	await idle(1)
	assert_eq(_problems([v, other]), [], "shown again")
	v.disable_bullet(0)
	await idle(2)
	assert_eq(_problems([v, other]), [], "one frozen")
	v.enable_bullet(0)
	await idle(2)
	assert_eq(_problems([v, other]), [], "and woken")
	other.free()
	await idle(1)
	assert_eq(_problems([v]), [], "one freed")
	factory.clear_active_bullets()
	await idle(1)
	assert_eq(_drawn(), [], "all cleared")
	var again := _at([Vector2(0, 40), Vector2(0, 50)])
	await idle(2)
	assert_eq(_problems([again]), [], "a volley from the pool")
	factory.reset()
	await idle(2)
	assert_eq(_drawn(), [], "a reset")


func test_bullets_moved_while_the_factory_is_paused() -> void:
	_sort()
	for smooth in [BulletFactory2D.INTERPOLATION_OFF, BulletFactory2D.INTERPOLATION_ON]:
		factory.physics_interpolation = smooth
		var v := _at([Vector2(0, 100)])
		await idle(2)
		factory.set_is_factory_processing_bullets(false)
		v.teleport_bullet(0, Vector2(7, 400))
		await idle(2)
		assert_eq(_drawn().map(func(one: Array) -> Vector2: return (one[0] as Transform2D).origin), [Vector2(7, 400)], "shown while paused (%d)" % smooth)
		factory.set_is_factory_processing_bullets(true)
		factory.clear_active_bullets()
		await idle(2)


func test_interpolated_bullets_are_drawn_between_their_steps() -> void:
	_sort()
	get_tree().physics_interpolation = true
	var d := H.make_volley_data(3, 600.0, 60.0)
	d.transforms = [Transform2D(PI / 2, Vector2.ZERO), Transform2D(0.3, Vector2(50, 0)), Transform2D(-1, Vector2(100, 0))]
	d.all_bullet_rotation_data = [H.make_rotation(5.0)] as Array[BulletRotationData2D]
	d.tile_all_bullet_rotation_data = true
	var v := factory.spawn_volley(d)
	for i in 20:
		await _frame()
		assert_eq(_problems([v]), [], "frame %d" % i)
	get_tree().physics_interpolation = false
	await _frame(2)
	assert_eq(_problems([v]), [], "off again")


func test_dressed_bullets() -> void:
	_sort()
	get_tree().physics_interpolation = true
	var d := H.make_volley_data(4, 200.0, 60.0)
	d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	var v := factory.spawn_volley(d)
	await idle(10)
	var rows := factory.debug_get_y_sort_rows()
	assert_gt(rows.size(), 0, "in rows")
	var count := 0
	for row: Dictionary in rows:
		assert_eq(row.material, v.material.get_rid(), "drawn by the look's shader")
		assert_eq(row.stride, 12, "with its numbers")
		count += row.bullets
	assert_eq(count, 4)
	v.set_look(null)
	await _frame(2)
	assert_eq(_problems([v]), [], "undressed in flight")
	get_tree().physics_interpolation = false


func test_trails_go_with_their_bullets() -> void:
	_sort()
	var layer := H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 2)
	layer.offset = Vector2(-30, 0)
	layer.z_index = -1
	layer.self_modulate = Color(1, 1, 1, 0.5)
	var v := _at([Vector2(0, 100), Vector2(0, 200)], func(d: BulletVolleyData2D) -> void:
		d.effect_layers = [layer] as Array[EffectLayerData2D]
		d.z_index = 4)
	await idle(3)
	var probe := YSortProbe.new(factory, world)
	var bullets := probe.drawn()
	var trails := probe.drawn(YSortProbe.Kind.TRAIL)
	assert_eq([bullets.size(), trails.size()], [2, 2], "each with its own")
	for k in 2:
		assert_eq((trails[k][0] as Transform2D).origin, (bullets[k][0] as Transform2D).origin + Vector2(-30, 0), "behind it")
		assert_eq(trails[k][1], bullets[k][1], "in the row of its bullet")
		assert_eq(trails[k][2], Color(1, 1, 1, 0.5), "as its layer says")
		assert_eq([trails[k][3].z_index, bullets[k][3].z_index], [4, 4], "a z index of its own would take it out of the order of the characters")
		assert_lt(trails[k][3].index, bullets[k][3].index, "under its bullet all the same")
	v.disable_bullet(0)
	await idle(2)
	assert_eq([probe.drawn().size(), probe.drawn(YSortProbe.Kind.TRAIL).size()], [1, 1], "both gone with the bullet")


func test_a_volley_with_shader_numbers_of_its_own() -> void:
	_sort()
	var shader := Shader.new()
	shader.code = "shader_type canvas_item;\ninstance uniform float heat = 0.0;\nvoid fragment() { COLOR.r = heat; }"
	var material := ShaderMaterial.new()
	material.shader = shader
	var volleys := []
	for heat: float in [0.25, 0.75]:
		volleys.append(_at([Vector2(heat * 100, 100)], func(d: BulletVolleyData2D) -> void:
			d.material = material
			d.instance_shader_parameters = {"heat": heat}))
	await idle(2)
	var seen := {}
	for one: Array in _drawn():
		seen[roundi((one[0] as Transform2D).origin.x)] = RenderingServer.canvas_item_get_instance_shader_parameter(one[3].item, &"heat")
	assert_eq(seen, {25: 0.25, 75: 0.75}, "each keeps its own")
	assert_eq(_problems(volleys), [], "all there")


## A thousand different steps: whatever happens, the rows are the bullets.
func test_fuzz_the_rows_are_always_the_bullets(battle: int = use_parameters(range(int(OS.get_environment("Y_SORT_SEEDS")) if OS.has_environment("Y_SORT_SEEDS") else 12))) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 1000 + battle
	var step: float = [1.0, 8.0, 25.0][battle % 3]
	_sort(step)
	get_tree().physics_interpolation = battle % 2 == 1
	var textures := [H.make_texture(8), H.make_texture(12), null]
	var volleys: Array = []
	var frames := H.make_effect_frames(3, 20.0)
	for turn in 60:
		volleys = volleys.filter(func(v: Variant) -> bool: return is_instance_valid(v))
		var v: BulletVolley2D = volleys[rng.randi() % volleys.size()] if not volleys.is_empty() else null
		match rng.randi() % 12:
			0, 1, 2:
				var d := H.make_volley_data(rng.randi_range(1, 40), rng.randf_range(0, 900), rng.randf_range(0.1, 2.0))
				var places := []
				for i in d.transforms.size():
					places.append(Transform2D(rng.randf() * TAU, Vector2(rng.randf_range(-900, 900), rng.randf_range(-900, 900))))
				d.transforms = places
				d.texture = textures[rng.randi() % 3]
				if rng.randf() < 0.3:
					d.sprite_frames = frames
				if rng.randf() < 0.3:
					d.use_bullet_colors = true
					d.bullet_colors = PackedColorArray([Color(rng.randf(), 1, 1)])
					d.tile_bullet_colors = true
				d.y_sort_offset = rng.randf_range(-50, 50)
				volleys.append(factory.spawn_volley(d))
			3:
				if v != null:
					v.modulate = Color(rng.randf(), rng.randf(), 1, 1)
			4:
				if v != null and v.is_volley_active():
					v.teleport_shift_all_bullets(Vector2(rng.randf_range(-300, 300), rng.randf_range(-3000, 3000)))
			5:
				if v != null:
					v.free()
			6:
				world.position = Vector2(rng.randf_range(-200, 200), rng.randf_range(-200, 200))
				world.rotation = rng.randf_range(-1, 1)
			7:
				if v != null and v.is_volley_active():
					v.visible = not v.visible
			8:
				factory.y_sort_bullets = false
				await idle(1)
				factory.y_sort_bullets = true
			9:
				factory.clear_active_bullets()
			10:
				if v != null and v.is_volley_active():
					v.disable_bullet(rng.randi() % v.get_amount_bullets())
			11:
				factory.time_scale = rng.randf_range(0, 2)
		await _frame(rng.randi_range(1, 4))
		var live := {}
		for one in volleys:
			if is_instance_valid(one):
				live[one] = true # a pooled volley comes back as another one
		var problems := _problems(live.keys().filter(func(one: BulletVolley2D) -> bool: return one.is_volley_active()), step)
		assert_eq(problems.slice(0, 3), [], "battle %d turn %d" % [battle, turn])
		if not problems.is_empty():
			break
	get_tree().physics_interpolation = false
	factory.time_scale = 1.0
	expect_warning_sequence([])


func test_bad_steps_are_refused() -> void:
	for bad: float in [0.0, 0.5, -3.0, NAN, INF]:
		factory.y_sort_step = bad
		expect_error_sequence(["BulletFactory2D: y_sort_step must be finite and >= 1, keeping the old value."])
	assert_eq(factory.y_sort_step, 8.0)


func test_shells_share_rows_at_the_bullet_offset_and_follow_live_edits() -> void:
	_sort()
	var a := _at([Vector2(50, 20), Vector2(70, 32)])
	var b := _at([Vector2(80, 60)])
	b.y_sort_offset = -40
	var ice := BulletStatus2D.new()
	ice.surface = BulletStatus2D.SURFACE_ICE
	ice.grow_sec = 0.0
	a.all_bullets_add_status(ice)
	b.bullet_add_status(0, ice)
	step_factory()
	var probe := YSortProbe.new(factory, world)
	var rows := probe.rows(YSortProbe.Kind.SHELL)
	assert_eq(rows.size(), 2)
	assert_eq(probe.drawn(YSortProbe.Kind.SHELL).size(), 3)
	if rows.size() == 2:
		assert_eq(rows[0].bullets, 2)
		assert_eq(rows[0].y, 24.0)
		assert_gt(rows[0].index, probe.rows(YSortProbe.Kind.BULLET)[0].index)
		assert_almost_eq(rows[0].buffer[11], 16 * 1.35, 0.001)
	factory.is_factory_processing_bullets = false
	ice.bullet_shell_scale = 0
	assert_eq(probe.rows(YSortProbe.Kind.SHELL), [])
	ice.bullet_shell_scale = 1
	a.hide()
	assert_eq(probe.drawn(YSortProbe.Kind.SHELL).size(), 1)
	b.clear_all_bullets()
	assert_eq(probe.rows(YSortProbe.Kind.SHELL), [])
	a.show()
	assert_eq(probe.drawn(YSortProbe.Kind.SHELL).size(), 2)
	factory.y_sort_bullets = false
	assert_eq(probe.rows(YSortProbe.Kind.SHELL), [])
	assert_eq(factory.debug_get_status_shells()[0].count, 2)


func test_the_clock_of_a_status_never_travels_as_a_half_float() -> void:
	# Compatibility keeps INSTANCE_CUSTOM as half floats: after a minute the
	# picture of a status stood still. The clock is the free float of the pose.
	_sort()
	var v := _at([Vector2(40, 50)])
	var ice := BulletStatus2D.new()
	ice.surface = BulletStatus2D.SURFACE_ICE
	ice.grow_sec = 0.0
	ice.duration_sec = 0.0
	v.bullet_add_status(0, ice)
	ice.surface_speed = 1000.0
	step_factory(60)
	var clock: float = factory.debug_get_status_shells()[0].clocks[0]
	assert_almost_eq(clock, 1000.0, 1.0, "it has run all the time")
	var rows := YSortProbe.new(factory, world).rows(YSortProbe.Kind.SHELL)
	assert_eq(rows.size(), 1, "one shell")
	var buffer: PackedFloat32Array = rows[0].buffer
	assert_almost_eq(buffer[6], clock, 0.01, "in full precision")
	for k in range(8, 12):
		assert_lt(absf(buffer[k]), 100.0, "custom number %d stays small" % (k - 8))
