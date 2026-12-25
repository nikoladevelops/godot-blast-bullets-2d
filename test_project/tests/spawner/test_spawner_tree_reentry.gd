extends BlastTest
## Reparenting (remove + add) keeps a spawner's state: nodes assigned by
## pointer, tracked homing volleys, running burst chains and pattern lists
## survive and simply resume. A node assigned while out of the tree replaces
## the old path instead of reverting to it. Spawners enabling homing on the
## same frame keep a staggered retarget clock.


func _reparent(node: Node, new_parent: Node) -> void:
	node.get_parent().remove_child(node)
	new_parent.add_child(node)


func test_pointer_assigned_factory_survives_reparenting() -> void:
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.set_homing_enabled(false)
	sp.set_spawn_data(H.make_volley_data(2, 50.0, 30.0))
	sp.set_bullet_factory(factory) # spawner not in the tree yet
	add(sp)
	assert_true(sp.shoot_once(), "fires after entering the tree")
	var holder := Node2D.new()
	add(holder)
	_reparent(sp, holder)
	assert_true(sp.shoot_once(), "still wired after a reparent")
	assert_eq(sp.bullet_factory_path, sp.get_path_to(factory), "the path was filled in for saving")


func test_generator_assigned_out_of_tree_replaces_the_old_path() -> void:
	var sp := make_spawner()
	var a := Node2D.new()
	a.position = Vector2(100, 0)
	add(a)
	var b := Node2D.new()
	b.position = Vector2(-100, 0)
	add(b)
	sp.set_transforms_generator(a)
	var parent := sp.get_parent()
	parent.remove_child(sp)
	sp.set_transforms_generator(b) # spawner out of the tree
	parent.add_child(sp)
	assert_eq(sp.get_transforms_generator(), b, "the newer assignment wins")
	parent.remove_child(sp)
	parent.add_child(sp)
	assert_eq(sp.get_transforms_generator(), b, "and survives another round trip")
	assert_eq(sp.transforms_generator, sp.get_path_to(b), "the stored path follows")


## Wired by pointer before anything is in the tree, the spawner entering
## FIRST and its nodes later: the stored path still reads the live node, so
## a saved scene (and duplicate()) keeps every wiring.
func test_nodes_entering_after_the_spawner_keep_their_paths_for_saving() -> void:
	var root := Node2D.new()
	root.name = "Root"
	add(root)
	var gen := Node2D.new()
	gen.name = "Generator"
	var path := Path2D.new()
	path.name = "MovePath"
	path.curve = Curve2D.new()
	path.curve.add_point(Vector2(0, 0))
	path.curve.add_point(Vector2(80, 0))
	var f := BulletFactory2D.new()
	f.name = "Factory"
	var sp := BulletSpawner2D.new()
	sp.name = "Spawner"
	sp.set_shooting_enabled(false)
	sp.set_spawn_data(H.make_volley_data(2, 0.0, 30.0))
	sp.set_transforms_generator(gen)
	sp.set_movement_path_node(path)
	sp.set_helper_aimed_target(gen)
	sp.set_helper_path2d_node(path)
	sp.set_bullet_factory(f)
	root.add_child(sp)
	root.add_child(gen)
	root.add_child(path)
	root.add_child(f)
	var want := [NodePath("../Generator"), NodePath("../MovePath"), NodePath("../Generator"), NodePath("../MovePath"), NodePath("../Factory")]
	assert_eq([sp.transforms_generator, sp.movement_path, sp.helper_aimed_target, sp.helper_path2d_path, sp.bullet_factory_path], want, "the paths read the live nodes")
	for child in root.get_children():
		child.owner = root
	var packed := PackedScene.new()
	assert_eq(packed.pack(root), OK, "packs")
	var inst: Node = packed.instantiate()
	var back := inst.get_node("Spawner") as BulletSpawner2D
	assert_eq([back.transforms_generator, back.movement_path, back.helper_aimed_target, back.helper_path2d_path, back.bullet_factory_path], want, "a saved scene keeps the wiring")
	inst.free()
	var copy := sp.duplicate() as BulletSpawner2D
	assert_eq([copy.transforms_generator, copy.movement_path, copy.helper_aimed_target, copy.helper_path2d_path, copy.bullet_factory_path], want, "a duplicate keeps the wiring")
	copy.free()


func test_tracked_homing_volleys_survive_reparenting() -> void:
	var sp := make_spawner(H.make_volley_data(2, 50.0, 30.0))
	var target := Node2D.new()
	target.position = Vector2(300, 0)
	add(target)
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	assert_true(sp.shoot_once(), "homing shot")
	var holder := Node2D.new()
	add(holder)
	_reparent(sp, holder)
	sp.set_homing_target_path(sp.get_path_to(target))
	assert_eq(sp.get_live_volley_count(), 1, "still tracking the flying volley")
	assert_eq(sp.retarget_live_volleys(), 1, "and can still steer it")


