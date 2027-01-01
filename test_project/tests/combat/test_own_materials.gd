extends BlastTest
## Statuses and hit flashes on sprites that have a material of their own: a
## shader that calls bb_status() gets the numbers per canvas item, any other
## sprite a second picture on top; the material stays the game's, and nothing
## is left behind.

const INCLUDE := "res://addons/blastbullets2d/shaders/status_surface.gdshaderinc"
const HEAD := &"bb_status_head"

var _calling: Shader
var _deaf: Shader


func before_all() -> void:
	super()
	_calling = Shader.new()
	_calling.code = "shader_type canvas_item;\n#include \"%s\"\ninstance uniform float heat = 1.0;\nuniform float mine = 0.5;\nvoid fragment() {\n\tCOLOR.rgb *= mine * heat;\n\tCOLOR = bb_status(COLOR, UV);\n}\n" % INCLUDE
	_deaf = Shader.new()
	_deaf.code = "shader_type canvas_item;\nuniform float mine = 0.5;\nvoid fragment() { COLOR.rgb *= mine; }\n"


func after_all() -> void:
	super()
	_calling = null
	_deaf = null


func _material(shader: Shader) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = shader
	return m


func _sprite(material: Material = null, at := Vector2.ZERO) -> Sprite2D:
	var s := Sprite2D.new()
	s.texture = H.make_texture(32)
	s.position = at
	s.material = material
	return add(s) as Sprite2D


func _box(body: Node) -> BulletHurtbox2D:
	var h := BulletHurtbox2D.new()
	h.max_health = 100.0
	h.on_death = BulletHurtbox2D.DEATH_NOTHING
	body.add_child(h)
	return h


func _status(surface := BulletStatus2D.SURFACE_FIRE, title := &"burn") -> BulletStatus2D:
	var s := BulletStatus2D.new()
	s.status_name = title
	s.surface = surface
	s.duration_sec = 0.0
	s.grow_sec = 0.0
	s.fade_sec = 0.0
	return s


func _number(item: CanvasItem, named: StringName) -> Vector4:
	var value: Variant = RenderingServer.canvas_item_get_instance_shader_parameter(item.get_canvas_item(), named)
	return value if value is Vector4 else Vector4.ZERO


func _count(item: CanvasItem) -> int:
	return int(_number(item, HEAD).z)


func _ways(h: BulletHurtbox2D) -> Array:
	return h.debug_get_paint().map(func(one: Dictionary) -> String: return one.way)


func _pair(value: float) -> Vector2:
	var high := floorf(value / 4096.0)
	return Vector2(high, value - high * 4096.0) / 256.0


func test_the_shipped_include_is_the_code_of_the_plugin() -> void:
	assert_eq(FileAccess.get_file_as_string(INCLUDE), BulletStatus2D.debug_get_shader_include(), "run tools/update_shaders.py")
	var names := _calling.get_shader_uniform_list().map(func(u: Dictionary) -> String: return u.name)
	assert_true("bb_mid" in names and "mine" in names, "it compiles in a shader of the game: %s" % [names])


## Godot takes a uniform for every local of its name, above and below it: without an error in a
## headless run (tools/showcase/status_own_materials.gd compiles these names in a window).
func test_no_name_of_the_plugin_can_be_a_uniform_of_the_game() -> void:
	var declared := "\\b(?:float|u?int|bool|[iub]?vec[234]|mat[234]|sampler2D|Bb\\w+)\\s+(\\w+)"
	assert_eq(_open_names(BulletStatus2D.debug_get_shader_include(), declared), [], "the include")
	assert_eq(_open_names(BulletStatus2D.debug_get_shader_include(), "#define \\w+\\((\\w+)"), [], "its macros")
	var own := _status(BulletStatus2D.SURFACE_OWN_SHADER, &"own")
	own.surface_shader = ShaderInclude.new()
	own.surface_shader.code = "uniform float heat = 1.0;\nvec4 status_surface(vec4 color, vec2 spot, float time, float amount) { return color * heat; }"
	var body := _sprite()
	_box(body).add_status(own)
	await idle(2)
	var code: String = (body.material as ShaderMaterial).shader.code
	assert_string_contains(code, "uniform float heat")
	assert_eq(_open_names(code, declared), ["amount", "color", "heat", "spot", "status_surface", "time"], "only the names of the user's code")


