extends "../tool_tree.gd"
## Statuses on sprites with a material of their own, in a window, once per renderer:
##   -- <out folder> <sprite path>
## own_materials-<renderer>.png: burning, frozen, flashing, clean (columns) on a plain sprite, one
## whose shader calls bb_status() and one whose shader does not (rows). Then every preset is measured
## against the plain sprite, with shaders that change nothing: a line per preset with the mean
## difference in steps of 255 (HDR 2D off / on), and WRONG where it is more than expected.

const CELL := 150
const INCLUDE := "#include \"res://addons/blastbullets2d/shaders/status_surface.gdshaderinc\"\n"
## Uniforms of a game may have any name: Godot takes them for locals of that name, wherever they stand.
const NAMES: Array[String] = ["flash", "heat", "glow", "edge", "keep", "color", "given", "region", "count", "first", "second", "what", "spot", "span", "size", "speed", "time", "seed", "light", "spread", "uv", "px", "p", "a", "b", "at", "base", "turn", "wave", "pulse", "rim", "tone", "shine", "noise", "strength", "amount", "weight", "alpha", "scale", "angle", "cell", "band", "beat", "roll", "painted", "state"]
const RIM := "\tfloat wave = sin(UV.y * 40.0 + TIME * 4.0) * 0.012;\n\tCOLOR = texture(TEXTURE, UV + vec2(wave, 0.0));\n\tCOLOR.rgb = mix(COLOR.rgb, vec3(0.2, 1.0, 0.9), 0.3 + 0.3 * step(0.8, fract(UV.y * 8.0 + TIME)));\n"

var _factory: BulletFactory2D
var _made: Array[Node] = []


func _initialize() -> void:
	_run.call_deferred()


func _shader(code: String) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = Shader.new()
	m.shader.code = "shader_type canvas_item;\n" + code
	return m


func _sprite(texture: Texture2D, at: Vector2, px: float, material: Material) -> BulletHurtbox2D:
	var s := Sprite2D.new()
	s.texture = texture
	s.position = at
	s.scale = Vector2.ONE * px / maxf(texture.get_width(), texture.get_height())
	s.material = material
	root.add_child(s)
	_made.append(s)
	var box := BulletHurtbox2D.new()
	box.max_health = 1000.0
	box.flash_sec = 1000.0
	s.add_child(box)
	return box


func _give(box: BulletHurtbox2D, preset: int) -> void:
	_factory.debug_seed_cosmetic_rng(7) # the same patches on each
	if preset == 0:
		box.flash_color = Color(1, 0.9, 0.7, 0.7)
		box.take_damage(1.0)
		return
	var s := BulletStatus2D.create_preset(preset as BulletStatus2D.Preset)
	s.grow_sec = 0.0
	s.duration_sec = 0.0
	s.damage_per_sec = 0.0
	s.bursts = []
	box.add_status(s)


func _picture() -> Image:
	for i in 3:
		await RenderingServer.frame_post_draw
	var img := root.get_texture().get_image()
	if root.use_hdr_2d and RenderingServer.get_current_rendering_method() != "gl_compatibility":
		img.linear_to_srgb()
	img.convert(Image.FORMAT_RGB8)
	return img


func _wash() -> void:
	for node in _made:
		node.free()
	_made.clear()


func _run() -> void:
	var out: String = OS.get_cmdline_user_args()[0]
	var method := RenderingServer.get_current_rendering_method()
	var picture: Texture2D = load(OS.get_cmdline_user_args()[1])
	root.mode = Window.MODE_WINDOWED
	root.size = Vector2i(CELL * 6, CELL * 4)
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	RenderingServer.set_default_clear_color(Color("5a6350"))
	_factory = BulletFactory2D.new()
	root.add_child(_factory)
	var calls := _shader(INCLUDE + "void fragment() {\n" + RIM + "\tCOLOR = bb_status(COLOR, UV);\n}\n")
	var deaf := _shader("void fragment() {\n" + RIM + "}\n")
	for row in 3:
		for column in 4:
			var box := _sprite(picture, Vector2(column + 0.5, row + 0.5) * CELL * Vector2(1.5, 1.33), CELL * 1.2, [null, calls, deaf][row])
			if column < 3:
				_give(box, [BulletStatus2D.PRESET_BURNING, BulletStatus2D.PRESET_FROZEN, 0][column])
	for i in 30:
		await physics_frame
	var seen := await _picture()
	seen.save_png("%s/own_materials-%s.png" % [out, method])
	_wash()

	var taken := ""
	var used := "0.0"
	for i in NAMES.size(): # (instance uniforms: only 7 are left beside those of the include)
		taken += "%suniform float %s = 0.9;\n" % ["instance " if i < 7 else "", NAMES[i]]
		used += " + " + NAMES[i]
	var same := _shader(taken + INCLUDE + "void fragment() { COLOR = bb_status(COLOR, UV); COLOR.a += min(%s, 0.0); }\n" % used)
	var same_deaf := _shader("void fragment() { COLOR = COLOR; }\n")
	var wrong := 0
	for preset in 19:
		var line := ""
		for hdr: bool in [false, true]:
			root.use_hdr_2d = hdr
			for column in 3:
				_give(_sprite(picture, Vector2(column + 0.5, 0.5) * CELL, CELL * 0.9, [null, same, same_deaf][column]), preset)
			for i in 6:
				await physics_frame
			paused = true
			var img := await _picture()
			paused = false
			_wash()
			for column in [1, 2]:
				var sum := 0.0
				for y in CELL:
					for x in CELL:
						var a := img.get_pixel(x, y)
						var b := img.get_pixel(x + CELL * column, y)
						sum += absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b)
				var mean := sum / (3.0 * CELL * CELL) * 255.0
				# Nothing on top can make what is below transparent (Ghost, Acid, Dissolve), and
				# Glitch reads the picture beside the spot, which a function can't.
				var title := BulletStatus2D.get_preset_names()[preset]
				# (HDR 2D in Compatibility keeps glow brighter than white, on top it ends there.)
				var limit := 0.5 if column == 1 else 1.3
				if preset > 0 and BulletStatus2D.create_preset(preset as BulletStatus2D.Preset).surface in [BulletStatus2D.SURFACE_GHOST, BulletStatus2D.SURFACE_ACID, BulletStatus2D.SURFACE_DISSOLVE, BulletStatus2D.SURFACE_GLITCH]:
					limit = 255.0
				var bad := mean > limit
				wrong += int(bad)
				line += " %s %.2f%s" % ["shader" if column == 1 else "on top", mean, " WRONG" if bad else ""]
				if column == 2 and not hdr:
					line = "%-12s SDR%s | HDR" % [title if preset > 0 else "(flash)", line]
		print(method, " ", line)
	print(method, " wrong: ", wrong)
	quit(mini(wrong, 1))
