extends BlastTest
## No missed and no invented hit: every bullet of a formation (flying in,
## seated in a moving, turning, breathing formation, launched, returning) is
## mirrored by a plain Godot Area2D at the same place. Over seeded runs among
## moving areas and bodies both report the same contacts, bullet by bullet and
## target by target. TWIN_SEEDS=<n> soaks.

const RADIUS := 7.0


## Runs a step of the test at a given place in the physics frame.
class FrameStep extends Node:
	var step: Callable

	func _physics_process(_delta: float) -> void:
		step.call()


func _frame_step(priority: int, step: Callable) -> void:
	var node := FrameStep.new()
	node.process_physics_priority = priority
	node.step = step
	add(node)


func test_formation_bullets_hit_exactly_what_plain_areas_hit() -> void:
	for s in maxi(int(OS.get_environment("TWIN_SEEDS")), 4):
		await _run(s)
		if is_failing():
			return


func _run(s: int) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = s
	var f := make_formation(12, Vector2.ZERO)
	f.radius = rng.randf_range(40, 120)
	f.ring_count = rng.randi_range(1, 3)
	f.orbit_speed_degrees = rng.randf_range(-360, 360)
	f.pulse_amount = rng.randf_range(0, 0.5)
	f.layout = [BulletFormation2D.LAYOUT_RING, BulletFormation2D.LAYOUT_WINGS, BulletFormation2D.LAYOUT_TRAIL][s % 3]
	f.return_after_sec = 0.6
	var data := H.make_volley_data(12, 260.0, 60.0)
	data.collision_shape = H.make_circle_shape(RADIUS)
	data.bullet_max_collision_count = 0
	var v: BulletVolley2D = factory.spawn_volley(data)
	f.join(v)

	var targets: Array = []
	for k in 10:
		var at := Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))
		var target: CollisionObject2D = make_area(at, Vector2(26, 26), 8)
		if k % 3 == 0:
			target.queue_free()
			target = CharacterBody2D.new()
			var shape := CollisionShape2D.new()
			shape.shape = RectangleShape2D.new()
			shape.shape.size = Vector2(26, 26)
			target.add_child(shape)
			target.collision_layer = 8
			target.position = at
			add(target)
		target.set_meta(&"id", k)
		targets.append(target)

	var ours := {}
	var plain := {}
	var note := func(log: Dictionary, bullet: int, target: Node) -> void:
		var key := Vector2i(bullet, int(target.get_meta(&"id")))
		log[key] = log.get(key, 0) + 1
	var on_hit := func(target: Node, _v: BulletVolley2D, i: int) -> void: note.call(ours, i, target)
	factory.area_entered.connect(on_hit)
	factory.body_entered.connect(on_hit)
	var mirrors: Array = []
	for i in 12:
		var mirror := Area2D.new()
		var shape := CollisionShape2D.new()
		shape.shape = H.make_circle_shape(RADIUS)
		mirror.add_child(shape)
		mirror.collision_layer = 0
		mirror.collision_mask = 8
		mirror.position = v.get_bullet_transform(i).origin
		mirror.area_entered.connect(func(t: Node) -> void: note.call(plain, i, t))
		mirror.body_entered.connect(func(t: Node) -> void: note.call(plain, i, t))
		add(mirror)
		mirrors.append(mirror)

	var frame := [0]
	_frame_step(-100, func() -> void:
		frame[0] += 1
		for k in targets.size():
			targets[k].position += Vector2.from_angle(frame[0] * 0.02 * (k + 1)) * 2.5
		f.position += Vector2.from_angle(frame[0] * 0.03) * 4.0
		f.rotation += 0.01
		if frame[0] % 90 == 0:
			f.launch(rng.randi_range(1, 12)))
	_frame_step(100, func() -> void:
		for i in 12:
			mirrors[i].position = v.get_bullet_transform(i).origin)
	await idle(900)
	factory.area_entered.disconnect(on_hit)
	factory.body_entered.disconnect(on_hit)
	assert_gt(plain.size(), 5, "seed %d: the run had contacts" % s)
	var different := []
	for key: Vector2i in ours.merged(plain):
		if ours.get(key, 0) != plain.get(key, 0):
			different.append("bullet %d, target %d: %d hits, plain Godot %d" % [key.x, key.y, ours.get(key, 0), plain.get(key, 0)])
	assert_eq(different, [], "seed %d (%d pairs, layout %d)" % [s, plain.size(), f.layout])
	for child in get_children():
		if child is FrameStep or child is Area2D or child is CharacterBody2D or child is BulletFormation2D:
			child.free()
	v.clear_all_bullets()
	await idle(2)
