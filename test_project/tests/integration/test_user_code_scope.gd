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
## every signal Godot itself emits while the plugin works on one of its nodes
## (visibility_changed, texture_changed, the container's child_order_changed).
## Outside any of those, the scope is closed (game code runs outside it).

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


## Godot emits signals of its own when the plugin writes to a node (a new
## texture, a new child order, a new material...). Every signal of every
## volley, laser, sound voice and container is hooked, for every life, while
## all features play at once: none may run outside the scope.
func test_every_signal_godot_emits_for_the_plugin_runs_in_scope() -> void:
	var hook := func(node: Node) -> void:
		for s in node.get_signal_list():
			var sig := str(s.name)
			# Godot's own frame draws, not a plugin call.
			if sig == "draw":
				continue
			var argc := (s.args as Array).size()
			var tag := "%s.%s" % [node.name if node.get_class() in ["Node", "Node2D"] else node.get_class(), sig]
			var note := func() -> void: _record(tag)
			node.connect(sig, note.unbind(argc) if argc > 0 else note)
	var ours := func(node: Node) -> bool:
		return node is LaserVolley2D or (node.get_parent() == factory and node.name != &"BulletAttachmentsContainer") or node.get_parent() == factory.get_node_or_null("SoundVoices")
	var on_added := func(node: Node) -> void:
		if ours.call(node):
			hook.call(node)
	for child in factory.get_children():
		if ours.call(child):
			hook.call(child)
	get_tree().node_added.connect(on_added)
	factory.volley_spawned.connect(func(volley: BulletVolley2D, _spawner: Object) -> void: hook.call(volley)) # every life: the pool drops listeners
	var problems: Array = await FeatureMix.run_twice(self, FeatureMix.KITCHEN_SINK, 5)
	get_tree().node_added.disconnect(on_added)
	assert_eq(problems, [], "the mix itself is clean")
	_assert_all_in_scope(["BulletVolley2D.texture_changed", "BulletVolley2D.visibility_changed", "BulletVolleysContainer.child_order_changed"])


## What a handler there may do. A volley shows its next frame inside the tick:
## a factory freed there is gone after the frame, and the tick never touches
## freed memory. (free() of the factory from its CONTAINER's own
## child_order_changed is Godot's boundary: it deletes the emitting node, and
## plain nodes crash the same way. queue_free() is the way there, below.)
func test_freeing_the_factory_from_a_frame_change(way: String = use_parameters(["free", "release", "queue_free"])) -> void:
	var f := BulletFactory2D.new()
	add_child(f)
	await idle(1)
	var d := H.make_volley_data(3, 50.0, 30.0)
	d.sprite_frames = H.make_effect_frames(6, 30.0)
	for i in 2:
		var v: BulletVolley2D = f.spawn_volley(d)
		v.texture_changed.connect(func() -> void:
			if is_instance_valid(f) and not f.is_queued_for_deletion():
				_record("texture_changed")
				if way == "free":
					f.free()
				elif way == "release":
					BulletFactory2D.debug_free_like_release(f)
				else:
					f.queue_free())
	await idle(6)
	_assert_all_in_scope(["texture_changed"])
	assert_false(is_instance_valid(f), "the factory is gone")


## A reused volley moves to the top of its container: a handler of that move
## that clears the bullets, or queues the factory for deletion, ends the spawn
## there (nothing is handed out, a cleared volley stays hidden in the pool and
## plays nothing of its last life), and a structural call is refused.
func test_the_reorder_of_a_reused_volley_honors_its_handlers(how: String = use_parameters(["clear", "queue_free", "reset"])) -> void:
	var f := BulletFactory2D.new()
	add_child(f)
	await idle(1)
	var last_life := H.make_volley_data(3, 0.0, 30.0)
	last_life.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_ON_CLEAR)] as Array[EffectLayerData2D]
	var pooled: Array = [f.spawn_volley(last_life), f.spawn_volley(last_life)]
	f.clear_active_bullets()
	await idle(1)
	f.debug_set_effect_log_enabled(true)
	f.debug_clear_effect_log()
	var d := H.make_volley_data(3, 0.0, 30.0)
	var container := f.get_node("BulletVolleysContainer")
	container.child_order_changed.connect(func() -> void:
		if log.is_empty():
			_record("child_order_changed")
			if how == "clear":
				f.clear_active_bullets()
			elif how == "queue_free":
				f.queue_free()
			else:
				f.reset())
	var got: Array = []
	for i in 2: # the first may be the last child already: no move, no signal
		got.append(f.spawn_volley(d) != null)
		if not log.is_empty():
			break
	_assert_all_in_scope(["child_order_changed"])
	assert_eq(got.back(), how == "reset", "what the spawn handed out")
	if how == "reset":
		expect_error_sequence(["BulletFactory2D.reset: can't run inside a BlastBullets2D callback (a signal handler, an attachment or timer callback, a resource being released) or the physics query flush. Use call_deferred(\"reset\", ...) or reset_deferred()."])
	assert_eq(f.is_queued_for_deletion(), how == "queue_free")
	if how == "clear":
		assert_eq(f.debug_get_effect_log(), [], "no effect of the last life")
		for v in pooled:
			assert_eq(v.visible, not v.is_pooled(), "only a flying volley is shown")
	if how != "queue_free":
		assert_true(f.debug_assert_no_dangling().get("ok", false), "books ok")
		f.queue_free()
	await idle(2)


## Pool time drops the listeners of the life: an object only a dropped listener
## held dies there, and its script destructor is user code like any other.
func test_an_object_bound_to_a_dropped_listener_dies_in_scope(who: String = use_parameters(["volley", "laser"])) -> void:
	var gd := GDScript.new()
	gd.source_code = "extends RefCounted\nvar victim := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE:\n\t\tEngine.get_meta(&'ucs_log').append(['listener', BulletFactory2D.debug_in_user_code_scope()])\n\t\tBulletFactory2D.debug_free_like_release(instance_from_id(victim))\n"
	gd.reload()
	var node: Node2D
	if who == "laser":
		node = factory.spawn_laser(H.make_laser(0.0, 0.0, 0.1, 0.0, 50.0), [Transform2D()])
	else:
		node = factory.spawn_volley(H.make_volley_data(2, 0.0, 0.1))
	var listen := func() -> void: # its own frame: no temporary keeps the object alive
		var bound = gd.new()
		bound.victim = node.get_instance_id()
		node.draw.connect((func(_bound) -> void: pass).bind(bound))
	listen.call()
	handle_events(factory)
	await idle(20)
	_assert_all_in_scope(["listener"])
	assert_false(is_instance_valid(node), "freed by the destructor: refused there, gone after the frame")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books ok")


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
