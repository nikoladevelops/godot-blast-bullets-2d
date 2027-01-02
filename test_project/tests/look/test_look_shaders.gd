extends BlastTest
## Every shader a look can ask for compiles, and code of the user's own goes into
## it safely: BulletLook2D.shader (look_color, look_move), LookLayer2D.shader
## (look_picture) and shader_parameters. Whatever is wrong with that code costs
## one error, never the picture of the bullets. Godot compiles shaders headless
## too: one it can't read has no uniforms and prints its own error.

const DISC := """
vec4 look_picture(vec2 spot, float time, float seed, inout float heat) {
	heat = length(spot);
	return vec4(vec3(1.0), smoothstep(1.0, 0.8, heat));
}
"""
const COLOR_CODE := """
uniform float power = 0.5;
vec4 look_color(vec4 color, vec2 spot, float time, float seed) {
	return vec4(color.rgb * power, color.a);
}
"""
const HEADER := " \"vec4 look_picture(vec2 spot, float time, float seed, inout float heat)\""


func _code(text: String) -> ShaderInclude:
	var include := ShaderInclude.new()
	include.code = text
	return include


func _body(picture: LookLayer2D.Picture, shader: ShaderInclude = null) -> LookBody2D:
	var body := LookBody2D.new()
	body.picture = picture
	body.shader = shader
	return body


func _look(layers: Array[LookLayer2D], shader: ShaderInclude = null) -> BulletLook2D:
	var look := BulletLook2D.new()
	look.layers = layers
	look.shader = shader
	return look


func _fire(look: BulletLook2D, amount: int = 2) -> BulletVolley2D:
	var data: BulletVolleyData2D = H.make_volley_data(amount, 200.0, 30.0)
	data.look = look
	return factory.spawn_volley(data)


func _material(volley: BulletVolley2D) -> ShaderMaterial:
	return volley.material as ShaderMaterial


func _uniforms(volley: BulletVolley2D) -> Array[String]:
	var names: Array[String] = []
	for entry: Dictionary in _material(volley).shader.get_shader_uniform_list():
		names.append(String(entry.name))
	return names


## Kind, picture, quads and slot + 8 x dye of a layer, as the shader reads them.
func _what(volley: BulletVolley2D, layer: int) -> Array:
	var all: PackedInt32Array = _material(volley).get_shader_parameter("bb_what")
	return Array(all.slice(layer * 4, layer * 4 + 4))


func test_every_picture_compiles_in_every_layer() -> void:
	var names := ClassDB.class_get_enum_constants("LookLayer2D", "Picture")
	assert_eq(names.size(), LookLayer2D.PICTURE_OWN_SHADER + 1, "one constant each, no gaps")
	var problems: Array[String] = []
	for name in names:
		var picture := ClassDB.class_get_integer_constant("LookLayer2D", name) as LookLayer2D.Picture
		var layers: Array[LookLayer2D] = [LookBody2D.new(), LookParticles2D.new(), LookSatellites2D.new()]
		for layer in layers:
			layer.set(&"picture", picture)
			layer.shader = _code(DISC)
			layer.set(&"texture", H.make_texture() if picture == LookLayer2D.PICTURE_OWN_TEXTURE else null)
		var look := _look(layers)
		var burst := LookBurst2D.new()
		burst.triggers = 1 << EffectLayerData2D.EFFECT_ON_SPAWN
		burst.layers = layers
		look.bursts = [burst]
		var volley := _fire(look)
		if _uniforms(volley).is_empty():
			problems.append(name)
		volley.clear_all_bullets()
	assert_eq(problems, [] as Array[String], "every one compiles")
	expect_no_errors()


