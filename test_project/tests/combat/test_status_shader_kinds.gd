extends BlastTest
## The shader that paints statuses holds the surfaces somebody announced (warm_up,
## spawners, hurtboxes), not all 18: Apple's GLES compiler took minutes for those.
## A mix of announced ones never brings a new shader.
## own process: the announced surfaces stay for the whole game


func _status(surface: BulletStatus2D.Surface) -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = str(surface)
	s.surface = surface
	s.duration_sec = 0.0
	s.grow_sec = 0.0
	return s


func _body() -> BulletHurtbox2D:
	var sprite := Sprite2D.new()
	sprite.texture = H.make_texture()
	var box := BulletHurtbox2D.new()
	box.flash_sec = 0.0
	sprite.add_child(box)
	add(sprite)
	return box


func _shader(box: BulletHurtbox2D) -> Shader:
	return ((box.get_parent() as Sprite2D).material as ShaderMaterial).shader


func _kinds(shader: Shader) -> Array[int]:
	var found: Array[int] = []
	for hit in RegEx.create_from_string("if \\(what == (\\d+)\\) \\{ return").search_all(shader.code):
		found.append(hit.get_string(1).to_int())
	if "#define BB_GLITCH" in shader.code:
		found.append(BulletStatus2D.SURFACE_GLITCH)
	return found


func _painted(box: BulletHurtbox2D, statuses: Array[BulletStatus2D]) -> Shader:
	for s in statuses:
		box.add_status(s)
	await idle(2)
	return _shader(box)


func test_the_shader_grows_with_what_is_announced() -> void:
	var ice := _status(BulletStatus2D.SURFACE_ICE)
	var fire := _status(BulletStatus2D.SURFACE_FIRE)
	assert_true(factory.warm_up(ice))
	assert_eq(factory.debug_get_warm_up_draws(), 2, "a sprite and the shell")
	var frozen := _body()
	var first := await _painted(frozen, [ice])
	assert_eq(_kinds(first), [1, 3], "a tint stands in for what can't be painted")

	assert_true(factory.warm_up(fire))
	await idle(6)
	assert_same(_shader(frozen), first, "nobody gets a new shader for nothing")
	var burning := await _painted(_body(), [fire])
	assert_eq(_kinds(burning), [1, 2, 3])
	assert_same(await _painted(_body(), [ice, fire]), burning, "a mix of announced ones was ready")
	assert_same(await _painted(_body(), [ice]), burning)
	assert_same(await _painted(frozen, [fire]), burning, "also on top of one")

	# Together in one frame: what is out of date before it was drawn is not drawn.
	await idle(6)
	assert_eq(factory.debug_get_warm_up_draws(), 0)
	assert_true(factory.warm_up(_status(BulletStatus2D.SURFACE_LAVA)))
	assert_true(factory.warm_up(_status(BulletStatus2D.SURFACE_GLITCH)))
	assert_eq(factory.debug_get_warm_up_draws(), 3, "one for sprites, two shells")
	assert_eq(_kinds(await _painted(_body(), [_status(BulletStatus2D.SURFACE_LAVA)])), [1, 2, 3, 6, 15])
	await idle(6)

	# Nobody said a word about this one: it is painted all the same, and the other
	# kinds of bodies get the new shader before they need it.
	var line := Line2D.new()
	var dark := BulletHurtbox2D.new()
	dark.flash_sec = 0.0
	line.add_child(dark)
	add(line)
	await idle(6)
	assert_eq(factory.debug_get_warm_up_draws(), 0)
	var slimed := _body()
	slimed.add_status(_status(BulletStatus2D.SURFACE_SLIME))
	var drawn := 0
	for i in 4:
		await idle(1)
		drawn = maxi(drawn, factory.debug_get_warm_up_draws())
	assert_eq(drawn, 2, "lines and sprites")
	await idle(6)
	assert_eq(_kinds(_shader(slimed)), [1, 2, 3, 6, 16, 15])

	# Edited while it is on somebody.
	ice.surface = BulletStatus2D.SURFACE_SAND
	await idle(2)
	assert_has(_kinds(_shader(frozen)), BulletStatus2D.SURFACE_SAND)
	expect_no_errors()


func test_picture_layers_use_a_bounded_count_from_the_vertex_stage() -> void:
	# SwiftShader GLES 4.0.0.1 reads even a single int uniform incorrectly in
	# fragment(). Using it as the loop bound crashed the renderer on an empty draw.
	var code := (await _painted(_body(), [_status(BulletStatus2D.SURFACE_TINT)])).code
	assert_string_contains(code, "varying flat int bb_total;")
	assert_string_contains(code.get_slice("void fragment()", 0), "bb_total = min(bb_count, BB_LAYERS);")
	var fragment := code.get_slice("void fragment()", 1)
	assert_string_contains(fragment, "k < bb_total")
	assert_false("bb_count" in fragment)
	expect_no_errors()
