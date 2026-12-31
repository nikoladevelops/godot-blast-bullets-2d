extends BlastTest
## A plugin object freed while one of its own callables is still on its way
## (a signal emission already snapshotted the slot, or a deferred call is
## queued) is skipped, never called: every plugin callable carries the
## object's id (core/safe_callable2d.hpp, callable_mp_safe). godot-cpp's
## callable_mp read the instance id through the freed pointer and called into
## it (ASan: heap-use-after-free). A plain build rarely crashes on it: run this
## suite under `tools/run_sanitizer_tests.py --sanitizer address` after
## touching any plugin connection.

var victim: Object
var held: Resource
var fired := 0


func before_each() -> void:
	await super()
	fired = 0
	victim = null
	held = null


func _free_victim() -> void:
	fired += 1
	if is_instance_valid(victim):
		victim.free()


func _drop_held() -> void:
	fired += 1
	held = null # the last reference: the resource goes inside the emission


func _make_factory() -> BulletFactory2D:
	var f := BulletFactory2D.new()
	add(f)
	return f


func test_a_factory_freed_in_process_frame_before_its_structural_flush() -> void:
	var f := _make_factory()
	await idle(1)
	victim = f
	get_tree().process_frame.connect(_free_victim, CONNECT_ONE_SHOT) # before the factory's one-shot
	f.reset_deferred()
	await idle(2)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(f), "the factory is gone and its flush was skipped")


func test_a_factory_freed_in_physics_frame_before_its_own_slot() -> void:
	get_tree().physics_frame.connect(_free_victim, CONNECT_ONE_SHOT) # before the factory connects
	var f := _make_factory()
	victim = f
	await physics(2)
	await idle(1)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(f), "the factory is gone")


func test_a_spawner_freed_in_its_spawn_data_changed() -> void:
	var data := H.make_volley_data(4, 100.0, 5.0)
	data.changed.connect(_free_victim) # before the spawner's slot
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	victim = sp
	data.max_life_time = 3.0
	await idle(1)
	data.changed.disconnect(_free_victim)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(sp), "the spawner is gone")


func test_a_laser_spawner_freed_in_its_laser_data_changed() -> void:
	var data := H.make_laser(0.0, 0.0, 1.0, 0.0)
	data.changed.connect(_free_victim)
	var sp := LaserSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.laser_data = data
	add(sp)
	await idle(1)
	victim = sp
	data.length = 222.0
	await idle(1)
	data.changed.disconnect(_free_victim)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(sp), "the spawner is gone")


func test_a_spawner_freed_in_its_split_data_changed() -> void:
	var split := BulletSplitData2D.new()
	split.stages = [BulletSplitStage2D.new()]
	split.changed.connect(_free_victim)
	var sp := make_spawner(H.make_volley_data(2, 100.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.split_data = split
	sp.split_enabled = true
	await idle(1)
	victim = sp
	split.max_depth = 3
	await idle(1)
	split.changed.disconnect(_free_victim)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(sp), "the spawner is gone")


func test_a_spawner_freed_in_its_graze_zone_changed() -> void:
	var zone := H.make_graze_zone([30.0])
	zone.changed.connect(_free_victim)
	var sp := make_spawner(H.make_volley_data(2, 100.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.graze_zones = [zone]
	sp.graze_node_group = &"stale_graze"
	sp.graze_enabled = true
	sp.graze_show_preview = true
	await idle(1)
	victim = sp
	zone.ring_1_radius = 44.0
	await idle(1)
	zone.changed.disconnect(_free_victim)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(sp), "the spawner is gone")


func test_split_data_dropped_in_a_stage_changed() -> void:
	var stage := BulletSplitStage2D.new()
	stage.changed.connect(_drop_held) # before the split data's slot
	var split := BulletSplitData2D.new()
	split.stages = [stage]
	held = split
	split = null
	stage.count = 7
	await idle(1)
	assert_eq(fired, 1, "the game handler ran")
	assert_null(held, "the split data is gone")


func test_laser_data_dropped_in_a_look_changed() -> void:
	var look := LaserSpriteLook2D.new()
	look.changed.connect(_drop_held)
	var data := LaserData2D.new()
	data.tip_look = look
	held = data
	data = null
	look.speed_scale = 2.0
	await idle(1)
	assert_eq(fired, 1, "the game handler ran")
	assert_null(held, "the laser data is gone")


func test_a_previewing_spawner_freed_with_a_queued_redraw() -> void:
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_RING, 6)
	await idle(4)
	sp.helper_ring_radius = 77.0 # queues the deferred preview rebuild and redraw
	sp.free() # the same idle point: the deferred calls find it gone
	await idle(3)
	assert_false(is_instance_valid(sp), "gone, its queued preview calls skipped")


func test_a_debugger_freed_in_the_container_child_entered() -> void:
	var f := _make_factory()
	await idle(1)
	var container: Node = f.get_node("BulletVolleysContainer")
	container.child_entered_tree.connect(func(_n: Node) -> void: _free_victim(), CONNECT_ONE_SHOT) # before the debugger's slot
	f.is_debugger_enabled = true
	victim = f.get_node("BulletVolleysDebugger")
	f.spawn_volley(H.make_volley_data(2, 0.0, 30.0))
	await physics(2)
	await idle(1)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(victim), "the debugger is gone")
	f.spawn_volley(H.make_volley_data(2, 0.0, 30.0)) # keeps working without it
	await physics(2)