func _open_names(code: String, pattern: String) -> Array:
	var found := {}
	code = RegEx.create_from_string("//[^\n]*").sub(code, "", true)
	for one in RegEx.create_from_string(pattern).search_all(code):
		var title := one.get_string(1)
		if not (title.to_lower().begins_with("bb_") or title in ["look_noise", "look_turned"]):
			found[title] = true
	var names := found.keys()
	names.sort()
	return names


func test_a_shader_that_calls_it_gets_the_numbers_of_its_own_sprite() -> void:
	var shared := _material(_calling)
	var burns := _sprite(shared)
	var other := _sprite(shared, Vector2(100, 0))
	var h := _box(burns)
	var bystander := _box(other)
	var fire := _status()
	fire.surface_color = Color(1.5, 0.25, 0.5, 0.5)
	fire.surface_strength = 0.5
	fire.surface_second_color = Color(0.125, 4.0, 20.0)
	fire.surface_glow = 2.0
	fire.surface_size = 24.0
	h.add_status(fire)
	await idle(3)
	assert_eq([_ways(h), _ways(bystander)], [["shader"], []])
	assert_eq([_count(burns), _count(other)], [1, 0], "enemies share their material")
	assert_same(burns.material, shared, "which stays")
	var a := _number(burns, &"bb_status_a0")
	assert_eq([_pair(a.x), _pair(a.y), _pair(a.z)], [Vector2(1.5, 0.25), Vector2(0.5, 0.25), Vector2(0.125, 4.0)], "colors and strength")
	assert_almost_eq(_pair(a.w), Vector2(15.996, 2.0), Vector2(0.01, 0.0), "too bright: as bright as it goes; the glow")
	var b := _number(burns, &"bb_status_b0")
	assert_eq([b.x, b.y], [BulletStatus2D.SURFACE_FIRE * 2 + 1.0, 24.0], "which one, all over, its size")
	var clock := b.z
	await idle(6)
	assert_almost_eq(_number(burns, &"bb_status_b0").z - clock, 0.1 * fire.surface_speed, 0.001, "its clock runs")
	h.clear_statuses()
	await idle(2)
	assert_eq([_count(burns), _number(burns, HEAD), _ways(h)], [0, Vector4.ZERO, []], "nothing is left")
	expect_warning_sequence([])


func test_the_include_rounds_colors_and_keeps_the_flash_fade() -> void:
	var plain := _sprite()
	var own := _sprite(_material(_calling))
	var curse := BulletStatus2D.create_preset(BulletStatus2D.PRESET_CURSED)
	for body: Sprite2D in [plain, own]:
		var h := _box(body)
		h.flash_sec = 1.0
		h.flash_color = Color(1, 0.9, 0.7, 0.7)
		h.take_damage(1.0)
		h.add_status(curse)
	await idle(3)
	var packed := _number(own, &"bb_status_a0")
	var color := curse.surface_color
	assert_almost_eq(_pair(packed.x), Vector2(color.r, color.g), Vector2.ONE / 512.0, "nearest of 256 steps per unit")
	var flash: Vector4 = (plain.material as ShaderMaterial).get_shader_parameter("bb_flash")
	assert_gt(flash.w, 0.0)
	assert_eq(_number(own, HEAD).w, flash.w, "the same fading opacity as the plain sprite")


func test_the_flash_of_a_hit_reaches_every_way() -> void:
	for shader: Shader in [null, _calling, _deaf]:
		var body := _sprite(null if shader == null else _material(shader))
		var h := _box(body)
		h.flash_color = Color(1, 0.5, 0.25, 0.75)
		h.flash_sec = 1.0
		h.take_damage(1.0)
		await idle(1)
		assert_eq(_ways(h), ["material" if shader == null else ("shader" if shader == _calling else "overlay")])
		if shader == _calling:
			var head := _number(body, HEAD)
			assert_eq([_pair(head.x), int(head.z)], [Vector2(1, 0.5), 0], "no status, only a flash")
			assert_gt(head.z, 0.0, "seen")
		h.make_invulnerable(0.0)
		await idle(62)
		assert_eq([_ways(h), _number(body, HEAD)], [[], Vector4.ZERO], "over")
	expect_warning_sequence([])


