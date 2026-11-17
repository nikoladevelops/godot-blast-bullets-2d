extends BlastTest
## The mass frees (reset, free_bullets_pool, free_active_bullets,
## free_disabled_bullets) run user code while they delete (tree_exiting,
## attachment callbacks). A handler there may drain or re-pool ANOTHER
## volley: whatever the call then deletes is never left in the pool or the
## volley list, and whatever it spares stays usable.


func _pair() -> Array:
	var d := H.make_volley_data(2, 0.0, 30.0)
	return [d, factory.spawn_volley(d), factory.spawn_volley(d)]


func _books_ok(what: String) -> void:
	var books: Dictionary = factory.debug_assert_no_dangling()
	assert_true(books["ok"], "%s: %s" % [what, books["error"]])


func test_reset_with_a_handler_clearing_another_volley() -> void:
	var p := _pair()
	var c: BulletVolley2D = p[2]
	p[1].tree_exiting.connect(func(): if is_instance_valid(c): c.clear_all_bullets())
	factory.reset()
	_books_ok("after reset")
	assert_not_null(factory.spawn_volley(p[0]), "the next same-key spawn works")
	_books_ok("after the spawn")


func test_reset_with_a_handler_pooling_a_parked_volley() -> void:
	var p := _pair()
	var c: BulletVolley2D = p[2]
	c.set_is_auto_pooling_enabled(false)
	c.disable_bullet(0)
	c.disable_bullet(1)
	p[1].tree_exiting.connect(func(): if is_instance_valid(c): c.is_auto_pooling_enabled = true)
	factory.reset()
	_books_ok("after reset")
	assert_not_null(factory.spawn_volley(p[0]), "the next same-key spawn works")


func test_free_bullets_pool_with_a_handler_clearing_an_active_volley() -> void:
	var p := _pair()
	var pooled: BulletVolley2D = p[1]
	var c: BulletVolley2D = p[2]
	pooled.clear_all_bullets()
	pooled.tree_exiting.connect(func(): if is_instance_valid(c): c.clear_all_bullets())
	factory.free_bullets_pool()
	_books_ok("after free_bullets_pool")
	assert_not_null(factory.spawn_volley(p[0]), "the next same-key spawn works")
	_books_ok("after the spawn")


func test_free_active_bullets_with_a_handler_clearing_another_active_volley() -> void:
	var p := _pair()
	var c: BulletVolley2D = p[2]
	p[1].tree_exiting.connect(func(): if is_instance_valid(c): c.clear_all_bullets())
	factory.free_active_bullets()
	_books_ok("after free_active_bullets")
	assert_not_null(factory.spawn_volley(p[0]), "the next same-key spawn works")
	_books_ok("after the spawn")


func test_free_disabled_bullets_with_a_handler_clearing_an_active_volley() -> void:
	var p := _pair()
	var pooled: BulletVolley2D = p[1]
	var c: BulletVolley2D = p[2]
	pooled.clear_all_bullets()
	pooled.tree_exiting.connect(func(): if is_instance_valid(c): c.clear_all_bullets())
	factory.free_disabled_bullets()
	_books_ok("after free_disabled_bullets")
	if is_instance_valid(c):
		assert_false(c.is_pooled() and factory.debug_get_bullets_pool_amount() == 0, "never 'pooled' outside the pool")
	assert_not_null(factory.spawn_volley(p[0]), "the next same-key spawn works")
	_books_ok("after the spawn")


## A volley a script moved out of a dying factory (from an attachment
## callback of the factory's teardown) never touches that factory's freed
## pool again: pooling it later pools nothing, and another factory's pool
## stays its own.
func test_a_volley_that_escaped_a_freed_factory_never_pools_into_freed_memory() -> void:
	AttachmentHookProbe2D.clear_hook()
	check_factory_after = false
	var holder := Node2D.new()
	add(holder)
	var scene := PackedScene.new()
	var probe_node: Node = AttachmentHookProbe2D.new()
	scene.pack(probe_node)
	probe_node.free()
	var b_data := H.make_volley_data(1, 0.0, 30.0)
	var a_data := H.make_volley_data(1, 0.0, 30.0)
	a_data.shared_bullet_attachment = scene
	var b: BulletVolley2D = factory.spawn_volley(b_data)
	var a: BulletVolley2D = factory.spawn_volley(a_data)
	await idle(1)
	a.bullet_get_attachment(0).reparent(holder)
	AttachmentHookProbe2D.hook_on = ["disable"]
	AttachmentHookProbe2D.hook = func() -> void:
		if is_instance_valid(b) and b.get_parent() != holder:
			b.reparent(holder)
	var f := factory
	f.free()
	AttachmentHookProbe2D.clear_hook()
	assert_true(is_instance_valid(b), "the volley escaped the teardown")
	b.disable_bullet(0)
	var f2 := BulletFactory2D.new()
	add_child_autofree(f2)
	await idle(1)
	b.set_is_auto_pooling_enabled(true)
	assert_false(b.is_pooled(), "its factory is gone: nothing to pool into")
	assert_eq(f2.debug_get_bullets_pool_amount(), 0, "another factory's pool stays its own")
	b.free()
	assert_not_null(f2.spawn_volley(b_data), "the other factory spawns the same key")
	var books: Dictionary = f2.debug_assert_no_dangling()
	assert_true(books["ok"], books["error"])
