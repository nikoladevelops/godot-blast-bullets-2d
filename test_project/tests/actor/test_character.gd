extends BlastTest
## A character is its own body, with the hurtbox's unsaved circle and statuses.


func test_body_is_self_even_with_a_body_path() -> void:
	var parent := add(Node2D.new())
	var a := BulletActor2D.new()
	a.body_path = ^".."
	a.body_radius = 27.0
	parent.add_child(a)
	assert_eq(a.get_body(), a)
	assert_eq(a.collision_layer, 1)
	assert_eq(a.get_child_count(), 0)
	assert_eq(a.shape_owner_get_shape(a.get_shape_owners()[0], 0).radius, 27.0)
	var other := CollisionShape2D.new()
	other.shape = RectangleShape2D.new()
	a.add_child(other)
	assert_eq(a.get_shape_owners().size(), 1)
	assert_eq(a.shape_owner_get_shape(a.get_shape_owners()[0], 0), other.shape)
	other.free()
	assert_eq(a.shape_owner_get_shape(a.get_shape_owners()[0], 0).radius, 27.0)
	a.kill()
	await idle(2)
	assert_false(is_instance_valid(a))
	assert_true(is_instance_valid(parent))


func test_death_and_revive_restart_the_first_state(mode = use_parameters([0, 2])) -> void:
	var a := BulletActor2D.new()
	a.on_death = mode
	for title in ["Start", "Last"]:
		var s := ActorState2D.new()
		s.name = title
		a.add_child(s)
	add(a)
	await idle(1)
	a.change_state(&"Last")
	a.kill()
	await idle(2)
	assert_eq(a.visible, mode == 0)
	assert_eq(a.get_state(), &"")
	a.revive()
	await idle(1)
	assert_true(a.visible)
	assert_eq(a.get_state(), &"Start")


func test_status_and_factory_time_drive_both_clocks() -> void:
	var a := BulletActor2D.new()
	var state := ActorState2D.new()
	state.move = ActorState2D.MOVE_PATROL
	state.points = PackedVector2Array([Vector2(500, 0)])
	a.add_child(state)
	add(a)
	factory.time_scale = 0.5
	await idle(6)
	assert_almost_eq(a.position.x, 6.0, 0.001)
	assert_almost_eq(a.get_state_time(), 0.05, 0.0001)
	var ice := BulletStatus2D.new()
	ice.status_name = &"frost"
	ice.speed_scale = 0
	a.add_status(ice)
	await idle(5)
	assert_almost_eq(a.position.x, 6.0, 0.001)
	assert_almost_eq(a.get_state_time(), 0.05, 0.0001)
	a.clear_statuses()
	factory.time_scale = 0
	await idle(5)
	assert_almost_eq(a.position.x, 6.0, 0.001)
	assert_almost_eq(a.get_state_time(), 0.05, 0.0001)