func test_the_newest_four_of_many_and_an_own_surface_as_a_tint() -> void:
	var body := _sprite(_material(_calling))
	var h := _box(body)
	var own := _status(BulletStatus2D.SURFACE_OWN_SHADER, &"own")
	own.surface_shader = ShaderInclude.new()
	own.surface_shader.code = "vec4 status_surface(vec4 color, vec2 spot, float time, float amount) { return color; }"
	for surface: int in [BulletStatus2D.SURFACE_FIRE, BulletStatus2D.SURFACE_ICE, BulletStatus2D.SURFACE_POISON, BulletStatus2D.SURFACE_STONE]:
		h.add_status(_status(surface, "s%d" % surface))
	h.add_status(own)
	await idle(2)
	assert_eq(_count(body), 4)
	var seen := [&"bb_status_b0", &"bb_status_b1", &"bb_status_b2", &"bb_status_b3"].map(func(n: StringName) -> int: return int(_number(body, n).x) / 2)
	assert_eq(seen, [BulletStatus2D.SURFACE_ICE, BulletStatus2D.SURFACE_POISON, BulletStatus2D.SURFACE_STONE, BulletStatus2D.SURFACE_TINT])


func test_a_second_picture_lies_exactly_over_any_other_sprite() -> void:
	var body := _sprite(_material(_deaf))
	body.hframes = 2
	body.vframes = 4
	body.frame = 3
	body.offset = Vector2(3, 5)
	body.flip_h = true
	var h := _box(body)
	h.add_status(_status())
	await idle(2)
	var paint: Dictionary = h.debug_get_paint()[0]
	assert_same(paint.picture, body)
	assert_eq([paint.way, paint.to, paint.from], ["overlay", Rect2(3 - 8, 5 - 4, -16, 8), Rect2(16, 8, 16, 8)], "frame, offset, mirrored")
	body.centered = false
	body.frame = 4
	body.region_enabled = true
	body.region_rect = Rect2(8, 8, 16, 16)
	await idle(1)
	paint = h.debug_get_paint()[0]
	assert_eq([paint.to, paint.from], [Rect2(3, 5, -8, 4), Rect2(8, 16, 8, 4)], "it follows")
	body.visible = false
	await idle(1)
	assert_false(h.debug_get_paint()[0].drawn, "nobody sees it")
	body.visible = true
	body.texture = null
	await idle(1)
	assert_false(h.debug_get_paint()[0].drawn, "no picture")
	h.clear_statuses()
	await idle(2)
	assert_eq(h.debug_get_paint(), [])
	expect_warning_sequence([])


func test_every_kind_of_picture() -> void:
	var animated := AnimatedSprite2D.new()
	animated.sprite_frames = H.make_sprite_frames()
	var mesh := MeshInstance2D.new()
	mesh.mesh = QuadMesh.new()
	var glows := CanvasItemMaterial.new()
	glows.blend_mode = CanvasItemMaterial.BLEND_MODE_ADD
	for picture: Node2D in [animated, mesh]:
		picture.material = glows
		add(picture)
		var h := _box(picture)
		h.add_status(_status())
		await idle(2)
		assert_eq([_ways(h), h.debug_get_paint()[0].drawn], [["overlay"], true], picture.get_class())
	var shape := Polygon2D.new()
	shape.name = "Shape"
	shape.polygon = PackedVector2Array([Vector2.ZERO, Vector2(10, 0), Vector2(0, 10)])
	shape.material = glows
	add(shape)
	var on_shape := _box(shape)
	on_shape.add_status(_status())
	await idle(5)
	expect_warning_sequence(["BulletStatus2D: Shape has a material of its own, so the surface of a status can't be painted over it (everything else about the status works). Its shader can paint it: include shaders/status_surface.gdshaderinc of the plugin and end fragment() with COLOR = bb_status(COLOR, UV)."])
	assert_eq([on_shape.debug_get_paint(), on_shape.debug_get_painted_count()], [[], 0])
	shape.material = _material(_calling)
	await idle(2)
	assert_eq([_ways(on_shape), _count(shape)], [["shader"], 1], "a shader that calls it paints anything")