func test_a_factory_freed_in_its_split_source_changed() -> void:
	var f := _make_factory()
	await idle(1)
	var data := H.make_volley_data(2, 100.0, 0.05)
	var split := BulletSplitData2D.new()
	var stage := BulletSplitStage2D.new()
	stage.split_on_lifetime_over = true
	stage.count = 2
	split.stages = [stage]
	data.changed.connect(_free_victim) # before the factory's template slot
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.split_data = split
	sp.split_enabled = true
	sp.set_bullet_factory(f)
	handle_events(f)
	await idle(1)
	sp.shoot_once()
	for i in 30:
		await physics(1)
		if f.debug_get_active_volleys_amount() > 1:
			break
	await idle(1)
	sp.free() # the spawner's own slot is out of the way
	victim = f
	data.max_life_time = 1.0 # emits changed: the handler frees the factory, then the template slot
	await idle(2)
	data.changed.disconnect(_free_victim)
	assert_eq(fired, 1, "the game handler ran")
	assert_false(is_instance_valid(f), "the factory is gone")


## change_scene_to_file() takes the level out of the tree at once and frees it later. Called
## from a handler that was connected before the factory's, Godot still calls the factory's
## for the emission that runs: out of the tree, but alive.
func test_a_level_taken_out_in_a_frame_signal(source: String = use_parameters(["physics_frame", "process_frame", "frame_pre_draw"])) -> void:
	var emitter: Object = RenderingServer if source == "frame_pre_draw" else get_tree()
	for sorted: bool in [false, true]:
		var level := Node2D.new()
		level.y_sort_enabled = true
		var f := BulletFactory2D.new()
		level.add_child(f)
		var ran := [0]
		var take_out := func() -> void:
			if ran[0] == 1 and level.is_inside_tree():
				remove_child(level)
			ran[0] += 1
		emitter.connect(source, take_out) # before the factory is in the tree and connects
		add_child(level)
		if sorted:
			f.y_sort_root = f.get_path_to(level)
			f.y_sort_bullets = true
		var v := f.spawn_volley(H.make_volley_data(4, 100.0, 5.0))
		var ice := BulletStatus2D.new()
		ice.surface = BulletStatus2D.SURFACE_ICE
		v.bullet_add_status(0, ice)
		for i in 4:
			await idle(1)
			if emitter == RenderingServer:
				RenderingServer.frame_pre_draw.emit() # nothing draws without a window
		emitter.disconnect(source, take_out)
		assert_gt(ran[0], 1, "the game handler ran")
		assert_true(is_instance_valid(f) and not f.is_inside_tree(), "out of the tree, not freed")
		add_child(level)
		var from := v.get_bullet_transform(1).origin
		await idle(5)
		assert_gt(v.get_bullet_transform(1).origin.distance_to(from), 1.0, "back in the tree its bullets fly on")
		f.y_sort_bullets = false # a freed world is no missing one
		level.free()
