extends BlastTest
## A picture stands as in its file, like on a Sprite2D: the top of the texture (v = 0) at the top
## of what is drawn (-y, 2D's up). Read from the meshes, so it needs no renderer; the pixels:
## `tools/renderer_check.py check --upright`.


func _picture(size := Vector2i(20, 12)) -> ImageTexture:
	return ImageTexture.create_from_image(Image.create(size.x, size.y, false, Image.FORMAT_RGBA8))


## Corners of `mesh` whose UV is not what a Sprite2D of `size` has there.
func _wrong_corners(mesh: Mesh, size: Vector2) -> Array:
	var arrays := mesh.surface_get_arrays(0)
	var wrong: Array = []
	var seen := {}
	for i in (arrays[Mesh.ARRAY_VERTEX] as PackedVector3Array).size():
		var corner: Vector3 = arrays[Mesh.ARRAY_VERTEX][i]
		var uv: Vector2 = arrays[Mesh.ARRAY_TEX_UV][i]
		seen[uv] = true
		if not (Vector2(corner.x, corner.y) / size + Vector2(0.5, 0.5)).is_equal_approx(uv):
			wrong.append([corner, uv])
	assert_eq(seen.size(), 4, "a quad: four corners")
	return wrong


func _data(size := Vector2(20, 12)) -> BulletVolleyData2D:
	var d := H.make_still_data(2)
	d.sprite_frames = null
	d.texture = _picture()
	d.texture_size = size
	return d


func test_a_bullet_stands_upright_and_so_does_a_reused_one() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	assert_eq(_wrong_corners(v.multimesh.mesh, Vector2(20, 12)), [], "a new volley")
	v.disable_bullet(0)
	v.disable_bullet(1)
	step_factory(2)
	var again: BulletVolley2D = factory.spawn_volley(_data(Vector2(40, 8)))
	assert_eq(again, v, "the same volley")
	assert_eq(_wrong_corners(again.multimesh.mesh, Vector2(40, 8)), [], "reused in another size")
	expect_no_errors()


func test_a_bullet_that_takes_its_look_off_stands_upright() -> void:
	var d := _data()
	d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_ARCANE_ORB)
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_look(null)
	assert_eq(_wrong_corners(v.multimesh.mesh, Vector2(20, 12)), [], "the plain picture again")
	expect_no_errors()


func test_the_users_own_mesh_is_left_alone() -> void:
	var d := _data()
	var quad := QuadMesh.new()
	quad.size = Vector2(20, 12)
	d.mesh = quad
	var v: BulletVolley2D = factory.spawn_volley(d)
	assert_eq(v.multimesh.mesh, quad, "the very mesh")
	assert_eq(quad.size, Vector2(20, 12), "not turned over")
	expect_no_errors()


func test_trail_and_one_shot_effects_stand_upright() -> void:
	var layer := EffectLayerData2D.new()
	layer.sprite_frames = SpriteFrames.new()
	layer.sprite_frames.add_frame(&"default", _picture())
	var d := _data()
	d.effect_layers = [layer] as Array[EffectLayerData2D]
	var v: BulletVolley2D = factory.spawn_volley(d)
	factory.spawn_layer_effect(layer, Transform2D(0.0, Vector2(50, 50)), 1.0, Color.WHITE)
	step_factory(1)
	var trails := trail_shard_draws(v)
	var effects := effect_shard_draws()
	assert_gt(trails.size(), 0, "a trail is drawn")
	assert_gt(effects.size(), 0, "a one-shot is drawn")
	for shard: Dictionary in trails + effects:
		assert_eq(_wrong_corners((shard["multimesh"] as MultiMesh).mesh, Vector2(20, 12)), [], "a shard")
	expect_no_errors()


## Points on the upper side of a beam flying right have the smaller v.
func _sides_wrong(mesh: Dictionary, beam_y: float) -> int:
	var wrong := 0
	for i in mesh["points"].size():
		var above: float = signf(mesh["points"][i].y - beam_y)
		var in_picture: float = signf(mesh["uvs"][i].y - 0.5)
		if above != in_picture:
			wrong += 1
	assert_gt(mesh["points"].size(), 0, "a body is drawn")
	return wrong


func test_the_picture_of_a_beam_stands_upright() -> void:
	for mode: LaserData2D.BodyMode in [LaserData2D.BODY_STRETCH, LaserData2D.BODY_TILE]:
		for soft: bool in [false, true]:
			var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
			d.body_mode = mode
			d.antialiased = soft
			var l: LaserVolley2D = factory.spawn_laser(d, [Transform2D(0.0, Vector2(50, 50))] as Array[Transform2D])
			step_factory(1)
			assert_eq(_sides_wrong(l.debug_get_body_mesh(1.0), 50.0), 0, "mode %d, antialiased %s" % [mode, soft])
	expect_no_errors()


func test_the_picture_of_a_lightning_arc_stands_upright() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	d.lightning = LaserLightning2D.new()
	d.lightning.custom_texture = _picture()
	d.lightning.jaggedness = 0.0
	d.lightning.sway = 0.0
	d.lightning.strands = 1
	d.lightning.fork_chance = 0.0
	var l: LaserVolley2D = factory.spawn_laser(d, [Transform2D(0.0, Vector2(50, 50))] as Array[Transform2D])
	step_factory(1)
	assert_eq(_sides_wrong(l.debug_get_lightning(1.0)["arcs"], 50.0), 0, "the arc")
	expect_no_errors()