func test_burst_chain_resumes_after_reparenting() -> void:
	var sp := make_spawner(H.make_volley_data(1, 50.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.burst_enabled = true
	sp.burst_count = 4
	sp.burst_interval_sec = 0.05
	watch_signals(sp)
	sp.begin_burst()
	for i in 30:
		await idle(1)
		if get_signal_emit_count(sp, "burst_shot_fired") >= 1:
			break
	var holder := Node2D.new()
	add(holder)
	_reparent(sp, holder)
	for i in 60:
		await idle(1)
		if get_signal_emit_count(sp, "burst_finished") >= 1:
			break
	assert_signal_emit_count(sp, "burst_shot_fired", 4, "the chain completed after the reparent")
	assert_signal_emit_count(sp, "burst_finished", 1, "finished once")


func test_pattern_list_resumes_after_reparenting() -> void:
	var sp := make_spawner(H.make_volley_data(2, 50.0, 30.0))
	watch_signals(sp)
	sp.spawn_pattern_list([{"helper_bullets_amount": 2}, {"helper_bullets_amount": 3}, {"helper_bullets_amount": 4}], false, 0.05)
	for i in 30:
		await idle(1)
		if get_signal_emit_count(sp, "volley_fired") >= 1:
			break
	var holder := Node2D.new()
	add(holder)
	_reparent(sp, holder)
	for i in 60:
		await idle(1)
		if get_signal_emit_count(sp, "pattern_list_finished") >= 1:
			break
	assert_signal_emit_count(sp, "volley_fired", 3, "every entry fired")
	assert_signal_emit_count(sp, "pattern_list_finished", 1, "finished once")


func test_spawners_enabling_homing_together_stay_staggered() -> void:
	var a := make_spawner()
	var b := make_spawner()
	a.set_homing_retarget_interval_sec(0.5)
	b.set_homing_retarget_interval_sec(0.5)
	a.set_homing_enabled(true)
	b.set_homing_enabled(true)
	assert_ne(a.debug_get_retarget_countdown(), b.debug_get_retarget_countdown(), "different instances, different first pass")
	a.set_homing_retarget_phase(0.2)
	assert_eq(a.debug_get_retarget_countdown(), 0.2, "an explicit phase is used verbatim")


## One level: three guns fire, an enemy joins the group later and the bullets
## turn to it at each gun's next retarget pass. Returns where they flew.
func _play_homing_level(level: Node2D, objects_before: int, factory_last: bool) -> Array:
	var junk := []
	for i in objects_before: # (they shift every later instance id)
		junk.append(RefCounted.new())
	var world := BulletFactory2D.new()
	var guns: Array[BulletSpawner2D] = []
	if not factory_last:
		level.add_child(world)
	for i in 3:
		var gun := BulletSpawner2D.new()
		gun.shooting_enabled = false
		gun.spawn_data = H.make_volley_data(4, 200.0, 10.0)
		gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
		gun.helper_bullets_amount = 4
		gun.homing_enabled = true
		gun.homing_node_group = "late_enemy"
		gun.homing_warn_when_no_target = false
		gun.homing_retarget_interval_sec = 0.7
		gun.position = Vector2(100 * i, 0)
		level.add_child(gun)
		guns.append(gun)
	if factory_last:
		level.add_child(world)
	await idle(1)
	for gun in guns:
		assert_true(gun.shoot_once(), "fires")
	await idle(5)
	var waits := guns.map(func(gun: BulletSpawner2D) -> int: return roundi(gun.debug_get_retarget_countdown() * 60.0))
	assert_eq([waits.count(waits[0]), waits.count(waits[1])], [1, 1], "each gun has a frame of its own: %s" % [waits])
	var enemy := Node2D.new()
	enemy.position = Vector2(300, 900)
	enemy.add_to_group("late_enemy")
	level.add_child(enemy)
	var flown := []
	for i in 60:
		await idle(1)
		for v: BulletVolley2D in world.get_active_volleys():
			flown.append(origins(v))
	return flown


## The first retarget pass is spread over the interval by the order the guns
## come to their factory, never by instance ids (they differ from run to run:
## a seeded or replayed game parted at the first homing bullet).
func test_homing_plays_the_same_in_every_run(factory_last: bool = use_parameters([false, true])) -> void:
	var runs := []
	for objects: int in [0, 1, 137]:
		var level := Node2D.new()
		add_in_own_world(level)
		runs.append(await _play_homing_level(level, objects, factory_last))
		level.free()
		await idle(1)
	assert_eq(runs[0].size(), 180, "three volleys, every tick")
	assert_true(runs[1] == runs[0], "a second run flies the same way")
	assert_true(runs[2] == runs[0], "however many objects the game made before")


func test_a_full_reset_starts_the_retarget_order_over() -> void:
	var turns := []
	for level in 2:
		var gun := make_spawner()
		gun.homing_retarget_interval_sec = 0.5
		gun.homing_enabled = true
		turns.append(gun.debug_get_retarget_countdown())
		gun.free()
		factory.reset()
	assert_almost_eq(turns[1], turns[0], 0.000001, "the next level's first gun gets the same turn")


func test_shooting_enabled_while_out_of_tree_fires_after_reentry() -> void:
	# A pooled enemy: asleep in the tree, taken out, switched to shooting,
	# put back. The process flag was only refreshed inside the tree, so the
	# spawner stayed asleep after re-entering.
	var sp := make_spawner(H.make_volley_data(2, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.shoot_interval_sec = 0.05
	await idle(1)
	var parent := sp.get_parent()
	parent.remove_child(sp)
	sp.set_shooting_enabled(true)
	parent.add_child(sp)
	watch_signals(sp)
	for i in 30: # 0.5 s at 60 fps; the first shot is due immediately
		await idle(1)
		if get_signal_emit_count(sp, "volley_fired") > 0:
			break
	assert_gt(get_signal_emit_count(sp, "volley_fired"), 0, "a spawner re-entering the tree with shooting on fires")