func test_own_pictures_stand_in_flight_and_in_bursts() -> void:
	var disc := _code(DISC)
	var tail := LookTail2D.new()
	tail.shader = _code(DISC.replace("0.8", "0.5"))
	var look := _look([_body(LookLayer2D.PICTURE_OWN_SHADER, disc), tail, _body(LookLayer2D.PICTURE_OWN_SHADER, disc), _body(LookLayer2D.PICTURE_GLOW)])
	var burst := LookBurst2D.new()
	burst.triggers = 1 << EffectLayerData2D.EFFECT_ON_SPAWN
	burst.layers = [_body(LookLayer2D.PICTURE_OWN_SHADER, disc)]
	look.bursts = [burst]
	var volley := _fire(look)
	assert_eq([_what(volley, 0)[1], _what(volley, 1)[1], _what(volley, 2)[1]], [200, 201, 200], "the same code is there once")
	assert_eq(_what(volley, 3)[1], LookLayer2D.PICTURE_GLOW, "a picture of the plugin's next to them")
	assert_does_not_have(_uniforms(volley), "", "it compiled")
	await idle(3)
	expect_no_errors()


func test_a_layer_without_its_code_draws_soft() -> void:
	var soft: int = _what(_fire(_look([_body(LookLayer2D.PICTURE_SOFT)])), 0)[1]
	assert_eq(_what(_fire(_look([_body(LookLayer2D.PICTURE_OWN_SHADER)])), 0)[1], soft, "no code yet")
	assert_eq(_what(_fire(_look([_body(LookLayer2D.PICTURE_OWN_TEXTURE)])), 0)[1], soft, "no texture yet")
	expect_no_errors()
	var other := _code("float something_else() { return 1.0; }")
	var volley := _fire(_look([_body(LookLayer2D.PICTURE_OWN_SHADER, other)]))
	expect_error_sequence(["BulletLook2D: a shader include has no function" + HEADER + ": the layer draws Soft."])
	assert_eq(_what(volley, 0)[1], soft, "drawn all the same")


func test_code_may_use_any_name() -> void:
	# Every name the plugin's own part declares, as a uniform of the user's.
	var probe := _fire(_look([_body(LookLayer2D.PICTURE_OWN_SHADER, _code(DISC)), LookTail2D.new(), LookParticles2D.new(), LookSatellites2D.new()], _code(COLOR_CODE)))
	var names := {}
	var finder := RegEx.create_from_string("bb_l_(\\w+)")
	for found in finder.search_all(_material(probe).shader.code):
		names[found.get_string(1)] = true
	assert_gt(names.size(), 30, "the plugin's part has names of its own")
	var text := ""
	var sum := "0.0"
	for name: String in names:
		if name in ["spot", "time", "seed", "heat", "color"]:
			continue # the parameters of the function itself
		text += "uniform float %s = 0.0;\n" % name
		sum += " + " + name
	text += DISC.replace("heat = length(spot)", "heat = length(spot) + " + sum)
	var volley := _fire(_look([_body(LookLayer2D.PICTURE_OWN_SHADER, _code(text)), LookTail2D.new(), LookParticles2D.new(), LookSatellites2D.new()]))
	assert_has(_uniforms(volley), "size", "it compiled with all of them")
	# Godot takes a uniform for every local of its name, also for one in a function above it.
	var above := _material(probe).shader.code
	above = RegEx.create_from_string("//[^\\n]*").sub(above.left(above.find("#define look_picture ")), "", true)
	var open := RegEx.create_from_string("\\b(?:float|int|bool|[iu]?vec[234]|BbPath)\\s+(?!bb_|BB_|look_)(\\w+)").search_all(above).map(func(m: RegExMatch) -> String: return m.get_string(1))
	assert_eq(open, [], "the part above the user's code")
	expect_no_errors()


