extends BlastTest
## The plugin's helper nodes (the factory's volley, attachment and effect
## containers, the collision debugger, the sound voices) are ordinary
## children a script can see and free() (effect and trail shards and the
## debugger's shapes are canvas items: no node to free). The contract: a freed helper is never touched again (no freed
## memory: tools/run_sanitizer_tests.py runs this suite under ASan), the
## factory recreates what it needs, and spawning, ticking, hits, effects,
## sounds, pooling, the debugger and teardown keep working.

const FACTORY_CHILDREN := ["BulletVolleysContainer", "BulletAttachmentsContainer", "BulletVolleysDebugger"]

var probe_scene: PackedScene


func before_each() -> void:
	await super()
	if probe_scene == null:
		var probe := BulletAttachment2D.new()
		probe_scene = PackedScene.new()
		assert_eq(probe_scene.pack(probe), OK, "attachment scene packs")
		probe.free()


## A moving volley with an attachment, an On Hit flash, a trail and a hit
## sound that flies into a wall at x = 60.
func _rich_data() -> BulletVolleyData2D:
	var d := H.make_volley_data(3, 600.0, 30.0)
	d.transforms = [Transform2D(), Transform2D(0.0, Vector2(0, 30)), Transform2D(0.0, Vector2(0, 60))]
	d.set_collision_mask_from_array([3])
	d.collision_shape = H.make_circle_shape(6.0)
	d.bullet_max_collision_count = 1
	d.shared_bullet_attachment = probe_scene
	d.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 3), H.make_effect_layer(EffectLayerData2D.EFFECT_ON_HIT, 3)]
	return d


## Everything that touches the helper nodes, after the given node was freed.
## Returns the problems found.
func _exercise(where: String) -> Array:
	var problems: Array = []
	make_wall(Vector2(60, 0))
	factory.body_entered.connect(func(_b, _v, _i) -> void: pass)
	factory.is_debugger_enabled = true
	factory.debugger_color = Color(1, 0, 0, 0.5)
	if factory.debugger_color != Color(1, 0, 0, 0.5):
		problems.append("%s: debugger_color did not round-trip" % where)
	factory.debugger_max_providers = 4
	factory.debugger_draw_inactive = true
	var v: BulletVolley2D = factory.spawn_volley(_rich_data())
	if v == null:
		problems.append("%s: spawn refused" % where)
		return problems
	if not v.is_inside_tree():
		problems.append("%s: the volley is not in the tree" % where)
	assert_true(factory.play_sound(H.make_sound(BulletSoundData2D.SOUND_ON_HIT), Vector2.ZERO), "play_sound accepted")
	for k in 20:
		await physics(1)
	await idle(1) # structural calls run at an idle point
	factory.populate_attachments_pool(probe_scene, 2)
	factory.debug_get_total_attachments_amount()
	factory.clear_active_bullets()
	await idle(1)
	if factory.spawn_volley(_rich_data()) == null:
		problems.append("%s: pooled respawn refused" % where)
	factory.stop_sounds()
	factory.is_debugger_enabled = false
	factory.is_debugger_enabled = true
	await physics(2)
	await idle(1)
	var books: Dictionary = factory.debug_assert_no_dangling()
	if not books["ok"]:
		problems.append("%s: %s" % [where, books["error"]])
	return problems


func test_freeing_a_factory_helper_child_never_breaks_the_factory(child_name: String = use_parameters(FACTORY_CHILDREN)) -> void:
	factory.spawn_volley(_rich_data())
	await physics(2)
	var child: Node = factory.get_node_or_null(child_name)
	assert_not_null(child, "%s exists" % child_name)
	child.free()
	var problems := await _exercise(child_name)
	assert_eq("\n".join(problems), "", "the factory survives losing %s" % child_name)
	assert_not_null(factory.get_node_or_null(child_name), "%s was recreated" % child_name)


func test_freeing_the_effects_container_never_breaks_effects() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_rich_data())
	make_wall(Vector2(60, 0))
	factory.body_entered.connect(func(_b, _v, _i) -> void: pass)
	for k in 20: # the On Hit flash creates the effects container
		await physics(1)
		if factory.get_node_or_null("SpriteEffectsContainer") != null:
			break
	var effects: Node = factory.get_node_or_null("SpriteEffectsContainer")
	assert_not_null(effects, "the hit flash made the effects container")
	if effects != null:
		effects.free()
	var problems := await _exercise("effects")
	assert_eq("\n".join(problems), "", "effects survive their nodes being freed")
	assert_true(is_instance_valid(v), "first volley alive (pooled or flying)")


