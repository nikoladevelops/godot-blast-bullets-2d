extends BlastTest
## Read the shell instance data before upload, including the pose between ticks.

const DT := 1.0 / 60.0


func _ice() -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = &"frost"
	s.surface = BulletStatus2D.SURFACE_ICE
	s.grow_sec = 0.0
	s.duration_sec = 0.0
	return s


func _rows() -> Array:
	return factory.debug_get_status_shells()


func test_shared_kinds_follow_the_drawn_size_and_canvas_settings() -> void:
	assert_has_method(factory, "debug_get_status_shells")
	var d := H.make_volley_data(2)
	d.texture_size = Vector2(32, 8)
	var v := factory.spawn_volley(d)
	var w := factory.spawn_volley(d)
	var ice := _ice()
	v.all_bullets_add_status(ice)
	w.bullet_add_status(1, ice)
	step_factory()
	var rows := _rows()
	assert_eq(rows.size(), 1)
	assert_eq(rows[0].count, 3)
	assert_eq(rows[0].status_id, ice.get_instance_id())
	assert_almost_eq(rows[0].sizes[0], 16.0 * 1.35, 0.001)
	assert_almost_eq(rows[0].places[1], v.get_bullet_transform(1).origin, Vector2.ONE * 0.001)
	w.z_index = 3
	w.light_mask = 4
	w.visibility_layer = 8
	rows = _rows()
	assert_eq(rows.size(), 2)
	assert_eq(rows[1].z_index, 3)
	assert_eq(rows[1].light_mask, 4)
	assert_eq(rows[1].visibility_layer, 8)
	w.hide()
	assert_eq(_rows()[0].count, 2)
	v.disable_bullet(0)
	assert_eq(_rows()[0].count, 1)
	ice.bullet_shell_scale = 0.0
	assert_eq(_rows(), [])
	ice.bullet_shell_scale = 2.0
	assert_almost_eq(_rows()[0].sizes[0], 32.0, 0.001)
	ice.surface = BulletStatus2D.SURFACE_NONE
	assert_eq(_rows(), [])


func test_opposite_orders_keep_the_older_surface_underneath() -> void:
	var v := quick_volley(2)
	var ice := _ice()
	var fire := _ice()
	fire.status_name = &"fire"
	fire.surface = BulletStatus2D.SURFACE_FIRE
	v.bullet_add_status(0, ice)
	v.bullet_add_status(0, fire)
	v.bullet_add_status(1, fire)
	v.bullet_add_status(1, ice)
	step_factory()
	var rows := _rows()
	for i in 2:
		var ids := []
		for row in rows:
			if row.places.has(v.get_bullet_transform(i).origin):
				ids.append(row.status_id)
		var expected := [ice.get_instance_id(), fire.get_instance_id()]
		if i == 1:
			expected.reverse()
		assert_eq(ids, expected)


func test_grow_hold_freeze_and_thaw() -> void:
	var v := quick_volley(1)
	var s := _ice()
	s.grow_sec = 4 * DT
	s.fade_sec = 4 * DT
	v.bullet_add_status(0, s)
	step_factory(2)
	assert_almost_eq(_rows()[0].spread[0], 0.5, 0.001)
	factory.time_scale = 0.0
	var held := _rows()
	step_factory(3)
	assert_eq(_rows(), held)
	factory.time_scale = 1.0
	factory.is_factory_processing_bullets = false
	await idle(2)
	assert_eq(_rows(), held)
	factory.is_factory_processing_bullets = true
	step_factory(2)
	assert_almost_eq(_rows()[0].spread[0], 1.0, 0.001)
	v.bullet_clear_status(0, &"frost")
	step_factory(3)
	assert_almost_eq(_rows()[0].spread[0], 0.25, 0.001)
	step_factory(2)
	assert_eq(_rows(), [])


func test_pool_and_parking_erase_the_drawing_and_release_its_last_status() -> void:
	var d := H.make_volley_data(1)
	var v := factory.spawn_volley(d)
	var victim := Node.new()
	add_child_autofree(victim)
	var script := GDScript.new()
	script.source_code = "extends BulletStatus2D\nvar victim: Object\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and is_instance_valid(victim): BulletFactory2D.debug_free_like_release(victim)\n"
	script.reload()
	var s := _ice()
	s.set_script(script)
	s.set("victim", victim)
	v.bullet_add_status(0, s)
	s = null
	step_factory()
	assert_eq(_rows().size(), 1)
	v.clear_all_bullets()
	assert_true(freed_or_going(victim))
	assert_eq(_rows(), [])
	assert_same(factory.spawn_volley(d), v)
	assert_eq(_rows(), [])
	v.is_auto_pooling_enabled = false
	v.bullet_add_status(0, _ice())
	step_factory()
	assert_eq(_rows().size(), 1)
	v.disable_bullet(0)
	assert_true(v.is_parked())
	assert_eq(_rows(), [])


