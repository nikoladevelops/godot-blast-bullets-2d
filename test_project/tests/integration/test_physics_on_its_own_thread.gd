extends BlastTest
## Project setting Physics > 2D > Run On Separate Thread: Godot answers questions about the physics space only inside of
## the physics step and prints an error everywhere else. Without physics interpolation guns and turrets run in the drawn
## frames, so whoever needs walls has to wait for the step. (The server of this process was made without a thread and
## would answer: what is tested is that nobody asks. A process with a real thread: tools/showcase/physics_thread.sh.)
## own process: changes a project setting

const SETTING := "physics/2d/run_on_separate_thread"


func before_each() -> void:
	await super()
	ProjectSettings.set_setting(SETTING, true)


func after_each() -> void:
	ProjectSettings.set_setting(SETTING, false)
	await super()


func _wall(at: Vector2) -> void:
	make_wall(at, Vector2(20, 400), 8)
	await physics(2)


func test_a_turret_that_needs_walls_searches_in_the_physics_step(walls: int = use_parameters([8, 0])) -> void:
	var target := Node2D.new()
	target.position = Vector2(200, 0)
	target.add_to_group(&"thread_targets")
	add(target)
	var turret := BulletTurret2D.new()
	turret.target_group = &"thread_targets"
	turret.wall_mask = walls
	var asked: Array = []
	turret.target_changed.connect(func(_target: Variant) -> void: asked.append(Engine.is_in_physics_frame()))
	add(turret)
	await idle(30)
	assert_eq(asked, [walls != 0], "found once, %s" % ("in the physics step" if walls != 0 else "in a drawn frame as always"))
	assert_eq(turret.get_target(), target)
	await _wall(Vector2(100, 0))
	await idle(60)
	assert_eq(turret.has_target(), walls == 0, "the wall hides it")


func test_a_laser_born_in_a_drawn_frame_waits_for_its_walls() -> void:
	await _wall(Vector2(100, 0))
	var data := H.make_laser(0.0, 0.0, 5.0, 0.0, 500.0)
	data.wall_mask = 8
	await idle(1)
	assert_false(Engine.is_in_physics_frame())
	var laser := factory.spawn_laser(data, [Transform2D()] as Array[Transform2D])
	var line: PackedVector2Array = laser.debug_get_draw_state(1.0)[0]["points"]
	assert_lt(line.size(), 2, "nothing is drawn through a wall nobody could ask about")
	await physics(2)
	line = laser.debug_get_draw_state(1.0)[0]["points"]
	assert_almost_eq(line[-1].x, 90.0, 1.0, "from its first tick on it ends at the wall")


func test_a_laser_without_walls_is_there_at_once() -> void:
	await idle(1)
	var laser := factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.0, 500.0), [Transform2D()] as Array[Transform2D])
	var line: PackedVector2Array = laser.debug_get_draw_state(1.0)[0]["points"]
	assert_almost_eq(line[-1].x, 500.0, 1.0)