## Sprites that draw with the material of their parent.
func test_borrowed_materials() -> void:
	for shader: Shader in [_calling, _deaf, null]:
		var root := Node2D.new()
		root.material = null if shader == null else _material(shader)
		add(root)
		var sprite := Sprite2D.new()
		sprite.texture = H.make_texture(16)
		sprite.use_parent_material = true
		root.add_child(sprite)
		var h := _box(root)
		h.add_status(_status())
		await idle(2)
		assert_eq(_ways(h), ["shader" if shader == _calling else "overlay"])
		assert_null(sprite.material)
	var parent := _sprite()
	var child := Sprite2D.new()
	child.texture = H.make_texture(16)
	child.use_parent_material = true
	parent.add_child(child)
	var both := _box(parent)
	both.add_status(_status())
	await idle(2)
	assert_eq(_ways(both), ["material"], "it wears what its parent wears")


func test_the_material_changes_while_it_burns() -> void:
	var body := _sprite()
	var h := _box(body)
	h.add_status(_status())
	await idle(2)
	var calling := _material(_calling)
	var deaf := _material(_deaf)
	for now: Array in [[calling, "shader"], [deaf, "overlay"], [null, "material"], [deaf, "overlay"], [calling, "shader"], [null, "material"], [calling, "shader"]]:
		body.material = now[0]
		await idle(2)
		assert_eq(_ways(h), [now[1]])
		assert_eq(_count(body), 1 if now[1] == "shader" else 0, "no numbers left for a shader that is not there")
		if now[0] != null:
			assert_same(body.material, now[0], "the game's material stays")
	h.clear_statuses()
	await idle(2)
	assert_same(body.material, calling)
	body.material = null
	h.add_status(_status())
	await idle(2)
	h.clear_statuses()
	await idle(2)
	assert_null(body.material, "bare again")


func test_two_on_one_body_the_newest_is_seen() -> void:
	for shader: Shader in [_calling, _deaf]:
		var body := _sprite(_material(shader))
		var first := _box(body)
		var second := _box(body)
		first.add_status(_status(BulletStatus2D.SURFACE_ICE, &"ice"))
		await idle(2)
		second.add_status(_status())
		await idle(2)
		assert_eq([_ways(first).size(), _ways(second).size()], [0, 1], "the newer one")
		if shader == _calling:
			assert_eq(int(_number(body, &"bb_status_b0").x) / 2, BulletStatus2D.SURFACE_FIRE)
		second.free()
		await idle(2)
		assert_eq(_ways(first).size(), 1, "the older one again")
		if shader == _calling:
			assert_eq(int(_number(body, &"bb_status_b0").x) / 2, BulletStatus2D.SURFACE_ICE)


## A copy of a burning sprite brings the paint along as if it was its own.
func test_a_copy_of_a_painted_enemy_can_be_painted_and_washed() -> void:
	var body := _sprite()
	var h := _box(body)
	h.add_status(_status())
	await idle(2)
	assert_not_null(body.material)
	var copy := body.duplicate() as Sprite2D
	body.free()
	add(copy)
	var its := copy.get_child(0) as BulletHurtbox2D
	its.add_status(_status(BulletStatus2D.SURFACE_ICE, &"ice"))
	await idle(2)
	assert_eq(_ways(its), ["material"])
	its.clear_statuses()
	await idle(2)
	assert_null(copy.material, "clean")
	expect_warning_sequence([])


## Whatever goes away while it is painted takes the paint along.
func test_whoever_leaves_leaves_nothing() -> void:
	for shader: Shader in [_calling, _deaf]:
		for what in 5:
			var body := _sprite(_material(shader))
			var h := _box(body)
			h.add_status(_status())
			await idle(2)
			match what:
				0: body.free()
				1: h.free()
				2:
					remove_child(body)
					assert_eq(h.debug_get_paint(), [], "out of the tree")
					add_child(body)
				3: h.kill()
				4: body.queue_free()
			await idle(3)
			RenderingServer.frame_pre_draw.emit()
			if is_instance_valid(body):
				assert_eq(_count(body), 1 if what == 2 and shader == _calling else 0, "%d" % what)
				body.queue_free()
	await idle(2)
	expect_warning_sequence([])


## The first use hands the shader its noise: Godot tells everybody who listens.
func test_a_listener_of_the_shader_may_free_the_enemy() -> void:
	var shader := Shader.new()
	shader.code = _calling.code.replace("mine", "yours")
	var body := _sprite(_material(shader))
	var h := _box(body)
	var heard := [0]
	shader.changed.connect(func() -> void:
		heard[0] += 1
		if is_instance_valid(body):
			body.free())
	h.add_status(_status())
	await idle(3)
	assert_eq([heard[0], is_instance_valid(body), is_instance_valid(h)], [1, false, false])


