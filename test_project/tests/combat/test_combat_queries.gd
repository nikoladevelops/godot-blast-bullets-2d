extends BlastTest
## Who is near: BulletFactory2D.get_hurtboxes_in_circle and get_nearest_hurtbox
## give exactly the hurtboxes an explosion would reach, the nearest first, and
## refuse broken arguments.


func _box(at: Vector2, radius := 10.0, layer := 1) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.position = at
	h.hit_radius = radius
	h.collision_layer = layer
	h.max_health = 1e9
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	return add(h) as BulletHurtbox2D


func _shaped(at: Vector2, shape: Shape2D, turned := 0.0, scaled := Vector2.ONE) -> BulletHurtbox2D:
	var h := _box(at)
	var c := CollisionShape2D.new()
	c.shape = shape
	c.position = Vector2(6, -4)
	h.add_child(c)
	h.rotation = turned
	h.scale = scaled
	return h


func test_the_nearest_first_by_layer_and_reach() -> void:
	var near := _box(Vector2(30, 0))
	var wide := _box(Vector2(100, 0), 80.0) # its edge is 20 px away, like the one of `near`
	var far := _box(Vector2(0, 109))
	var out := _box(Vector2(0, -111))
	var other := _box(Vector2(-20, 0), 10.0, 2)
	make_area(Vector2(0, 20), Vector2(10, 10), 1) # no hurtbox
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2.ZERO, 100.0)), [other, near, wide, far], "all layers; on a tie the nearer middle")
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2.ZERO, 100.0, 1)), [near, wide, far], "one layer")
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2.ZERO, 5.0)), [], "nobody")
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2(0, -111), 0.0)), [out], "a point")
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO), other)
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO, 1), near)
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO, 1, 19.0), "too far")
	assert_same(factory.get_nearest_hurtbox(Vector2(100, 0), 1), wide, "inside its circle")
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO, 4), "no such layer")


func test_whom_to_leave_out() -> void:
	var enemy := Node2D.new()
	add(enemy)
	var own := BulletHurtbox2D.new()
	enemy.add_child(own)
	var next := _box(Vector2(300, 0))
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO, 0, INF, own), next, "a hurtbox")
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO, 0, INF, enemy), next, "whoever has it below")
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO, 0, INF, null), own)
	var gone := Node2D.new()
	gone.free()
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO, 0, INF, gone))
	expect_errors_containing("BulletFactory2D.get_nearest_hurtbox: except", 1)


func test_whom_no_bullet_can_hit_is_nobody() -> void:
	var dead := _box(Vector2(10, 0))
	var off := _box(Vector2(20, 0))
	off.monitorable = false
	var leaving := _box(Vector2(30, 0))
	var asleep := _box(Vector2(40, 0))
	asleep.process_mode = Node.PROCESS_MODE_DISABLED # leaves the physics
	var bare := _box(Vector2(50, 0), 0.0) # without a shape
	var elsewhere := BulletHurtbox2D.new()
	var viewport := SubViewport.new()
	viewport.world_2d = World2D.new()
	add(viewport)
	viewport.add_child(elsewhere)
	var out := _box(Vector2(5, 0))
	out.get_parent().remove_child(out)
	var here := _box(Vector2(60, 0))
	assert_not_null(bare)
	dead.kill()
	leaving.queue_free()
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2.ZERO, 1000.0)), [here])
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO), here)
	dead.revive()
	await idle(1)
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO), dead, "back again")
	out.free()


func test_nobody_is_left_but_the_dead() -> void:
	var dead := _box(Vector2(10, 0))
	dead.kill()
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO), "however far one may look")
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO, 0, 1e30))


func test_a_new_and_a_moved_one_are_found_at_once() -> void:
	var h := _box(Vector2(500, 0))
	assert_same(factory.get_nearest_hurtbox(Vector2.ZERO, 0, 495.0), h, "in the frame it came")
	h.position = Vector2(50, 0)
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2.ZERO, 45.0)), [h], "where it stands now")