func test_both_interpolated_kinds_match_the_start_of_the_step_headless() -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	var d := H.make_volley_data(1, 300.0)
	var plain := factory.spawn_volley(d)
	d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_ICE_SHARD)
	d.look.size = 2.0
	var worn := factory.spawn_volley(d)
	var s := _ice()
	plain.bullet_add_status(0, s)
	worn.bullet_add_status(0, s)
	step_factory(4)
	await idle(1)
	await get_tree().create_timer(0.0).timeout
	var row: Dictionary = _rows()[0]
	var i := 0
	for v in [plain, worn]:
		var expected: Vector2 = v.get_bullet_transform(0).origin - v.get_bullet_velocity(0) * DT
		assert_almost_eq(row.places[i], expected, Vector2.ONE * 0.01)
		assert_almost_eq(row.sizes[i], 16.0 * 1.35 * (i + 1), 0.001)
		i += 1


func test_scale_in_with_unequal_axes_and_a_moved_factory() -> void:
	factory.position = Vector2(70, 90)
	factory.rotation = 0.6
	factory.scale = Vector2(2, 1.5)
	var d := H.make_volley_data(1, 0)
	d.transforms = [Transform2D(Vector2(0, 2), Vector2(-0.5, 0), Vector2(5, 3))]
	d.scale_in_sec = 0.25
	d.scale_in_from = 0.2
	var v := factory.spawn_volley(d)
	v.bullet_add_status(0, _ice())
	step_factory(2, 0.0625)
	var row: Dictionary = _rows()[0]
	assert_almost_eq(row.places[0], Vector2(5, 3), Vector2.ONE * 0.001)
	assert_almost_eq(row.sizes[0], 16 * 0.6 * 1.35, 0.001)


func test_shell_alpha_tracks_the_drawn_volley_and_each_bullet() -> void:
	var d := H.make_volley_data(2, 0, 1)
	d.use_bullet_colors = true
	d.bullet_colors = PackedColorArray([Color(1, 0, 0, 0.5), Color.WHITE])
	d.fade_in_sec = 0.5
	d.fade_out_sec = 0.5
	var v := factory.spawn_volley(d)
	v.all_bullets_add_status(_ice())
	v.modulate = Color(0, 1, 0, 0.5)
	step_factory(4, 0.0625)
	var row: Dictionary = _rows()[0]
	assert_true(row.has("alpha"))
	if not row.has("alpha"):
		return
	assert_almost_eq(v.self_modulate.a, 0.5, 0.001)
	assert_almost_eq(row.alpha[0], 0.125, 0.001)
	assert_almost_eq(row.alpha[1], 0.25, 0.001)
	step_factory(4, 0.0625)
	assert_almost_eq(_rows()[0].alpha[1], 0.5, 0.001)
	step_factory(4, 0.0625)
	# Fade-out reads the remaining life before this step spends it.
	assert_almost_eq(v.self_modulate.a, 0.625, 0.001)
	assert_almost_eq(_rows()[0].alpha[1], 0.3125, 0.001)
	step_factory(1, 0.0625)
	assert_almost_eq(_rows()[0].alpha[1], 0.25, 0.001)
	v.set_bullet_color(1, Color.TRANSPARENT)
	assert_eq(_rows()[0].alpha[1], 0.0)
	v.self_modulate = Color(1, 0, 1, 0.25)
	assert_almost_eq(_rows()[0].alpha[0], 0.0625, 0.001)


func test_dressed_shell_alpha_follows_the_lifetime_ramp() -> void:
	var d := H.make_volley_data(1, 0, 1)
	d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_ICE_SHARD)
	d.modulate_ramp = Gradient.new()
	d.modulate_ramp.set_color(0, Color.WHITE)
	d.modulate_ramp.set_color(1, Color.TRANSPARENT)
	var v := factory.spawn_volley(d)
	v.bullet_add_status(0, _ice())
	step_factory(4, 0.0625)
	assert_almost_eq(v.self_modulate.a, 0.75, 0.001)
	assert_almost_eq(_rows()[0].alpha[0], 0.75, 0.001)