func test_statuses_given_to_any_node() -> void:
	var body := _sprite(_material(_calling))
	factory.give_status(body, _status())
	await idle(2)
	assert_eq(_count(body), 1)
	factory.clear_status(body)
	await idle(2)
	assert_eq(_count(body), 0)


func test_characters_wear_status_and_flash_on_their_own_picture() -> void:
	for character: BulletCharacter2D in [BulletActor2D.new(), BulletPlayer2D.new()]:
		var parent := _sprite()
		var frames := SpriteFrames.new()
		frames.add_frame(&"default", H.make_texture(32))
		character.sprite_frames = frames
		character.max_health = 100
		character.flash_sec = 1.0
		character.add_child(BulletHealthBar.new())
		var gun := BulletSpawner2D.new()
		gun.spawn_data = H.make_volley_data(1)
		gun.position = Vector2(500, 500)
		character.add_child(gun)
		parent.add_child(character)
		character.add_status(_status())
		await idle(1)
		assert_eq(_ways(character), ["material"])
		assert_null(parent.material)
		assert_not_null(character.material)
		character.clear_statuses()
		await idle(1)
		assert_null(character.material)
		var custom := _material(_deaf)
		character.material = custom
		character.take_damage(1)
		await idle(1)
		assert_eq(_ways(character), ["overlay"])
		assert_same(character.material, custom)
		character.material = _material(_calling)
		character.add_status(_status())
		await idle(1)
		assert_eq(_count(character), 1)
		var second := _box(character)
		second.add_status(_status(BulletStatus2D.SURFACE_ICE))
		await idle(1)
		assert_eq([_ways(character), _ways(second)], [[], ["shader"]])
		second.clear_statuses()
		await idle(1)
		assert_eq(_ways(character), ["shader"])
		assert_null(parent.material)


func test_no_shader_of_ours_rolls_dice_with_a_sine() -> void:
	# The last bits of sin() are each driver's own: another picture on every
	# graphics card (tools/renderer_check.py check).
	var codes := {"statuses": FileAccess.get_file_as_string("res://addons/blastbullets2d/shaders/status_surface.gdshaderinc")}
	for preset: int in [LaserBodyLook2D.PRESET_FREEZE_RAY, LaserBodyLook2D.PRESET_ACID, LaserBodyLook2D.PRESET_DATA_STREAM]:
		var data := LaserData2D.new()
		data.active_sec = 10.0
		data.body_look = LaserBodyLook2D.create_preset(preset as LaserBodyLook2D.Preset)
		var laser: LaserVolley2D = factory.spawn_laser(data, [Transform2D()] as Array[Transform2D])
		codes["beam %d" % preset] = (laser.debug_get_body_look().material as ShaderMaterial).shader.code
	for what: String in codes:
		var code: String = codes[what]
		assert_true("bb_dice(" in code, what + ": it rolls dice")
		assert_false("fract(sin(" in code or "43758" in code, what + ": never with a sine")


func test_a_flash_uses_only_flash_code_and_survives_a_live_surface() -> void:
	var body := _sprite()
	var h := _box(body)
	h.flash_sec = 2.0
	h.flash_color = Color.WHITE
	var status := _status(BulletStatus2D.SURFACE_NONE)
	h.add_status(status)
	h.take_damage(1)
	await idle(2)
	var paint := body.material as ShaderMaterial
	var small := paint.shader
	assert_false(small.code.contains("bb_surface("), "a flash needs no status surfaces")
	assert_false(small.code.contains("bb_noise"), "a flash samples no noise")
	assert_eq(_ways(h), ["material"])
	status.surface = BulletStatus2D.SURFACE_ICE
	await idle(1)
	assert_same(body.material, paint)
	assert_ne(paint.shader, small)
	assert_eq(paint.get_shader_parameter("bb_count"), 1)
	assert_gt(paint.get_shader_parameter("bb_flash").w, 0.9)
	status.surface_strength = 0.0
	await idle(1)
	assert_same(paint.shader, small, "an invisible status is no more expensive than none")
	assert_gt(paint.get_shader_parameter("bb_flash").w, 0.9)
	h.clear_statuses()
	await idle(1)
	assert_same(paint.shader, small)
	assert_eq(_ways(h), ["material"])
