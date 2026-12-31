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


func test_intro_hurt_and_death_each_play_once_and_revive_cancels_death() -> void:
	var a := BulletActor2D.new()
	var frames := SpriteFrames.new()
	for clip in [&"default", &"intro", &"run", &"hurt", &"death"]:
		if clip != &"default":
			frames.add_animation(clip)
		frames.set_animation_speed(clip, 10.0)
		frames.add_frame(clip, GradientTexture2D.new())
	a.sprite_frames = frames
	a.hurt_animation = &"hurt"
	a.death_animation = &"death"
	var s := ActorState2D.new()
	s.transition_animation = &"intro"
	s.animation = &"run"
	s.blend_sec = 0.05
	s.entry_status = BulletStatus2D.new()
	s.entry_status.status_name = &"fresh"
	a.add_child(s)
	add(a)
	await idle(2)
	assert_true(a.has_status(&"fresh"))
	assert_same(a.debug_get_frame(), frames.get_frame_texture(&"intro", 0))
	assert_gt(a.get_state_time(), 0.0)
	await idle(6)
	assert_same(a.debug_get_frame(), frames.get_frame_texture(&"run", 0))
	a.take_damage(1.0)
	assert_same(a.debug_get_frame(), frames.get_frame_texture(&"hurt", 0))
	await idle(7)
	assert_same(a.debug_get_frame(), frames.get_frame_texture(&"run", 0))
	a.kill()
	await idle(2)
	assert_true(a.is_dead())
	assert_same(a.debug_get_frame(), frames.get_frame_texture(&"death", 0))
	a.revive()
	await idle(9)
	assert_false(a.is_dead())
	a.kill()
	await idle(9)
	assert_false(is_instance_valid(a))


func test_missing_state_clip_warns_once() -> void:
	var a := BulletActor2D.new()
	var s := ActorState2D.new()
	a.add_child(s)
	s.animation = &"missing"
	s.transition_animation = &"missing"
	add(a)
	assert_eq(s.get_setup_warnings().size(), 1)


func test_rotating_art_never_disables_area_transform_updates() -> void:
	var a := BulletActor2D.new()
	a.speed = 120
	a.body_radius = 20
	a.position = Vector2(640, 200)
	add(a)
	await idle(2)
	a.position = Vector2(80, 90)
	await idle(2)
	var query := PhysicsPointQueryParameters2D.new()
	query.collide_with_areas = true
	query.collide_with_bodies = false
	query.position = a.global_position
	var space := a.get_world_2d().direct_space_state
	assert_eq(space.intersect_point(query).size(), 1, "hit at new position")
	query.position = Vector2(640, 200)
	assert_eq(space.intersect_point(query).size(), 0, "spawn position is clear")


func _sheet_frames(sheet: Texture2D, amount := 3) -> SpriteFrames:
	var frames := SpriteFrames.new()
	for i in amount:
		var cut := AtlasTexture.new()
		cut.atlas = sheet
		cut.region = Rect2(i * 8, 0, 8, 8)
		frames.add_frame(&"default", cut)
	return frames


func _wearing(frames: SpriteFrames) -> BulletActor2D:
	var a := BulletActor2D.new()
	a.sprite_frames = frames
	return add(a) as BulletActor2D


func test_characters_share_the_pictures_cut_from_a_sheet() -> void:
	var sheet := H.make_texture(32)
	var frames := _sheet_frames(sheet)
	var other := _sheet_frames(sheet)
	var a := _wearing(frames)
	var b := _wearing(frames)
	var first := a.debug_get_frame()
	assert_true(first is ImageTexture, "cut out")
	assert_same(b.debug_get_frame(), first, "once for both")
	a.sprite_frames = other
	assert_ne(a.debug_get_frame(), first, "another kind")
	a.sprite_frames = frames
	assert_same(a.debug_get_frame(), first, "back again: still there, b wears it")
	# Every edit counts for whoever comes next, whoever wears it already keeps it.
	(frames.get_frame_texture(&"default", 0) as AtlasTexture).region = Rect2(0, 0, 4, 6)
	var c := _wearing(frames)
	assert_eq(c.debug_get_frame().get_size(), Vector2(4, 6), "a new region")
	assert_eq([a.debug_get_frame().get_size(), b.debug_get_frame().get_size()], [Vector2(8, 8), Vector2(8, 8)])
	var d := _wearing(frames)
	assert_same(d.debug_get_frame(), c.debug_get_frame())
	# With the last user they go.
	var gone: WeakRef = weakref(first)
	first = null
	a.free()
	assert_not_null(gone.get_ref(), "b still has it")
	b.sprite_frames = null
	assert_null(gone.get_ref(), "nobody keeps it")


