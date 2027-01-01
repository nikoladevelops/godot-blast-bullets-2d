extends BlastTest
## A factory thins only the decorative quads of its own looks. The UVs still
## name the original layer and particle, including on the way back to full detail.


func _data(count := 8) -> BulletVolleyData2D:
	var d := H.make_volley_data(1, 300.0, 30.0)
	var sparks := LookParticles2D.new()
	sparks.count = count
	sparks.life_sec = 1.0
	d.look = BulletLook2D.new()
	d.look.layers = [sparks]
	return d


func _quads(mesh: ArrayMesh) -> int:
	return mesh.surface_get_array_len(0) / 4


func test_detail_is_checked_and_in_the_looks_group() -> void:
	assert_true(factory.has_method("set_look_detail"))
	assert_true(factory.has_method("get_look_detail"))
	assert_eq(factory.get("look_detail"), 1.0)
	var group := ""
	for p in factory.get_property_list():
		if p.usage & PROPERTY_USAGE_GROUP:
			group = p.name
		if p.name == "look_detail":
			assert_eq(group, "Looks")
			assert_eq(p.hint, PROPERTY_HINT_RANGE)
			assert_eq(p.hint_string, "0,1,0.01")
	if not factory.has_method("set_look_detail"):
		return
	factory.set("look_detail", 0.25)
	for value in [NAN, INF, -INF, -0.001, 1.001]:
		factory.set("look_detail", value)
		expect_error_sequence(["BulletFactory2D: look_detail must be finite and between 0 and 1, keeping the old value."])
		assert_eq(factory.get("look_detail"), 0.25)


func test_live_detail_preserves_the_original_slots_body_tail_and_path() -> void:
	var d := _data()
	var moons := LookSatellites2D.new()
	moons.count = 5
	var tail := LookTail2D.new()
	tail.pieces = 6
	d.look.layers = [d.look.layers[0], moons, LookBody2D.new(), tail]
	var v := factory.spawn_volley(d)
	step_factory(20)
	var mesh := v.multimesh.mesh as ArrayMesh
	var all := mesh.surface_get_arrays(0)
	var path := v.debug_get_look_path_place(0, 0.2)
	var buffer := v.multimesh.buffer
	var mat := v.material as ShaderMaterial
	var kinds: PackedInt32Array = mat.get_shader_parameter("bb_what")
	assert_eq(_quads(mesh), 20)
	factory.set("look_detail", 0.5)
	assert_eq(_quads(mesh), 14, "four particles, three satellites, body and six tail pieces")
	var uv: PackedVector2Array = mesh.surface_get_arrays(0)[Mesh.ARRAY_TEX_UV]
	var slots := []
	for i in range(0, 16, 4):
		slots.append(int(uv[i].y / 2))
	assert_eq(slots, [1, 3, 5, 7], "even spacing, including the first particle to appear")
	assert_eq(mat.get_shader_parameter("bb_what"), kinds)
	assert_eq(v.multimesh.buffer, buffer)
	assert_eq(v.debug_get_look_path_place(0, 0.2), path)
	factory.set("look_detail", 0.0)
	assert_eq(_quads(mesh), 9)
	factory.set("look_detail", 1.0)
	assert_eq(mesh.surface_get_arrays(0), all)
	assert_eq(v.debug_check_invariants(), "")


func test_one_layer_stays_visible_and_shared_resources_are_untouched() -> void:
	var d := _data()
	var other: BulletFactory2D = add(BulletFactory2D.new())
	factory.set("look_detail", 0.0)
	assert_true(factory.warm_up(d))
	assert_gt(factory.debug_get_warm_up_draws(), 0)
	var before := factory.debug_get_look_stats()
	var small := factory.spawn_volley(d)
	var full := other.spawn_volley(d)
	assert_eq(factory.debug_get_look_stats().looks, before.looks)
	assert_eq(factory.debug_get_look_stats().shaders, before.shaders)
	assert_eq(_quads(small.multimesh.mesh), 1)
	assert_eq(_quads(full.multimesh.mesh), 8)
	assert_eq(d.look.layers[0].count, 8)
	small.clear_all_bullets()
	assert_true(small.is_pooled())
	factory.set("look_detail", 0.25)
	assert_same(factory.spawn_volley(d), small)
	assert_eq(_quads(small.multimesh.mesh), 2)
	d.look.layers[0].count = 12
	step_factory(2)
	assert_eq(_quads(small.multimesh.mesh), 3)