func test_pieces_of_code_do_not_clash() -> void:
	var a := "#define TWICE(x) ((x) * 2.0)\nconst float EDGE = 0.8;\nstruct Wave { float high; };\nuniform float power = 1.0;\nfloat wobble(float x) { return sin(TWICE(x)) * power; } // one wobble() { }\n"
	a += "vec4 look_picture(vec2 spot, float time, float seed, inout float heat) { Wave w; w.high = wobble(time); return vec4(vec3(w.high), EDGE); }\n"
	var b := a.replace("* 2.0", "* 3.0").replace("0.8", "0.4").replace("sin(", "cos(")
	var whole := "#define TWICE 2.0\nuniform float power : hint_range(0.0, 1.0) = 1.0;\nfloat wobble(vec2 x) { return x.x * TWICE; }\nvec2 look_move(vec2 spot, float time, float seed) { return spot * wobble(spot) * power; }\n"
	var tail := LookTail2D.new()
	tail.shader = _code(b)
	var look := _look([_body(LookLayer2D.PICTURE_OWN_SHADER, _code(a)), tail], _code(whole))
	look.set_shader_parameter("power", 0.25)
	var volley := _fire(look)
	assert_eq(_uniforms(volley).count("power"), 1, "one uniform for all three")
	assert_eq(_material(volley).get_shader_parameter("power"), 0.25, "with its value")
	expect_no_errors()


## Code that Godot takes in a shader of its own, once and in two layers at once.
func test_code_may_be_written_in_every_way_godot_knows(text: String = use_parameters([
	"const vec2[2] SPOTS = { vec2(1.0), vec2(0.5) };|SPOTS[1].x",
	"float[2] pair(float v) { return { v, v }; }|pair(0.5)[0]",
	"uniform float[3] weights;\nuniform float[2] others;\nuniform float tail[2];|weights[1] + others[0] + tail[1]",
	"const float ONE = 1.0, TWO = min(2.0, 3.0), LIST[2] = { 1.0, 2.0 };|ONE * TWO * LIST[0]",
	"group_uniforms Mine.sub;\nuniform float mine = 0.5;\ngroup_uniforms;|mine",
	"#define\tHALF 0.5\n#define  SUM(a, b) ((a) + (b))|SUM(HALF, 0.1)",
	"float r(vec2 p) { return p.x; }\nvec3 rgb(vec3 v) { return v.rgb; }\nconst float x = 0.5;|r(spot) * rgb(c.rgb).r * spot.x * x",
	"struct P { float x; };\nfloat x(P p) { return p.x; }\nfloat of(float v) { P p; p.x = v; return x(p); }|of(0.5)",
])) -> void:
	var parts := text.split("|")
	var code := parts[0] + "\nvec4 look_picture(vec2 spot, float time, float seed, inout float heat) { vec4 c = vec4(1.0); c.r *= " + parts[1] + "; return c; }"
	var alone := Shader.new()
	alone.code = "shader_type canvas_item;\n" + code + "\nvoid fragment() { float h = 0.0; COLOR = look_picture(UV, 0.0, 0.0, h); }"
	alone.get_shader_uniform_list()
	expect_no_errors() # what Godot itself says
	var volley := _fire(_look([_body(LookLayer2D.PICTURE_OWN_SHADER, _code(code)), _body(LookLayer2D.PICTURE_OWN_SHADER, _code(code + "\n// another"))]))
	assert_eq([_what(volley, 0)[1], _what(volley, 1)[1]], [200, 201], "both are drawn")
	expect_no_errors()