func test_freeing_sound_voices_never_breaks_the_mixer() -> void:
	godot_listener_at(Vector2.ZERO)
	var s := H.make_sound(BulletSoundData2D.SOUND_ON_HIT)
	assert_true(factory.play_sound(s, Vector2.ZERO), "offer accepted")
	await physics(2)
	var voices: Node = factory.get_node_or_null("SoundVoices")
	assert_not_null(voices, "the first play made the voice container")
	if voices != null and voices.get_child_count(true) > 0:
		voices.get_child(0, true).free() # a live voice
	factory.stop_sounds()
	factory.set_is_factory_processing_bullets(false)
	factory.set_is_factory_processing_bullets(true)
	for k in 3:
		assert_true(factory.play_sound(s, Vector2(k, 0)), "offer %d accepted" % k)
		await physics(1)
	voices = factory.get_node_or_null("SoundVoices")
	if voices != null:
		voices.free()
	factory.stop_sounds()
	assert_true(factory.play_sound(s, Vector2.ZERO), "offer after the container died")
	await physics(2)
	factory.debug_get_sound_voices()
	var problems := await _exercise("sound")
	assert_eq("\n".join(problems), "", "sound survives its voices being freed")


## The debugger's shapes are canvas items, not child nodes: there is
## nothing a script could free (it once had to heal freed mesh nodes).
func test_the_debugger_draws_without_child_nodes() -> void:
	factory.is_debugger_enabled = true
	factory.spawn_volley(_rich_data())
	await physics(2)
	var debugger: Node = factory.get_node("BulletVolleysDebugger")
	assert_gt(factory.debug_get_debugger_meshes().size(), 0, "the debugger draws the volley")
	assert_eq(debugger.get_child_count(true), 0, "no child node of any kind")
	var problems := await _exercise("debugger")
	assert_eq("\n".join(problems), "", "the debugger keeps working")


## A debugger that goes while it draws (a script frees it, or its factory
## goes with a scene change while the overlay is on) takes its canvas items
## along: the runner's exit check fails the file on any leaked RID.
func test_a_freed_drawing_debugger_leaks_no_canvas_item() -> void:
	for i in 3:
		factory.spawn_volley(H.make_volley_data(3, 0.0, 20.0))
	factory.is_debugger_enabled = true
	await physics(2)
	assert_eq(factory.debug_get_debugger_meshes().size(), 3, "one drawn mesh per volley")
	factory.get_node("BulletVolleysDebugger").free()
	await idle(2)
	var other := BulletFactory2D.new()
	add(other)
	await idle(1)
	for i in 4:
		other.spawn_volley(H.make_volley_data(3, 0.0, 20.0))
	other.is_debugger_enabled = true
	await physics(2)
	assert_eq(other.debug_get_debugger_meshes().size(), 4, "the second factory draws too")
	other.free() # a scene change with the overlay on
	await idle(2)


## A SceneTree.node_added handler that queue-frees the factory while the
## factory adds one of its own nodes (a laser, a pre-pooled attachment, the
## first sound voice/container) must be survived: the operation finishes on
## the (still alive, queued) factory without an engine error, its books stay
## clean, and a fresh factory still spawns. NOTE: an immediate free() there
## is Godot's own boundary, not the plugin's (probed: freeing an ancestor of
## the node being added inside add_child aborts the engine; §14 never does
## it), so the in-contract queue_free is pinned.
func test_a_node_added_handler_queue_freeing_the_factory_is_survived(mode: String = use_parameters(["laser", "attachments_pool", "sound"])) -> void:
	check_factory_after = false
	godot_listener_at(Vector2.ZERO)
	var armed := [true] # a lambda captures an Array by reference, a bool by value
	var handler := func(n: Node) -> void:
		if armed[0] and is_instance_valid(factory) and factory.is_ancestor_of(n):
			armed[0] = false
			factory.queue_free()
	get_tree().node_added.connect(handler)
	match mode:
		"laser":
			assert_not_null(factory.spawn_laser(H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0), [Transform2D()]), "the laser spawned")
		"attachments_pool":
			factory.populate_attachments_pool(probe_scene, 2)
		"sound":
			# Held: a dead resource's offer is dropped at flush (no voice).
			var s := H.make_sound(BulletSoundData2D.SOUND_ON_HIT)
			assert_true(factory.play_sound(s, Vector2.ZERO), "the offer was accepted")
			for k in 4: # the flush plays it and creates the voice container
				await physics(1)
				if not armed[0]:
					break
	get_tree().node_added.disconnect(handler)
	assert_false(armed[0], "the handler ran during the operation")
	if is_instance_valid(factory): # a synchronously added node: queued, not deleted yet
		assert_true(factory.debug_assert_no_dangling().get("ok", false), "the queued factory's books are clean")
		await idle(2)
	assert_false(is_instance_valid(factory), "the queued factory is gone")
	var fresh := BulletFactory2D.new()
	add(fresh)
	await idle(1)
	assert_not_null(fresh.spawn_volley(H.make_volley_data(2, 0.0, 1.0)), "a subsequent spawn works")
	await idle(1)
	assert_true(fresh.debug_assert_no_dangling().get("ok", false), "the new factory is clean")