func test_ghosts_and_both_kinds_of_burst_follow_the_same_change() -> void:
	var d := _data()
	var burst := LookBurst2D.new()
	burst.layers = d.look.layers
	burst.triggers = 1 << EffectLayerData2D.EFFECT_ON_SPAWN
	d.look.bursts = [burst]
	d.look.afterglow = true
	factory.set("look_detail", 0.5)
	var v := factory.spawn_volley(d)
	assert_true(factory.play_burst(burst, Vector2.ZERO))
	step_factory(5)
	v.clear_all_bullets()
	step_factory(1)
	var rows: Array = factory.debug_get_look_stats().drawn
	assert_eq(rows.size(), 3)
	for row in rows:
		assert_eq(_quads(row.multimesh.mesh), 4)
	factory.set("look_detail", 0.0)
	for row in rows:
		assert_eq(_quads(row.multimesh.mesh), 1)


func test_y_sorted_rows_keep_the_same_live_mesh() -> void:
	factory.y_sort_enabled = true
	factory.y_sort_bullets = true
	var v := factory.spawn_volley(_data())
	step_factory(1)
	var mesh := v.multimesh.mesh
	assert_eq(factory.debug_get_y_sort_rows()[0].mesh, mesh.get_rid())
	factory.set("look_detail", 0.25)
	assert_eq(factory.debug_get_y_sort_rows()[0].mesh, mesh.get_rid())
	assert_eq(_quads(mesh), 2)


func test_detail_leaves_hits_signals_and_gameplay_randomness_alone(detail: float = use_parameters([0.0, 0.25, 1.0])) -> void:
	var d := _data()
	d.monitorable = true
	make_wall(Vector2(60, 0), Vector2(20, 400), 8)
	var hits := []
	var shots := []
	factory.body_entered.connect(func(_wall, _v, index): hits.append(index))
	factory.volley_spawned.connect(func(_v, _spawner): shots.append(1))
	factory.spawn_volley(d)
	seed(452)
	var expected := randi()
	seed(452)
	factory.set("look_detail", detail)
	assert_eq(randi(), expected)
	await physics(20)
	assert_eq(shots, [1])
	assert_eq(hits, [0])


func test_detail_keeps_a_custom_body_and_does_not_emit_mesh_changes() -> void:
	var d := _data()
	var body := LookBody2D.new()
	body.mesh = QuadMesh.new()
	d.look.layers = [body, d.look.layers[0]]
	var mesh := factory.spawn_volley(d).multimesh.mesh as ArrayMesh
	var before := mesh.surface_get_arrays(0)
	var calls := []
	mesh.changed.connect(func(): calls.append(1))
	factory.set("look_detail", 0.0)
	var after := mesh.surface_get_arrays(0)
	var body_size: int = before[Mesh.ARRAY_VERTEX].size() - 8 * 4
	assert_eq(after[Mesh.ARRAY_VERTEX].size(), body_size + 4)
	for field in [Mesh.ARRAY_VERTEX, Mesh.ARRAY_TEX_UV]:
		assert_eq(after[field].slice(0, body_size), before[field].slice(0, body_size))
	assert_false(mesh.is_blocking_signals())
	assert_eq(calls, [])


## [layer, quad] of every quad, as the shader reads them from its first corner.
func _slots(mesh: ArrayMesh) -> Array:
	var uv: PackedVector2Array = mesh.surface_get_arrays(0)[Mesh.ARRAY_TEX_UV]
	return range(0, uv.size(), 4).map(func(i: int) -> Array: return [int(uv[i].x / 2.0), int(uv[i].y / 2.0)])


