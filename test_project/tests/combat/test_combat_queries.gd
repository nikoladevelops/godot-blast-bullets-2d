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