## Random crowds of every shape, against whom an explosion really reaches.
func test_the_same_ones_an_explosion_reaches() -> void:
	var dice := RandomNumberGenerator.new()
	dice.seed = 12
	var capsule := CapsuleShape2D.new()
	capsule.radius = 9.0
	capsule.height = 50.0
	var box := RectangleShape2D.new()
	box.size = Vector2(60, 16)
	var wedge := ConvexPolygonShape2D.new()
	wedge.points = PackedVector2Array([Vector2(-20, -10), Vector2(30, 0), Vector2(-20, 25)])
	var circle := CircleShape2D.new()
	circle.radius = 14.0
	for i in 60:
		var at := Vector2(dice.randf_range(-400, 400), dice.randf_range(-400, 400))
		if i % 2 == 0:
			_box(at, dice.randf_range(2.0, 30.0), 1 << (i % 3)).scale = Vector2.ONE * dice.randf_range(0.5, 2.0)
		else:
			var h := _shaped(at, [capsule, box, wedge, circle][i / 2 % 4], dice.randf() * TAU, Vector2.ONE * dice.randf_range(0.5, 2.0))
			h.collision_layer = 1 << (i % 3)
			if i % 10 == 1:
				var off := CollisionShape2D.new()
				off.shape = circle
				off.position = Vector2(120, 0)
				off.disabled = true
				h.add_child(off)
	await idle(3)
	var reached: Array = []
	factory.explosion_hit.connect(func(target: Object, _e: BulletExplosion2D, _at: Vector2, _damage: float) -> void: reached.append(target))
	var blast := BulletExplosion2D.new()
	blast.damage = 1.0
	var met := 0
	for k in 40:
		reached.clear()
		var at := Vector2(dice.randf_range(-400, 400), dice.randf_range(-400, 400))
		var mask := [0, 1, 6][k % 3] as int
		blast.radius = dice.randf_range(10.0, 300.0)
		factory.explode(blast, at, 0.0, 1.0, Color.WHITE, mask)
		await idle(1)
		var near := Array(factory.get_hurtboxes_in_circle(at, blast.radius, mask))
		met += near.size()
		var first := factory.get_nearest_hurtbox(at, mask, blast.radius)
		assert_true(first == (null if near.is_empty() else near[0]), "the nearest is the first of all")
		var ids := func(list: Array) -> Array:
			var out := list.map(func(o: Object) -> int: return o.get_instance_id())
			out.sort()
			return out
		assert_eq(ids.call(near), ids.call(reached), "round %d" % k)
	assert_gt(met, 200, "not all of them empty")


func test_refused_arguments() -> void:
	_box(Vector2.ZERO)
	var circle := "BulletFactory2D.get_hurtboxes_in_circle: center must be finite, radius a finite number >= 0, nobody found."
	var layers := ": collision_mask must be between 0 and 4294967295 (0 = every layer), nobody found."
	for bad: Array in [[Vector2(NAN, 0), 1.0], [Vector2.ZERO, INF], [Vector2.ZERO, NAN], [Vector2.ZERO, -1.0]]:
		assert_eq(factory.get_hurtboxes_in_circle(bad[0], bad[1]).size(), 0)
		expect_error_sequence([circle])
	assert_eq(factory.get_hurtboxes_in_circle(Vector2.ZERO, 5.0, -1).size(), 0)
	expect_error_sequence(["BulletFactory2D.get_hurtboxes_in_circle" + layers])
	var nearest := "BulletFactory2D.get_nearest_hurtbox: position must be finite, max_distance a number >= 0, nobody found."
	for bad: Array in [[Vector2(INF, 0), 1.0], [Vector2.ZERO, NAN], [Vector2.ZERO, -1.0]]:
		assert_null(factory.get_nearest_hurtbox(bad[0], 0, bad[1]))
		expect_error_sequence([nearest])
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO, 1 << 32))
	expect_error_sequence(["BulletFactory2D.get_nearest_hurtbox" + layers])


