extends BlastTest
## State choice, interruptions and scene edits through the public API.


func _actor() -> BulletActor2D:
	var a := BulletActor2D.new()
	a.seed = 123
	for title in ["One", "Two", "Three"]:
		var s := ActorState2D.new()
		s.name = title
		a.add_child(s)
	add(a)
	return a


func test_order_skips_blocked_states_then_retries() -> void:
	var a := _actor()
	for s in a.get_children():
		s.duration_sec = 2.0 / 60
		s.max_times = 1
	a.get_child(1).below_health = 0.5
	await idle(2)
	assert_eq(a.get_state(), &"Three")
	await idle(3)
	assert_eq(a.get_state(), &"")
	a.health = 4
	await idle(1)
	assert_eq(a.get_state(), &"Two")
	await idle(2)
	assert_eq(a.get_state(), &"")


func test_named_and_weighted_next() -> void:
	var a := _actor()
	var first := a.get_child(0) as ActorState2D
	first.next = ActorState2D.NEXT_NAMED
	first.next_state = &"Three"
	first.duration_sec = 0.05
	var third := a.get_child(2) as ActorState2D
	third.next = ActorState2D.NEXT_RANDOM
	third.duration_sec = 0.05
	third.weight = 0
	first.weight = 0
	await idle(3)
	assert_eq(a.get_state(), &"Three")
	await idle(3)
	assert_eq(a.get_state(), &"Two")
	a.change_state(&"Missing")
	expect_warning_sequence(["BulletActor2D: unknown state \"Missing\", keeping the current state."])
	assert_eq(a.get_state(), &"Two")


func test_priority_and_one_health_interrupt_per_life() -> void:
	var a := _actor()
	a.get_child(1).begins_on_hit_chance = 1.0
	a.get_child(1).priority = 2
	a.get_child(2).begins_at_once_below_health = 0.6
	a.get_child(2).priority = 3
	await idle(1)
	a.take_damage(5.0)
	await idle(1)
	assert_eq(a.get_state(), &"Three", "health wins over the simultaneous hit")
	a.take_damage(1.0)
	await idle(1)
	assert_eq(a.get_state(), &"Three", "lower priority cannot interrupt")
	a.change_state(&"One")
	await idle(2)
	assert_eq(a.get_state(), &"One", "health interrupt is spent")
	a.take_damage(1.0)
	await idle(1)
	assert_eq(a.get_state(), &"Two")


func test_reorder_rename_free_and_disable() -> void:
	var a := _actor()
	await idle(1)
	a.move_child(a.get_child(2), 0)
	a.get_child(1).name = "Changed"
	assert_eq(a.get_state(), &"Changed")
	var ended := []
	a.state_finished.connect(func(n): ended.append(n))
	await idle(1)
	a.get_child(1).free()
	await idle(1)
	assert_eq(ended, [&"Changed"])
	assert_eq(a.get_state(), &"Three")
	a.get_child(0).process_mode = Node.PROCESS_MODE_DISABLED
	await idle(1)
	assert_eq(a.get_state(), &"Two")
	var was := a.get_state_time()
	a.process_mode = Node.PROCESS_MODE_DISABLED
	await idle(3)
	assert_eq(a.get_state_time(), was)


func test_handlers_can_replace_a_transition_or_remove_its_destination() -> void:
	var a := _actor()
	await idle(1)
	a.state_finished.connect(func(_n): a.change_state(&"Three"), CONNECT_ONE_SHOT)
	a.change_state(&"Two")
	assert_eq(a.get_state(), &"Three")
	a.state_finished.connect(func(_n): a.get_child(1).queue_free(), CONNECT_ONE_SHOT)
	a.change_state(&"Two")
	await idle(2)
	assert_eq(a.get_state(), &"One")
	a.state_changed.connect(func(_old, _new): a.queue_free(), CONNECT_ONE_SHOT)
	a.change_state(&"Three")
	await idle(2)
	assert_false(is_instance_valid(a))


func test_cooldown_and_distance_requirements() -> void:
	var a := _actor()
	a.target_group = &"vicinity"
	var foe := Node2D.new()
	foe.position.x = 100
	foe.add_to_group(&"vicinity")
	add(foe)
	for state in a.get_children():
		state.target_within = 70
		state.target_beyond = 30
		state.cooldown_sec = 0.2
		state.duration_sec = 0.01
	await idle(2)
	assert_eq(a.get_state(), &"")
	foe.position.x = 50
	await idle(1)
	assert_eq(a.get_state(), &"Two")
	await idle(3)
	assert_eq(a.get_state(), &"")
	await idle(10)
	assert_ne(a.get_state(), &"")


func test_target_getter_can_remove_live_nodes(what = use_parameters(["actor", "state", "target", "factory"])) -> void:
	var a := _actor()
	var script := GDScript.new()
	script.source_code = "extends Node2D\nvar act := Callable()\nvar score := 5:\n\tget:\n\t\tif act.is_valid():\n\t\t\tact.call()\n\t\treturn score\n"
	assert_eq(script.reload(), OK)
	var foe := make_foe(Vector2(100, 5), script)
	foe.add_to_group(&"ranked")
	a.target_group = &"ranked"
	a.pick = BulletActor2D.PICK_LOWEST_VALUE
	a.pick_property = "score"
	var called := []
	foe.set("act", func() -> void:
		if not called.is_empty():
			return
		called.append(BulletFactory2D.debug_in_user_code_scope())
		match what:
			"actor": BulletFactory2D.debug_free_like_release(a)
			"state": a.get_child(0).free()
			"target": foe.queue_free()
			"factory": factory.queue_free()
		return)
	await idle(4)
	assert_eq(called, [true])
	match what:
		"actor": assert_false(is_instance_valid(a))
		"state": assert_eq(a.get_state(), &"Two")
		"target": assert_null(a.get_target())
		"factory": assert_null(a.get_bullet_factory())


func test_tree_order_wraps_and_live_state_can_be_added() -> void:
	var a := _actor()
	await idle(1)
	a.change_state(&"Two")
	a.get_child(1).duration_sec = 0.001
	a.change_state(&"Two")
	await idle(1)
	assert_eq(a.get_state(), &"Three")
	for child in a.get_children():
		child.free()
	await idle(3)
	assert_eq(a.get_state(), &"")
	var late := ActorState2D.new()
	late.name = "Late"
	a.add_child(late)
	await idle(1)
	assert_eq(a.get_state(), &"Late")
	var p := add(Node2D.new())
	a.reparent(p)
	await idle(2)
	assert_almost_eq(a.get_state_time(), 0.05, 0.0001)


func test_state_handler_can_free_the_target_before_movement() -> void:
	var a := _actor()
	var foe := _prey_for_change(a)
	a.get_child(0).move = ActorState2D.MOVE_CHASE
	a.state_changed.connect(func(_old, _new): foe.free(), CONNECT_ONE_SHOT)
	await idle(1)
	assert_eq(a.position, Vector2.ZERO)


func _prey_for_change(a: BulletActor2D) -> Node2D:
	var foe := Node2D.new()
	foe.position.x = 100
	foe.add_to_group(&"gone_on_entry")
	a.target_group = &"gone_on_entry"
	add(foe)
	return foe
