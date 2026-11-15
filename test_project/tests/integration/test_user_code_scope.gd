extends BlastTest
## Every place the plugin hands control to user code runs inside ONE user-code
## scope (core/user_code_scope2d.hpp): it is what refuses a free() of a plugin
## object (finished with queue_free) and structural calls there. Signal
## handlers of every plugin signal are proven by
## integration/test_release_free_matrix.gd; this suite proves the other
## channels: attachment callbacks and their scene's _init, volley timers, the
## pickup collect callback, a target's script getters (aimed get_velocity, a
## bounce target's velocity), a scripted Resource whose last Ref the plugin
## drops, the SceneTree node_added handlers of the nodes the plugin adds, and
## the visibility_changed handlers of a volley and a laser. Outside any of
## those, the scope is closed (game code runs outside it).

var log: Array = []


func before_each() -> void:
	await super()
	log = []
	Engine.set_meta(&"ucs_log", log)


func after_each() -> void:
	Engine.remove_meta(&"ucs_log")
	await super()


## A script compiled from `src` (user code the plugin will call).
func _script(src: String) -> GDScript:
	var s := GDScript.new()
	s.source_code = src
	assert_eq(s.reload(), OK, "the user script compiles")
	return s


## The line a user script runs to record where it ran.
const LOG_LINE := "Engine.get_meta(&\"ucs_log\").append([%s, BulletFactory2D.debug_in_user_code_scope()])"


func _record(tag: String) -> void:
	log.append([tag, BulletFactory2D.debug_in_user_code_scope()])


## Every recorded tag ran inside the scope, and every tag in `expected` ran.
func _assert_all_in_scope(expected: Array) -> void:
	var outside: Array = []
	var seen := {}
	for entry in log:
		seen[entry[0]] = true
		if not entry[1]:
			outside.append(entry[0])
	assert_eq(outside, [], "user code that ran outside the user-code scope")
	for tag in expected:
		assert_true(seen.has(tag), "%s ran (seen: %s)" % [tag, str(seen.keys())])


func test_game_code_runs_outside_the_scope() -> void:
	assert_false(BulletFactory2D.debug_in_user_code_scope(), "a test body is game code: outside the scope")
	var v := quick_volley(2)
	await idle(2)
	assert_false(BulletFactory2D.debug_in_user_code_scope(), "still outside after the plugin ran")
	assert_true(is_instance_valid(v), "the volley flies")


func test_attachment_callbacks_and_init_run_in_scope() -> void:
	var src := "extends BulletAttachment2D\n" \
		+ "func _log(tag: String) -> void:\n\tif Engine.has_meta(&\"ucs_log\"):\n\t\t" + (LOG_LINE % "tag") + "\n" \
		+ "func _init() -> void:\n\t_log(\"_init\")\n" \
		+ "func on_spawn_in_pool() -> void:\n\t_log(\"on_spawn_in_pool\")\n" \
		+ "func on_bullet_spawn() -> void:\n\t_log(\"on_bullet_spawn\")\n" \
		+ "func on_bullet_disable() -> void:\n\t_log(\"on_bullet_disable\")\n" \
		+ "func on_bullet_enable() -> void:\n\t_log(\"on_bullet_enable\")\n" \
		+ "func on_time_scale_changed(_s: float) -> void:\n\t_log(\"on_time_scale_changed\")\n"
	var root := BulletAttachment2D.new()
	root.set_script(_script(src))
	var scene := PackedScene.new()
	assert_eq(scene.pack(root), OK, "the attachment scene packs")
	root.free()
	log.clear() # the root above was built by this test, not by the plugin
	factory.populate_attachments_pool(scene, 1)
	var d := H.make_volley_data(2, 50.0, 10.0)
	d.shared_bullet_attachment = scene
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_time_scale(0.5)
	await idle(2)
	v.disable_bullet(0)
	await idle(1)
	factory.clear_active_bullets()
	await idle(2)
	_assert_all_in_scope(["_init", "on_spawn_in_pool", "on_bullet_spawn", "on_bullet_disable", "on_time_scale_changed"])


func test_a_volley_timer_runs_in_scope() -> void:
	var v := quick_volley(2, 0.0, 10.0)
	v.attach_time_based_function(0.02, func() -> void: _record("timer"), false, true)
	for i in 10:
		await idle(1)
		if not log.is_empty():
			break
	_assert_all_in_scope(["timer"])


func test_the_pickup_collect_callback_runs_in_scope() -> void:
	var collector := Node2D.new()
	collector.position = Vector2(8, 0)
	add(collector)
	factory.spawn_volley(H.make_still_data(2))
	var pickup := BulletPickupData2D.new()
	pickup.magnet_delay_sec = 0.0
	pickup.collect_radius = 200.0
	pickup.collect_callback = func(_t, _p, _v, _i, _val) -> void: _record("collect_callback")
	await idle(1)
	factory.convert_all_bullets_to_pickups(pickup, collector)
	handle_events(factory)
	for i in 120:
		await idle(1)
		if not log.is_empty():
			break
	_assert_all_in_scope(["collect_callback"])