## Files that the code includes belong to it: two pieces may take the same one,
## with and without a guard, through another file and by a path beside it.
func test_code_may_include_files() -> void:
	var folder := "user://look_includes/"
	DirAccess.make_dir_recursive_absolute(folder)
	var files := {
		"wave.gdshaderinc": "uniform float strength = 0.5;\nfloat wave(float v) { return sin(v) * strength; } // of all\n",
		"guarded.gdshaderinc": "#ifndef GUARDED\n#define GUARDED\n#include \"wave.gdshaderinc\"\nfloat waves(float v) { return wave(v) * 2.0; }\n#endif\n",
		"entry.gdshaderinc": "#include \"%sguarded.gdshaderinc\"\n" % folder + DISC.replace("0.8", "waves(0.8)"),
	}
	for title: String in files:
		var file := FileAccess.open(folder + title, FileAccess.WRITE)
		file.store_string(files[title])
		file.close()
	var twice := "#include \"%sguarded.gdshaderinc\"\n#include \"%sguarded.gdshaderinc\"\n" % [folder, folder]
	var tail := LookTail2D.new()
	tail.shader = _code("#include \"%swave.gdshaderinc\" // mine\n" % folder + DISC.replace("0.8", "wave(0.8)"))
	var volley := _fire(_look([
		_body(LookLayer2D.PICTURE_OWN_SHADER, load(folder + "entry.gdshaderinc")),
		_body(LookLayer2D.PICTURE_OWN_SHADER, _code(twice + DISC.replace("0.8", "waves(0.7)"))), tail,
	], _code("#include \"%swave.gdshaderinc\"\nvec2 look_move(vec2 spot, float time, float seed) { return spot * wave(time); }" % folder)))
	assert_eq([_what(volley, 0)[1], _what(volley, 1)[1], _what(volley, 2)[1]], [200, 201, 202], "all three are drawn")
	assert_eq(_uniforms(volley).count("strength"), 1, "one uniform for all")
	expect_no_errors()
	for title: String in files:
		DirAccess.remove_absolute(folder + title)
	DirAccess.remove_absolute(folder)


func test_broken_code_costs_one_error_and_not_the_picture() -> void:
	var broken := _code("vec4 look_color(vec4 color, vec2 spot, float time, float seed) { return nothing; }")
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_FROST_ORB)
	var plain := _uniforms(_fire(look))
	look.shader = broken
	var volley := _fire(look)
	var said := _plugin_errors()
	assert_eq(said, ["BulletLook2D: a shader include does not compile (Godot's own message is above): the look is drawn without it."] as Array[String], "one error of the plugin's")
	assert_eq(_uniforms(volley), plain, "drawn like without the code")
	var again := BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	again.shader = broken
	_fire(again)
	expect_no_errors()
	broken.code = COLOR_CODE
	await idle(1)
	assert_has(_uniforms(volley), "power", "repaired: the bullets in flight have it")
	expect_no_errors()


func test_a_broken_picture_leaves_the_others_alone() -> void:
	var bad := _code("vec4 look_picture(vec2 spot) { return vec4(1.0); }")
	var volley := _fire(_look([_body(LookLayer2D.PICTURE_OWN_SHADER, bad), _body(LookLayer2D.PICTURE_OWN_SHADER, _code(DISC))], _code(COLOR_CODE)))
	assert_eq(_plugin_errors(), ["BulletLook2D: a shader include does not compile (Godot's own message is above): the layer draws Soft."] as Array[String], "one error")
	assert_eq([_what(volley, 0)[1], _what(volley, 1)[1]], [100, 200], "Soft, and the working one")
	assert_has(_uniforms(volley), "power", "the look's code works too")


func test_code_without_a_function_is_named() -> void:
	_fire(_look([_body(LookLayer2D.PICTURE_GLOW)], _code("// vec4 look_color(vec4 color)\nfloat other() { return 1.0; }")))
	expect_error_sequence(["BulletLook2D: a shader include has neither \"vec4 look_color(vec4 color, vec2 spot, float time, float seed)\" nor \"vec2 look_move(vec2 spot, float time, float seed)\": the look is drawn without it."])


func test_parameters_reach_bullets_in_flight() -> void:
	var look := _look([_body(LookLayer2D.PICTURE_GLOW), LookTail2D.new()], _code(COLOR_CODE))
	var burst := LookBurst2D.new()
	burst.layers = [_body(LookLayer2D.PICTURE_GLOW)]
	look.bursts = [burst]
	look.shader_parameters = {"power": 0.75}
	var volley := _fire(look)
	assert_eq(_material(volley).get_shader_parameter("power"), 0.75, "from the first frame")
	var colors: Variant = _material(volley).get_shader_parameter("bb_colors")
	watch_signals(look)
	look.set_shader_parameter("power", 0.1)
	assert_signal_emit_count(look, "changed", 1, "an edit like any other")
	await idle(1)
	assert_eq(_material(volley).get_shader_parameter("power"), 0.1, "in flight")
	assert_same(_material(volley).get_shader_parameter("bb_colors"), colors, "nothing else was painted again")
	look.set_shader_parameter("power", null)
	await idle(1)
	assert_null(_material(volley).get_shader_parameter("power"), "back to the code's own value")
	assert_eq(look.shader_parameters, {}, "forgotten")
	expect_no_errors()


