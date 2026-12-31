extends BlastTest
## What the GPU draws must match the simulation: the multimesh instance
## buffer is uploaded in ONE set_buffer at spawn (no per-instance writes), so
## these tests read the multimesh back and compare every instance with the
## bullet transforms - on a cold spawn, a pooled re-spawn, after a tick, and
## for a spawner shot (native transform path).


## Instance i from the raw 2D multimesh buffer ([x.x, y.x, 0, o.x, x.y,
## y.y, 0, o.y] per instance). Read the buffer, not get_instance_transform_2d:
## the headless dummy RenderingServer stores buffers but answers identity for
## per-instance getters.
static func _instance(buf: PackedFloat32Array, i: int) -> Transform2D:
	var b := i * 8
	return Transform2D(Vector2(buf[b], buf[b + 4]), Vector2(buf[b + 1], buf[b + 5]), Vector2(buf[b + 3], buf[b + 7]))


func _assert_buffer_matches(v: BulletVolley2D, label: String) -> void:
	var mm: MultiMesh = v.multimesh
	assert_not_null(mm, label + ": multimesh")
	assert_eq(mm.instance_count, v.get_amount_bullets(), label + ": instance count")
	var buf: PackedFloat32Array = mm.buffer
	assert_eq(buf.size(), v.get_amount_bullets() * 8, label + ": 2D transform buffer size")
	var inv := v.get_global_transform().affine_inverse()
	var bad := -1
	for i in v.get_amount_bullets():
		var want: Transform2D = inv * v.get_bullet_transform(i)
		var got: Transform2D = _instance(buf, i)
		if got.origin.distance_to(want.origin) > 0.01 or got.x.distance_to(want.x) > 0.001:
			bad = i
			break
	assert_eq(bad, -1, label + ": every instance drawn where its bullet is (first mismatch index)")


func _data() -> BulletVolleyData2D:
	var d := H.make_volley_data(64, 120.0, 30.0)
	var arr: Array = []
	for i in 64:
		arr.append(Transform2D(0.1 * i, Vector2(10 * (i % 8), 12 * int(i / 8.0))))
	d.transforms = arr
	return d


func test_cold_spawn_buffer() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	_assert_buffer_matches(v, "cold spawn")


func test_pooled_respawn_buffer() -> void:
	var first: BulletVolley2D = factory.spawn_volley(_data())
	await physics(3)
	await idle(1)
	first.clear_all_bullets()
	await idle(2)
	var d := _data()
	var arr: Array = []
	for i in 64:
		arr.append(Transform2D(-0.05 * i, Vector2(400 - 5 * i, 300 + 3 * i)))
	d.transforms = arr
	factory.debug_reset_pool_stats()
	var v: BulletVolley2D = factory.spawn_volley(d)
	assert_eq(int(factory.debug_get_pool_hit_stats()["hits"]), 1, "re-spawn is a pool hit")
	_assert_buffer_matches(v, "pooled re-spawn (no stale previous-life poses)")


func test_buffer_after_ticks() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(5)
	_assert_buffer_matches(v, "after 5 ticks")


func test_spawner_native_shot_buffer() -> void:
	var sp := make_spawner(H.make_volley_data(1, 100.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 50)
	sp.position = Vector2(300, 200)
	sp.rotation = 0.4
	watch_signals(sp)
	assert_true(sp.shoot_once(), "shot fires")
	var v: BulletVolley2D = get_signal_parameters(sp, "volley_fired", 0)[0]
	_assert_buffer_matches(v, "spawner native shot")
	var expected: Array = sp.collect_spawn_transforms()
	for i in v.get_amount_bullets():
		assert_almost_eq(v.get_bullet_transform(i).origin, (expected[i] as Transform2D).origin, Vector2(0.01, 0.01), "bullet %d spawned at its pattern slot" % i)


## Bullet i as the renderer holds it, whatever the volley's format.
func _drawn(v: BulletVolley2D, i: int) -> Transform2D:
	var buf: PackedFloat32Array = v.multimesh.buffer
	@warning_ignore("integer_division")
	var b := i * (buf.size() / v.get_amount_bullets())
	return Transform2D(Vector2(buf[b], buf[b + 4]), Vector2(buf[b + 1], buf[b + 5]), Vector2(buf[b + 3], buf[b + 7]))


## A script's change to one bullet is drawn with the frame it happened in, also
## while no volley ticks (one upload for all of them: a write of its own per
## bullet made Godot read the whole buffer back from the graphics card).
func test_single_writes_are_drawn_without_a_tick(colored: bool = use_parameters([false, true])) -> void:
	var d := _data()
	if colored:
		var colors: PackedColorArray = []
		for i in 64:
			colors.append(Color8(i, 2 * i, 3 * i, 255))
		d.use_bullet_colors = true
		d.bullet_colors = colors
	var v: BulletVolley2D = factory.spawn_volley(d)
	await idle(2)
	factory.set_is_factory_processing_bullets(false)
	v.disable_bullet(3)
	v.teleport_bullet(5, Vector2(700, 80))
	if colored:
		v.set_bullet_color(7, Color(1, 0, 0, 0.5))
	await get_tree().process_frame
	await get_tree().process_frame
	assert_eq(_drawn(v, 3), Transform2D(Vector2.ZERO, Vector2.ZERO, Vector2.ZERO), "a frozen bullet is not drawn")
	assert_almost_eq(_drawn(v, 5).origin, Vector2(700, 80), Vector2(0.01, 0.01), "a teleported one is drawn at its new place")
	assert_almost_eq(_drawn(v, 6).origin, v.get_bullet_transform(6).origin, Vector2(0.01, 0.01), "the others stay")
	if colored:
		var buf: PackedFloat32Array = v.multimesh.buffer
		assert_eq(Array(buf.slice(7 * 12 + 8, 7 * 12 + 12)), [1.0, 0.0, 0.0, 0.5], "the new color")
		assert_almost_eq(buf[3 * 12 + 10], Color(0.0, 0.0, 9.0 / 255.0).srgb_to_linear().b, 0.0001, "a frozen bullet keeps its color")
	v.enable_bullet(3)
	await get_tree().process_frame
	await get_tree().process_frame
	assert_almost_eq(_drawn(v, 3).origin, v.get_bullet_transform(3).origin, Vector2(0.01, 0.01), "woken, it is drawn again")


## A handler inside the sweep may change a volley that was drawn already.
func test_a_write_inside_the_sweep_is_drawn_with_that_sweep() -> void:
	var early: BulletVolley2D = factory.spawn_volley(_data())
	var late: BulletVolley2D = factory.spawn_volley(_data())
	await idle(2)
	late.attach_time_based_function(0.001, func() -> void:
		early.disable_bullet(9)
		early.teleport_bullet(10, Vector2(-300, 40)), false)
	factory.debug_advance_time(1.0 / 60.0)
	assert_false(early.is_bullet_status_enabled(9), "the handler ran")
	assert_eq(_drawn(early, 9), Transform2D(Vector2.ZERO, Vector2.ZERO, Vector2.ZERO), "not drawn any more")
	assert_almost_eq(_drawn(early, 10).origin, Vector2(-300, 40), Vector2(0.01, 0.01), "drawn at its new place")