func test_the_aimed_targets_get_velocity_runs_in_scope() -> void:
	var target := Node2D.new()
	target.set_script(_script("extends Node2D\nfunc get_velocity() -> Vector2:\n\t" + (LOG_LINE % "\"get_velocity\"") + "\n\treturn Vector2(10, 0)\n"))
	target.position = Vector2(200, 0)
	add(target)
	var sp := make_spawner(H.make_volley_data(3, 100.0, 1.0), BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 3)
	sp.set_helper_aimed_target(target)
	sp.helper_aimed_prediction = 1.0
	sp.helper_aimed_prediction_time = 0.5
	handle_events(sp)
	assert_true(sp.shoot_once(), "fires")
	_assert_all_in_scope(["get_velocity"])


func test_a_bounce_targets_script_getter_runs_in_scope() -> void:
	# A velocity-less target (an Area2D) whose script exposes `velocity`
	# through a getter: the bounce reads it (Object::get runs the getter).
	var wall := make_area(Vector2(60, 0), Vector2(20, 200), 16)
	wall.set_script(_script("extends Area2D\nvar velocity: Vector2:\n\tget:\n\t\t" + (LOG_LINE % "\"velocity getter\"") + "\n\t\treturn Vector2.ZERO\n"))
	wall.collision_layer = 16
	wall.monitorable = true
	await idle(2)
	var d := H.make_volley_data(1, 300.0, 2.0)
	d.monitorable = true
	d.collision_shape = H.make_circle_shape(6.0)
	d.set_collision_mask_from_array([5])
	d.set_bounce_mask_from_array([5])
	d.bullet_max_collision_count = 0
	var v: BulletVolley2D = factory.spawn_volley(d)
	handle_events(factory)
	for i in 40:
		await idle(1)
		if v.bullet_get_bounce_count(0) > 0:
			break
	assert_gt(v.bullet_get_bounce_count(0), 0, "the bullet bounced off the scripted area")
	_assert_all_in_scope(["velocity getter"])


func test_a_dropped_scripted_resource_runs_its_predelete_in_scope() -> void:
	var zone := H.make_graze_zone([30.0])
	zone.set_script(_script("extends GrazeZone2D\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and Engine.has_meta(&\"ucs_log\"):\n\t\t" + (LOG_LINE % "\"zone predelete\"") + "\n"))
	var sp := make_spawner(H.make_volley_data(2, 0.0, 10.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.graze_node_group = &"ucs_graze"
	sp.graze_enabled = true
	sp.graze_zones = [zone]
	handle_events(sp)
	assert_true(sp.shoot_once(), "fires an armed volley (it holds the zone too)")
	zone = null
	sp.graze_zones = [] # the spawner lets go; the live volley still holds it
	factory.clear_active_bullets() # the pooled volley drops the last Ref
	await idle(2)
	_assert_all_in_scope(["zone predelete"])


func test_node_added_handlers_of_plugin_nodes_run_in_scope() -> void:
	var on_added := func(node: Node) -> void:
		if node is BulletVolley2D or node is LaserVolley2D or node is BulletAttachment2D:
			_record("node_added " + node.get_class())
	get_tree().node_added.connect(on_added)
	factory.spawn_volley(H.make_volley_data(2, 100.0, 1.0))
	factory.spawn_laser(H.make_laser(0.0, 0.0, 0.2, 0.0, 100.0), [Transform2D.IDENTITY] as Array[Transform2D])
	var d := H.make_volley_data(1, 100.0, 1.0)
	d.shared_bullet_attachment = make_probe_scene()
	factory.spawn_volley(d)
	get_tree().node_added.disconnect(on_added)
	handle_events(factory)
	await idle(2)
	_assert_all_in_scope(["node_added BulletVolley2D", "node_added LaserVolley2D", "node_added BulletAttachment2D"])


func test_visibility_handlers_of_a_volley_and_a_laser_run_in_scope() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(2, 0.0, 10.0))
	v.visibility_changed.connect(func() -> void: _record("volley visibility_changed"))
	var laser := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.05, 0.0, 100.0), [Transform2D.IDENTITY] as Array[Transform2D])
	laser.visibility_changed.connect(func() -> void: _record("laser visibility_changed"))
	handle_events(factory)
	factory.clear_active_bullets() # the drained volley is hidden and pooled
	for i in 30:
		await idle(1)
		if log.size() >= 2:
			break
	_assert_all_in_scope(["volley visibility_changed", "laser visibility_changed"])


## A tree signal of a node the plugin adds is a callback like any other: a
## structural call there is refused (a reset() from node_added while
## spawn_laser added the laser used to run, tearing the factory down under
## the spawn), and the spawn completes.
func test_a_reset_from_node_added_during_a_spawn_is_refused() -> void:
	factory.spawn_volley(H.make_volley_data(2, 0.0, 10.0))
	var on_added := func(node: Node) -> void:
		if node is LaserVolley2D:
			factory.reset()
	get_tree().node_added.connect(on_added)
	var laser := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.2, 0.0, 100.0), [Transform2D.IDENTITY] as Array[Transform2D])
	get_tree().node_added.disconnect(on_added)
	expect_error_sequence(["BulletFactory2D.reset: can't run inside a BlastBullets2D callback (a signal handler, an attachment or timer callback, a resource being released) or the physics query flush. Use call_deferred(\"reset\", ...) or reset_deferred()."])
	assert_not_null(laser, "the spawn completed")
	assert_true(is_instance_valid(laser) and laser.is_laser_active(), "the laser fires")
	assert_eq(factory.debug_get_active_volleys_amount(), 1, "the refused reset left the volley alone")
	handle_events(factory)