## A developer's own shader code, texture sheet and uniform go on working with
## fewer quads: same shader, same numbers, and nobody rolls other dice.
func test_own_shader_code_and_sheets_keep_their_numbers(detail: float = use_parameters([0.5, 0.0])) -> void:
	var picture := ShaderInclude.new()
	picture.code = "uniform float edge = 0.8;\nvec4 look_picture(vec2 spot, float time, float seed, inout float heat) { heat = seed; return vec4(vec3(1.0), smoothstep(1.0, edge, length(spot))); }"
	var whole := ShaderInclude.new()
	whole.code = "uniform float power = 0.5;\nvec4 look_color(vec4 color, vec2 spot, float time, float seed) { return vec4(color.rgb * power, color.a); }\nvec2 look_move(vec2 spot, float time, float seed) { return spot * (1.0 + power * sin(time + seed)); }"
	var drawn := LookParticles2D.new()
	drawn.count = 8
	drawn.picture = LookLayer2D.PICTURE_OWN_SHADER
	drawn.shader = picture
	var sheet := LookParticles2D.new()
	sheet.count = 6
	sheet.texture = ImageTexture.create_from_image(Image.create_empty(32, 16, false, Image.FORMAT_RGBA8))
	sheet.texture_columns = 4
	sheet.texture_rows = 2
	var moons := LookSatellites2D.new()
	moons.count = 4
	moons.picture = LookLayer2D.PICTURE_OWN_SHADER
	moons.shader = picture
	var d := _data()
	d.look.layers = [drawn, sheet, moons]
	d.look.shader = whole
	d.look.shader_parameters = {"power": 0.25}
	var v := factory.spawn_volley(d)
	step_factory(10)
	var mesh := v.multimesh.mesh as ArrayMesh
	var mat := v.material as ShaderMaterial
	var shader := mat.shader
	var names := shader.get_shader_uniform_list().map(func(u: Dictionary) -> String: return u.name)
	assert_has(names, "power", "it compiled with the code of the look")
	assert_gt(names.filter(func(n: String) -> bool: return n.contains("edge")).size(), 0, "and of its layers")
	var uniforms := {}
	for n: String in names:
		uniforms[n] = mat.get_shader_parameter(n)
	assert_eq(uniforms["power"], 0.25)
	var buffer := v.multimesh.buffer
	assert_eq(_quads(mesh), 18)
	factory.look_detail = detail
	var kept := [[0, 1], [0, 3], [0, 5], [0, 7], [1, 1], [1, 3], [1, 5], [2, 1], [2, 3]] if detail == 0.5 else [[0, 7], [1, 5], [2, 3]]
	assert_eq(_slots(mesh), kept, "the original numbers")
	assert_same(mat.shader, shader, "nothing to compile")
	for n: String in names:
		assert_eq(mat.get_shader_parameter(n), uniforms[n], n)
	assert_eq(v.multimesh.buffer, buffer, "the same clocks and seeds")
	assert_same((factory.spawn_volley(d).material as ShaderMaterial).shader, shader, "the next shot too")
	expect_no_errors()


## What is not built from the layers of a look is the game's own affair.
func test_an_own_material_and_attached_scenes_are_never_thinned() -> void:
	var d := H.make_volley_data(2, 0.0, 30.0)
	d.material = ShaderMaterial.new()
	d.material.shader = Shader.new()
	d.material.shader.code = "shader_type canvas_item;\nvoid fragment() { COLOR.r = 1.0; }"
	d.mesh = QuadMesh.new()
	d.shared_bullet_attachment = make_probe_scene()
	var v := factory.spawn_volley(d)
	var before := (v.multimesh.mesh as QuadMesh).get_mesh_arrays()
	var scene: Node = v.bullet_get_attachment(0)
	assert_not_null(scene)
	factory.look_detail = 0.0
	assert_same(v.multimesh.mesh, d.mesh)
	assert_eq((v.multimesh.mesh as QuadMesh).get_mesh_arrays(), before)
	assert_same(v.material, d.material)
	assert_same(v.bullet_get_attachment(0), scene)
	assert_eq(v.multimesh.visible_instance_count, -1)
	expect_no_errors()