func test_parameters_refuse_what_no_uniform_can_be() -> void:
	var look := _look([_body(LookLayer2D.PICTURE_GLOW)], _code(COLOR_CODE))
	look.set_shader_parameter("power", 0.5)
	var gone := Node.new()
	gone.free()
	look.set_shader_parameter("bb_layer", 1.0)
	look.set_shader_parameter("not a name", 1.0)
	look.set_shader_parameter("power", RefCounted.new())
	look.set_shader_parameter("power", gone)
	look.shader_parameters = {"power": 1.0, 5: 1.0}
	var tail := ", keeping the old value."
	expect_error_sequence([
		"BulletLook2D: shader_parameters can't set \"bb_layer\" (a parameter is named like a uniform of your shader code, never \"bb_...\")" + tail,
		"BulletLook2D: shader_parameters can't set \"not a name\" (a parameter is named like a uniform of your shader code, never \"bb_...\")" + tail,
		"BulletLook2D: shader_parameters can't set \"power\" (the only objects a shader takes are textures)" + tail,
		"BulletLook2D: shader_parameters can't set \"power\" (the only objects a shader takes are textures)" + tail,
		"BulletLook2D: shader_parameters can't set \"?\" (a parameter is named like a uniform of your shader code, never \"bb_...\")" + tail,
	])
	assert_eq(look.shader_parameters, {&"power": 0.5}, "kept")
	var texture := H.make_texture()
	look.set_shader_parameter("map", texture)
	assert_same(look.get_shader_parameter("map"), texture, "a texture is fine")
	var copy := look.shader_parameters
	copy.clear()
	assert_eq(look.shader_parameters.size(), 2, "what a script reads is its own")


func test_edited_code_is_not_kept() -> void:
	var code := _code(COLOR_CODE)
	var volley := _fire(_look([_body(LookLayer2D.PICTURE_GLOW)], code))
	await idle(1)
	var before: int = factory.debug_get_look_stats().shaders
	for i in 20:
		code.code = COLOR_CODE.replace("0.5", str(0.5 + i * 0.01))
		await idle(1)
	assert_lte(int(factory.debug_get_look_stats().shaders), before + 1, "old shaders go")
	assert_has(_uniforms(volley), "power", "the last one is worn")
	expect_no_errors()


func test_what_a_bullet_color_does_to_a_layer() -> void:
	var white := _body(LookLayer2D.PICTURE_SMOKE)
	var red := _body(LookLayer2D.PICTURE_SMOKE)
	red.gradient = _ramp([Color.WHITE, Color.RED])
	var kept := _body(LookLayer2D.PICTURE_SMOKE)
	kept.gradient = red.gradient
	kept.keep_colors = true
	var textured := _body(LookLayer2D.PICTURE_OWN_TEXTURE)
	textured.texture = H.make_texture()
	textured.gradient = red.gradient
	var volley := _fire(_look([white, red, kept, textured]))
	var dyes: Array[int] = []
	for i in 4:
		dyes.append(int(_what(volley, i)[3]) / 8)
	assert_eq(dyes, [1, 0, 2, 1] as Array[int], "tinted, recolored, untouched, tinted")


func test_saturation_bleaches_every_color() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_INFERNO)
	look.gradient = _ramp([Color.RED, Color.BLUE])
	look.gradient_mode = BulletLook2D.GRADIENT_FRONT_TO_BACK
	var volley := _fire(look)
	assert_gt(_richest(volley), 0.5, "fire")
	look.saturation = 0.0
	await idle(1)
	assert_almost_eq(_richest(volley), 0.0, 0.02, "gray")
	look.saturation = -1.0
	expect_error_sequence(["BulletLook2D: saturation must be a finite number >= 0 (0 = gray), keeping the old value."])


