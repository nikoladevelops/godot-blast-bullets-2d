extends SceneTree
## Everything that asks the physics space, in a project whose 2D physics runs on its own thread and without physics
## interpolation (guns run in the drawn frames then). tools/showcase/physics_thread.sh starts it and counts the errors.
const H := preload("res://tests/common/blast_test_helpers.gd")
var world: Node2D
var factory: BulletFactory2D
var bad := 0


func _initialize() -> void:
	_run.call_deferred()


func _check(what: String, ok: bool) -> void:
	print("ok    " if ok else "WRONG ", what)
	bad += int(not ok)


func _fresh() -> void:
	if world != null:
		world.free()
	world = Node2D.new()
	root.add_child(world)
	factory = BulletFactory2D.new()
	world.add_child(factory)
	for thing: CollisionObject2D in [StaticBody2D.new(), Area2D.new()]:
		thing.collision_layer = 8 if thing is StaticBody2D else 2 # a wall, and something to hit
		var shape := CollisionShape2D.new()
		shape.shape = RectangleShape2D.new()
		shape.shape.size = Vector2(20, 4000)
		thing.add_child(shape)
		thing.position = Vector2(300, 0)
		world.add_child(thing)
	for i in 4:
		await process_frame


## The hits of 6000 bullets in two seconds.
func _hits_of_a_crowd(culling: bool) -> Array:
	await _fresh()
	factory.collision_culling_enabled = culling
	var hits := [0]
	factory.area_entered.connect(func(_target: Object, _volley: BulletVolley2D, _bullet: int) -> void: hits[0] += 1)
	seed(7)
	for k in 30:
		var data := H.make_volley_data(200, 150.0, 30.0)
		var places: Array[Transform2D] = []
		for i in 200:
			places.append(Transform2D(randf() * TAU, Vector2(randf_range(-900, 270), randf_range(-900, 900))))
		data.transforms = places
		data.collision_mask = 2
		factory.spawn_volley(data)
	var asleep := 0
	for i in 120:
		await process_frame
		asleep = maxi(asleep, factory.debug_get_collision_culling_stats().get("asleep", 0))
	return [hits[0], asleep]


func _run() -> void:
	physics_interpolation = false
	_check("the setting is on", ProjectSettings.get_setting("physics/2d/run_on_separate_thread"))
	await _fresh()
	var target := Node2D.new()
	target.position = Vector2(600, 0)
	target.add_to_group(&"target")
	world.add_child(target)
	for walls in [0, 8]:
		var turret := BulletTurret2D.new()
		turret.target_group = &"target"
		turret.wall_mask = walls
		world.add_child(turret)
		for i in 30:
			await process_frame
		_check("a turret %s the target behind the wall" % ("may not see" if walls else "without wall_mask sees"), turret.has_target() == (walls == 0))
		turret.free()
	var data := H.make_laser(0.0, 0.0, 1.0, 0.0, 800.0)
	data.wall_mask = 8
	var laser := factory.spawn_laser(data, [Transform2D()] as Array[Transform2D])
	for i in 4:
		await process_frame
	_check("a beam ends at the wall", absf(laser.debug_get_draw_state(1.0)[0]["points"][-1].x - 290.0) < 1.0)
	var with: Array = await _hits_of_a_crowd(true)
	var without: Array = await _hits_of_a_crowd(false)
	_check("collision culling loses no hit: %d and %d, %d bullets slept" % [with[0], without[0], with[1]], with[0] == without[0] and with[0] > 100 and with[1] > 1000)
	world.free()
	print("PHYSICS THREAD: ", "WRONG" if bad else "DONE")
	quit(1 if bad else 0)