func test_rotated_non_uniform_circle_and_capsule_match_exact_shape() -> void:
	# Own-shape circle: r=20, scale=(2, 1), rot=PI/4 -> major=40 along 45 deg, minor=20 along 135 deg.
	var own := _box(Vector2.ZERO, 20.0)
	own.scale = Vector2(2.0, 1.0)
	own.rotation = PI * 0.25

	# CollisionShape2D circle with the same rotated non-uniform scale at (400, 0).
	var circle_shape := CircleShape2D.new()
	circle_shape.radius = 20.0
	var shaped_circle := _box(Vector2(400, 0))
	var cs_circle := CollisionShape2D.new()
	cs_circle.shape = circle_shape
	shaped_circle.add_child(cs_circle)
	shaped_circle.scale = Vector2(2.0, 1.0)
	shaped_circle.rotation = PI * 0.25

	# Capsule: r=10, height=60 (half=20), scale=(1, 2), rot=PI/4
	# Local X (45 deg): width = 10; local Y (135 deg): length = 2 * (20 + 10) = 60.
	var cap_shape := CapsuleShape2D.new()
	cap_shape.radius = 10.0
	cap_shape.height = 60.0
	var shaped_cap := _box(Vector2(800, 0))
	var cs_cap := CollisionShape2D.new()
	cs_cap.shape = cap_shape
	shaped_cap.add_child(cs_cap)
	shaped_cap.scale = Vector2(1.0, 2.0)
	shaped_cap.rotation = PI * 0.25

	# Skewed capsule: r=10, height=60, scale=(2, 1), skew=0.5 at (1200, 0).
	var skewed_cap := _box(Vector2(1200, 0))
	var cs_skew := CollisionShape2D.new()
	cs_skew.shape = cap_shape
	skewed_cap.add_child(cs_skew)
	skewed_cap.transform = Transform2D(0.0, Vector2(2.0, 1.0), 0.5, Vector2(1200, 0))

	await idle(2)

	var d45 := Vector2(cos(PI * 0.25), sin(PI * 0.25))
	var d135 := Vector2(-sin(PI * 0.25), cos(PI * 0.25))
	var blast := BulletExplosion2D.new()
	blast.radius = 1.0
	blast.damage = 1.0
	var hit_list: Array = []
	factory.explosion_hit.connect(func(target: Object, _e: BulletExplosion2D, _at: Vector2, _d: float) -> void: hit_list.append(target))

	var check_point := func(label: String, pt: Vector2, expected: BulletHurtbox2D) -> void:
		var in_circle := Array(factory.get_hurtboxes_in_circle(pt, 1.0))
		var nearest := factory.get_nearest_hurtbox(pt, 0, 1.0)
		hit_list.clear()
		factory.explode(blast, pt)
		await idle(1)
		if expected != null:
			assert_eq(in_circle, [expected], label + ": get_hurtboxes_in_circle")
			assert_same(nearest, expected, label + ": get_nearest_hurtbox")
			assert_eq(hit_list, [expected], label + ": explode")
		else:
			assert_eq(in_circle, [], label + ": get_hurtboxes_in_circle")
			assert_null(nearest, label + ": get_nearest_hurtbox")
			assert_eq(hit_list, [], label + ": explode")

	# Own circle: major=40 along 45 deg, minor=20 along 135 deg
	await check_point.call("own_major_in", d45 * 36.0, own)
	await check_point.call("own_major_out", d45 * 43.0, null)
	await check_point.call("own_minor_in", d135 * 18.0, own)
	await check_point.call("own_minor_out", d135 * 26.0, null)
	# Off-axis 0 deg: exact ellipse boundary is 25.30 (old circle approximation said 31.62)
	await check_point.call("own_0deg_in", Vector2(24.0, 0.0), own)
	await check_point.call("own_0deg_out", Vector2(28.0, 0.0), null)

	# CollisionShape2D circle: same geometry shifted to (400, 0)
	await check_point.call("cs_circle_major_in", Vector2(400, 0) + d45 * 36.0, shaped_circle)
	await check_point.call("cs_circle_minor_out", Vector2(400, 0) + d135 * 26.0, null)
	await check_point.call("cs_circle_0deg_out", Vector2(428, 0), null)

	# Capsule: local X (45 deg) reach=10, local Y (135 deg) reach=60
	await check_point.call("cap_tip_in", Vector2(800, 0) + d135 * 58.0, shaped_cap)
	await check_point.call("cap_tip_out", Vector2(800, 0) + d135 * 63.0, null)
	await check_point.call("cap_side_in", Vector2(800, 0) + d45 * 8.0, shaped_cap)
	await check_point.call("cap_side_out", Vector2(800, 0) + d45 * 13.0, null)

	# Skewed capsule: col0=(2,0), col1=(-sin0.5, cos0.5)=(-0.479, 0.878)
	# Tip at local (0, 30) -> world (-14.38, 26.33); opposite corner (+15, +26) is inside AABB but outside capsule.
	await check_point.call("skew_cap_tip_in", Vector2(1200, 0) + Vector2(-13.5, 25.0), skewed_cap)
	await check_point.call("skew_cap_box_corner_out", Vector2(1200, 0) + Vector2(15.0, 26.0), null)


func test_unconfigured_or_empty_shapes_are_not_matched_at_origin() -> void:
	var empty_conv := _box(Vector2(5000, 5000))
	var cs_conv := CollisionShape2D.new()
	cs_conv.shape = ConvexPolygonShape2D.new()
	empty_conv.add_child(cs_conv)

	var empty_conc := _box(Vector2(5000, 5000))
	var cs_conc := CollisionShape2D.new()
	cs_conc.shape = ConcavePolygonShape2D.new()
	empty_conc.add_child(cs_conc)

	var null_box := _box(Vector2(5000, 5000))
	var cs_null := CollisionShape2D.new()
	null_box.add_child(cs_null)

	await idle(2)
	assert_eq(Array(factory.get_hurtboxes_in_circle(Vector2.ZERO, 10.0, 1)), [], "empty shapes at (5000, 5000) must not match origin")
	assert_null(factory.get_nearest_hurtbox(Vector2.ZERO, 1, 10.0), "nearest at origin ignores empty shapes")
	expect_errors_containing("!shape->is_configured()", 2)