func _richest(volley: BulletVolley2D) -> float:
	var picture := (_material(volley).get_shader_parameter("bb_colors") as Texture2D).get_image()
	var best := 0.0
	for y in picture.get_height():
		for x in picture.get_width():
			var color := picture.get_pixel(x, y)
			best = maxf(best, maxf(color.r, maxf(color.g, color.b)) - minf(color.r, minf(color.g, color.b)))
	return best


func _ramp(colors: Array[Color]) -> Gradient:
	var gradient := Gradient.new()
	gradient.colors = PackedColorArray(colors)
	gradient.offsets = PackedFloat32Array([0.0, 1.0])
	return gradient


## Takes every error so far: Godot's own about the shader, and returns the plugin's.
func _plugin_errors() -> Array[String]:
	var own: Array[String] = []
	for error: Variant in get_errors():
		if not error.handled:
			error.handled = true
			if error.contains_text("BulletLook2D"):
				own.append(String(error.code))
	return own


## GLSL and SPIR-V leave open what smoothstep() gives when its first edge is not the smaller one, and atan() of a point
## in the middle: most drivers do what one hopes, a phone need not. Falling edges go through bb_smooth, angles through bb_angle.
func test_the_shader_asks_nothing_a_driver_may_answer_as_it_likes() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_MAGMA)
	var data := H.make_volley_data(1, 0.0, 5.0)
	data.look = look
	var code := _material(factory.spawn_volley(data)).shader.code
	assert_string_contains(code, "BB_P45", "the text holds every picture")
	var call := RegEx.create_from_string("\\bsmoothstep\\(((?:[^(),]|\\((?:[^()]|\\([^()]*\\))*\\))+),((?:[^(),]|\\((?:[^()]|\\([^()]*\\))*\\))+),")
	var seen := 0
	for found in call.search_all(code):
		var edges := PackedFloat64Array()
		for i in [1, 2]:
			var sum := Expression.new()
			# Typical numbers for the edges that are worked out.
			assert_eq(sum.parse(found.get_string(i).strip_edges(), ["r", "soft", "turn"]), OK, found.get_string())
			edges.append(sum.execute([0.8, 0.01, Vector4.ONE]))
		seen += 1
		assert_lt(edges[0], edges[1], found.get_string())
	assert_gt(seen, 5, "the calls are found")
	assert_false(code.contains("atan(p.y, p.x)"), "the middle of a picture has no angle")


## Godot translates every shader once, on phones and in browsers a good part of
## the loading time: looks whose code is the same share one. Pictures of the
## atlas have no code of their own, and the number of layers only sizes a list.
func test_looks_with_the_same_code_share_one_shader() -> void:
	var shader_of := func(picture: int, layers: int) -> RID:
		var look := BulletLook2D.new()
		var list: Array[LookLayer2D] = []
		for i in layers:
			var layer := LookBody2D.new()
			layer.picture = picture
			list.append(layer)
		look.layers = list
		var d := H.make_still_data(1)
		d.look = look
		var v := factory.spawn_volley(d)
		return ((v.material as ShaderMaterial).shader as Shader).get_rid()
	var soft: RID = shader_of.call(LookLayer2D.PICTURE_SOFT, 1)
	assert_eq(shader_of.call(LookLayer2D.PICTURE_RING, 1), soft, "another tile of the atlas")
	assert_eq(shader_of.call(LookLayer2D.PICTURE_RING, 8), soft, "more layers")
	assert_ne(shader_of.call(LookLayer2D.PICTURE_FIRE, 1), soft, "a picture with code")
	assert_ne(shader_of.call(LookLayer2D.PICTURE_RING, 9), soft, "a longer list")
	var seen := {}
	for preset in range(1, 60):
		var d := H.make_still_data(1)
		d.look = BulletLook2D.create_preset(preset)
		seen[((factory.spawn_volley(d).material as ShaderMaterial).shader as Shader).get_rid()] = true
	assert_lte(seen.size(), 42, "59 ready-made looks")