func test_a_speed_edit_reaches_the_next_character_though_they_share() -> void:
	var frames := _sheet_frames(H.make_texture(32))
	frames.set_animation_speed(&"default", 0.0)
	var held := _wearing(frames)
	frames.set_animation_speed(&"default", 10.0)
	var quick := _wearing(frames)
	assert_same(quick.debug_get_frame(), held.debug_get_frame(), "one picture")
	await idle(9)
	assert_ne(quick.debug_get_frame(), held.debug_get_frame(), "but it plays")


func test_a_reset_cuts_the_pictures_again() -> void:
	# For a sheet repainted in place (a headless run can't repaint: only the new cut is seen here).
	var frames := _sheet_frames(H.make_texture(32))
	var a := _wearing(frames)
	assert_same(_wearing(frames).debug_get_frame(), a.debug_get_frame())
	factory.reset()
	assert_ne(_wearing(frames).debug_get_frame(), a.debug_get_frame())


# Reading a sheet can run a script while the first character is still baking.
class SheetWithHook extends Texture2D:
	var hook: Callable

	func _get_width() -> int:
		return 16

	func _get_height() -> int:
		return 16

	func _get_image() -> Image:
		if hook.is_valid():
			var once := hook
			hook = Callable()
			once.call()
		return Image.create_empty(16, 16, false, Image.FORMAT_RGBA8)


func test_overlapping_bakes_keep_the_same_cut() -> void:
	var sheet := SheetWithHook.new()
	var frames := _sheet_frames(sheet, 1)
	var first := _wearing(null)
	var second := _wearing(null)
	sheet.hook = func(): second.sprite_frames = frames
	first.sprite_frames = frames
	assert_not_null(first.debug_get_frame())
	assert_same(first.debug_get_frame(), second.debug_get_frame())
	assert_same(_wearing(frames).debug_get_frame(), first.debug_get_frame())


func test_a_worker_loading_an_actor_does_not_block_the_main_thread_factory() -> void:
	var sheet := SheetWithHook.new()
	var frames := _sheet_frames(sheet, 1)
	var entered := Semaphore.new()
	var resume := Semaphore.new()
	sheet.hook = func():
		entered.post()
		resume.wait()
	var worker := Thread.new()
	var load_actor := func() -> BulletActor2D:
		var actor := BulletActor2D.new()
		actor.sprite_frames = frames
		return actor
	quick_volley()
	var started := worker.start(load_actor)
	assert_eq(started, OK)
	if started != OK:
		return
	while worker.is_alive() and not entered.try_wait():
		await idle(1)
	assert_true(worker.is_alive(), "the worker is reading the sheet")
	factory.reset()
	resume.post()
	var actor: BulletActor2D = worker.wait_to_finish()
	assert_eq(factory.get_active_bullet_count(), 0, "the main thread was outside every callback")
	assert_not_null(actor.debug_get_frame())
	actor.free()


func test_many_workers_that_load_the_same_frames_share_one_cut() -> void:
	var sheet := H.make_texture(512)
	for round in 3:
		var cut := AtlasTexture.new()
		cut.atlas = sheet
		cut.region = Rect2(0, 0, 500, 500)
		var frames := SpriteFrames.new()
		frames.add_frame(&"default", cut)
		var go := Semaphore.new()
		var load_actor := func() -> BulletActor2D:
			var actor := BulletActor2D.new()
			go.wait()
			actor.sprite_frames = frames
			return actor
		var workers: Array[Thread] = []
		for i in 6:
			workers.append(Thread.new())
			workers[i].start(load_actor)
		for i in 6:
			go.post()
		while workers.any(func(worker): return worker.is_alive()):
			await idle(1)
		var cuts := {}
		for worker in workers:
			var actor: BulletActor2D = worker.wait_to_finish()
			cuts[actor.debug_get_frame()] = true
			actor.free()
		assert_eq(cuts.size(), 1, "round %d" % round)
	# Nothing the workers did is left open: the main thread may still do everything.
	quick_volley()
	factory.reset()
	assert_eq(factory.get_active_bullet_count(), 0)
