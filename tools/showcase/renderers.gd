extends "../tool_tree.gd"
## Draws every feature that draws something, a page per group, and saves each page
## at a fixed frame. tools/renderer_check.py runs it once per renderer and compares.
##   godot --fixed-fps 60 --path test_project --script <absolute path of this> -- <out folder> <hdr 0|1> <mode> [page,page]
## Modes change the surroundings of every page: see _set_mode().
## Cells whose name starts with "godot" hold plain Godot nodes only: what differs there is Godot's.

const H = preload("res://tests/common/blast_test_helpers.gd")
const CELL := Vector2(160, 120)
const COLUMNS := 8
const SIZE := Vector2i(1280, 720)
const OWN_SHADER := "shader_type canvas_item;
instance uniform vec4 tint : source_color = vec4(1.0);
instance uniform float bands = 4.0;
void fragment() {
	vec4 c = texture(TEXTURE, UV);
	c.rgb = mix(c.rgb, tint.rgb, 0.5 * step(0.5, fract(UV.y * bands + TIME)));
	COLOR = c * COLOR;
}"

const EXACT := "float exact(vec2 cell) {
	uvec2 q = uvec2(ivec2(floor(cell * 8.0 + 0.5))) * uvec2(1597334673u, 3812015801u);
	return float(((q.x ^ q.y) * 1597334673u) >> 8u) / 16777216.0;
}
"
const UPRIGHT: Array[String] = ["bullet", "animated", "atlas frame", "tinted", "bullet colors", "turned", "mirrored", "stretched",
	"y-sorted", "y-sorted trail effect", "pickup", "own shader", "look", "look taken off", "attachment", "trail effect",
	"one-shot effect", "turned one-shot effect", "burst", "laser tiled", "laser tiled hard edges", "laser stretched", "laser atlas frame", "turned laser",
	"laser point look"]
const SOLID := Color(0.9, 0.3, 0.5)
const DICE := "shader_type canvas_item;
" + EXACT + "void fragment() {
	vec2 cell = floor(UV * 12.0) + 7.375;
	COLOR = vec4(vec3(%s), 1.0);
}"

var factory: BulletFactory2D
var world: Node2D
var mode := "plain"
var orb: Texture2D
var soft: Texture2D
var cells := {} # page -> names
var _cell := 0


func _initialize() -> void:
	_run.call_deferred()


func _run() -> void:
	var args := arguments()
	mode = args[2]
	if not OS.has_feature("mobile"): # a window would leave room for the bars of the system
		root.mode = Window.MODE_WINDOWED
	root.size = SIZE
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	RenderingServer.set_default_clear_color(Color("202738"))
	root.use_hdr_2d = args[1] == "1"
	orb = _paint(false)
	soft = _paint(true)
	_set_mode()
	for i in 60: # the window manager may answer late, or with another size
		await process_frame
		if root.size == SIZE and i >= 10:
			break
		root.size = SIZE
	var pages := {
		"empty": [func() -> void: pass, 20],
		"basics": [_basics, 40], "looks": [_looks.bind(1), 60], "looks2": [_looks.bind(41), 60],
		"old_looks": [_old_looks, 20], "gone": [_gone, 34], "status_bullets": [_status_bullets, 30],
		"status_sprites": [_status_sprites, 30], "old_status": [_old_status, 20], "colors": [_colors, 20], "colors_switched": [_colors, 26], "dice": [_dice, 30],
		"aged_10": [_aged.bind(10.0), 4], "aged_10_later": [_aged.bind(10.0), 7],
		"aged_600": [_aged.bind(600.0), 4], "aged_600_later": [_aged.bind(600.0), 7],
		"aged_3600": [_aged.bind(3600.0), 4], "aged_3600_later": [_aged.bind(3600.0), 7],
		"aged_2047": [_aged.bind(2047.75), 13], "aged_2047_later": [_aged.bind(2047.75), 16],
		"aged_4095": [_aged.bind(4095.75), 13], "aged_4095_later": [_aged.bind(4095.75), 16],
		"beams": [_beams, 40], "lasers": [_lasers, 40],
		"upright": [_upright.bind(UPRIGHT.slice(0, 24)), 6], "upright2": [_upright.bind(UPRIGHT.slice(24)), 6], "explosions": [_explosions, 12], "misc": [_misc, 40],
	}
	for page: String in pages:
		if args.size() > 3 and page not in args[3].split(","):
			continue
		_open()
		var made: int = pages[page][1]
		await (pages[page][0] as Callable).call()
		cells[page] = _names
		for i in made:
			await process_frame
			if page == "colors_switched" and i == 12: # HDR 2D switched in the pause menu, bullets in the air
				paused = true
				root.use_hdr_2d = not root.use_hdr_2d
		await RenderingServer.frame_post_draw
		var image := root.get_texture().get_image()
		if root.use_hdr_2d and RenderingServer.get_current_rendering_method() != "gl_compatibility":
			image.linear_to_srgb()
		image.convert(Image.FORMAT_RGBA8)
		await save(args[0].path_join(page + ".png"), image.save_png_to_buffer())
		if paused:
			paused = false
			root.use_hdr_2d = args[1] == "1"
		world.queue_free()
		await process_frame
		await process_frame
	await save(args[0].path_join("cells.json"), JSON.stringify({
		"cells": cells, "method": RenderingServer.get_current_rendering_method(), "driver": RenderingServer.get_current_rendering_driver_name(),
		"device": RenderingServer.get_video_adapter_name(), "format": root.get_texture().get_image().get_format(), "hdr": root.use_hdr_2d,
	}).to_utf8_buffer())
	print("RENDERERS: saved ", cells.size(), " pages, ", root.size)
	quit()


func _set_mode() -> void:
	match mode:
		"msaa": root.msaa_2d = Viewport.MSAA_4X
		"see_through":
			root.transparent_bg = true
			root.transparent = true
		"snap":
			root.snap_2d_transforms_to_pixel = true
			root.snap_2d_vertices_to_pixel = true
		"between": Engine.physics_ticks_per_second = 23 # frames between two ticks


var _names: Array[String] = []


## A new world with a factory; every page starts from the same dice.
func _open() -> void:
	seed(1)
	_names = []
	_cell = 0
	world = Node2D.new()
	root.add_child(world)
	if mode != "see_through":
		for x in COLUMNS: # dark smoke shows on something bright only
			var stripe := Polygon2D.new()
			stripe.polygon = PackedVector2Array([Vector2(88, 0), Vector2(118, 0), Vector2(118, SIZE.y), Vector2(88, SIZE.y)])
			stripe.position.x = x * CELL.x
			stripe.color = Color(0.42, 0.5, 0.38)
			stripe.z_index = -50
			world.add_child(stripe)
	factory = BulletFactory2D.new()
	world.add_child(factory)
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON if mode == "between" else BulletFactory2D.INTERPOLATION_OFF
	factory.debug_seed_cosmetic_rng(123)
	if mode == "sorted":
		var sorted := Node2D.new()
		sorted.y_sort_enabled = true
		world.add_child(sorted)
		factory.y_sort_root = factory.get_path_to(sorted)
		factory.y_sort_bullets = true
	if mode in ["far", "near"]:
		var camera := Camera2D.new()
		world.add_child(camera)
		camera.position = Vector2(SIZE) / 2.0 if mode == "far" else Vector2(300, 180)
		camera.zoom = Vector2.ONE * (0.31 if mode == "far" else 2.1)
		camera.make_current()
	if mode == "lit":
		var dark := CanvasModulate.new()
		dark.color = Color(0.4, 0.45, 0.6)
		world.add_child(dark)
		for x in 3:
			var light := PointLight2D.new()
			light.texture = soft
			light.texture_scale = 7.0
			light.color = Color(1, 0.8, 0.5)
			light.energy = 1.2
			light.position = Vector2(220 + 420 * x, 330)
			world.add_child(light)


## The middle of the next cell.
func _next(title: String) -> Vector2:
	var at := CELL * (Vector2(_cell % COLUMNS, floorf(_cell / float(COLUMNS))) + Vector2(0.5, 0.5))
	_cell += 1
	_names.append(title)
	return at


func _paint(fades: bool) -> Texture2D:
	var picture := Image.create_empty(64, 64, false, Image.FORMAT_RGBA8)
	for y in 64:
		for x in 64:
			var p := (Vector2(x, y) - Vector2(31.5, 31.5)) / 31.5
			var c := Color("493674").lerp(Color("ac72ed"), clampf(0.7 - p.y * 0.55 - p.length() * 0.3, 0, 1))
			c = c.lerp(Color("edbdff"), smoothstep(0.8, 0.94, p.length()))
			c.a = 1.0 - smoothstep(0.95, 1.0, p.length())
			if fades:
				c = Color(1, 1, 1, clampf(1.0 - p.length(), 0, 1))
			picture.set_pixel(x, y, c)
	return ImageTexture.create_from_image(picture)


func _data(at: Vector2, picture: Texture2D, px := 44.0, speed := 0.0, turn := 0.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(1, speed, 600.0)
	d.transforms = [Transform2D(turn, at)]
	d.sprite_frames = _frames([picture])
	d.texture_size = Vector2(px, px)
	return d


func _frames(pictures: Array) -> SpriteFrames:
	var frames := SpriteFrames.new()
	frames.set_animation_speed(&"default", 7.0)
	for picture: Texture2D in pictures:
		frames.add_frame(&"default", picture)
	return frames


func _sprite(at: Vector2, picture: Texture2D, px := 44.0, turn := 0.0) -> Sprite2D:
	var s := Sprite2D.new()
	s.texture = picture
	s.scale = Vector2.ONE * px / picture.get_width()
	s.rotation = turn
	s.position = at
	world.add_child(s)
	return s


func _shader(code: String) -> ShaderMaterial:
	var m := ShaderMaterial.new()
	m.shader = Shader.new()
	m.shader.code = code
	return m


func _blend(how: CanvasItemMaterial.BlendMode) -> CanvasItemMaterial:
	var m := CanvasItemMaterial.new()
	m.blend_mode = how
	return m


## Bullets, each with the same thing made of plain nodes in the next cell.
func _basics() -> void:
	var kinds := ["opaque", "tiny", "turned", "half", "bright", "soft", "add", "multiply", "own_shader", "colors"]
	for kind: String in kinds:
		for plain: bool in [false, true]:
			var at := _next(("godot " if plain else "") + kind)
			var picture := soft if kind in ["soft", "add"] else orb
			var tint := Color.WHITE
			var px := 5.0 if kind == "tiny" else 64.0
			var turn := 0.6 if kind == "turned" else 0.0
			var material: Material = null
			match kind:
				"half": tint = Color(0.4, 1.0, 0.6, 0.5)
				"bright": tint = Color(2.0, 1.5, 0.8)
				"add":
					material = _blend(CanvasItemMaterial.BLEND_MODE_ADD)
					tint = Color(1.0, 0.4, 0.1)
				"multiply": material = _blend(CanvasItemMaterial.BLEND_MODE_MUL)
				"own_shader": material = _shader(OWN_SHADER)
				"colors": tint = Color(0.9, 0.3, 0.5, 0.8)
			if plain:
				var s := _sprite(at, picture, px, turn)
				s.self_modulate = tint
				s.material = material
				if kind == "own_shader":
					s.set_instance_shader_parameter("tint", Color(0.1, 0.9, 0.4))
					s.set_instance_shader_parameter("bands", 6.0)
				continue
			var d := _data(at, picture, px, 0.0, turn)
			d.material = material
			if kind == "own_shader":
				d.instance_shader_parameters = {"tint": Color(0.1, 0.9, 0.4), "bands": 6.0}
			if kind == "colors":
				d.use_bullet_colors = true
				d.bullet_colors = PackedColorArray([tint])
			else:
				d.self_modulate = tint
			factory.spawn_volley(d)
	# Many see-through layers over each other, what looks and explosions are made of.
	for kind: String in ["stack_mix", "stack_add", "multimesh_mix", "multimesh_add", "multimesh_half_floats"]:
		var at := _next("godot " + kind)
		if kind.begins_with("stack"):
			for i in 12:
				var s := _sprite(at + Vector2(10, 0).rotated(i * 0.52), soft, 70.0)
				s.self_modulate = Color(1.0, 0.45, 0.12, 0.5)
				s.material = _blend(CanvasItemMaterial.BLEND_MODE_ADD if kind.ends_with("add") else CanvasItemMaterial.BLEND_MODE_MIX)
			continue
		var many := MultiMesh.new()
		many.use_colors = true
		many.use_custom_data = true
		many.mesh = QuadMesh.new()
		(many.mesh as QuadMesh).size = Vector2(70, -70)
		many.instance_count = 12
		for i in 12:
			many.set_instance_transform_2d(i, Transform2D(0.0, Vector2(10, 0).rotated(i * 0.52)))
			many.set_instance_color(i, Color(1.0, 0.45, 0.12, 0.5))
			many.set_instance_custom_data(i, Color(2049.0 + i, 0.1 + i, 0.0, 0.0))
		var node := MultiMeshInstance2D.new()
		node.multimesh = many
		node.texture = soft
		node.position = at
		node.material = _blend(CanvasItemMaterial.BLEND_MODE_ADD if kind.ends_with("add") else CanvasItemMaterial.BLEND_MODE_MIX)
		if kind.ends_with("floats"): # odd whole numbers over 2048 do not fit into a half float
			node.material = _shader("shader_type canvas_item;\nvarying flat vec4 c;\nvoid vertex() { c = INSTANCE_CUSTOM; }\nvoid fragment() { COLOR = vec4(mod(c.x, 2.0), fract(c.y), 0.0, 1.0); }")
		world.add_child(node)
	# Brighter than white and see-through: an HDR viewport cuts it off after blending, another one before.
	for how: String in ["mix", "add"]:
		var bright := _sprite(_next("godot bright_half_" + how), orb, 64.0)
		bright.self_modulate = Color(2.0, 1.5, 1.2, 0.5)
		bright.material = _blend(CanvasItemMaterial.BLEND_MODE_ADD if how == "add" else CanvasItemMaterial.BLEND_MODE_MIX)
	# The same dice in a plain shader, once with the last bits of sin() and once without.
	for how: String in ["sin", "exact"]:
		var dice := _sprite(_next("godot dice_" + how), orb, 64.0)
		dice.material = _shader(DICE % ("fract(sin(dot(cell, vec2(12.9898, 78.233))) * 43758.5453)" if how == "sin" else "exact(cell)"))
	var clock := _sprite(_next("godot time"), orb, 64.0)
	clock.material = _shader("shader_type canvas_item;\nvoid fragment() { COLOR = vec4(fract(TIME), fract(TIME / 16.0), 0.5, 1.0); }")
	var line_at := _next("godot line")
	var line := Line2D.new()
	line.antialiased = true
	line.width = 6.0
	line.points = PackedVector2Array([line_at - Vector2(60, 30), line_at, line_at + Vector2(60, -20)])
	world.add_child(line)


func _looks(first: int) -> void:
	var names := BulletLook2D.get_preset_names()
	for k in range(first, mini(first + 40, names.size())):
		var d := _data(_next(names[k]) - Vector2(56, 0), orb, 26.0, 110.0)
		d.look = BulletLook2D.create_preset(k as BulletLook2D.Preset)
		factory.spawn_volley(d)


## Bullets that have flown for nearly the 32 s after which a look's clock starts over.
func _old_looks() -> void:
	var names := BulletLook2D.get_preset_names()
	for k in range(1, mini(41, names.size())):
		var d := _data(_next("old " + names[k]) + Vector2(20, 0), orb, 30.0)
		d.look = BulletLook2D.create_preset(k as BulletLook2D.Preset)
		factory.spawn_volley(d)
	for i in 31 * 60:
		factory.debug_advance_time(1.0 / 60.0)


## The bursts and the afterglow of bullets that ended a moment ago.
func _gone() -> void:
	var names := BulletLook2D.get_preset_names()
	for k in range(1, mini(41, names.size())):
		var d := _data(_next("gone " + names[k]) - Vector2(40, 0), orb, 26.0, 170.0)
		d.look = BulletLook2D.create_preset(k as BulletLook2D.Preset)
		d.max_life_time = 0.4
		factory.spawn_volley(d)


func _status(k: int) -> BulletStatus2D:
	var s := BulletStatus2D.create_preset(k as BulletStatus2D.Preset)
	s.grow_sec = 0.0
	s.duration_sec = 0.0
	s.damage_per_sec = 0.0
	return s


func _status_bullets() -> void:
	var names := BulletStatus2D.get_preset_names()
	for dressed: bool in [false, true]:
		for k in range(1, names.size()):
			var d := _data(_next(("look " if dressed else "bullet ") + names[k]) - Vector2(20 if dressed else 0, 0), orb, 56.0, 40.0 if dressed else 0.0)
			if dressed:
				d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_ARCANE_ORB)
			factory.spawn_volley(d).bullet_add_status(0, _status(k))


## One solid color, on its way to the screen through everything that can tint something.
## Nothing is see-through here, so every renderer has to show the same number.
func _colors() -> void:
	var image := Image.create_empty(8, 8, false, Image.FORMAT_RGBA8)
	image.fill(Color.WHITE)
	var white := ImageTexture.create_from_image(image)
	var plain := _sprite(_next("godot sprite modulate"), white, 60.0)
	plain.modulate = SOLID
	var many := MultiMesh.new()
	many.use_colors = true
	many.mesh = QuadMesh.new()
	(many.mesh as QuadMesh).size = Vector2(60, 60)
	many.instance_count = 1
	many.set_instance_transform_2d(0, Transform2D())
	many.set_instance_color(0, SOLID)
	var node := MultiMeshInstance2D.new()
	node.multimesh = many
	node.position = _next("godot multimesh instance color")
	world.add_child(node)
	var vertices := Polygon2D.new()
	vertices.polygon = PackedVector2Array([Vector2(-30, -30), Vector2(30, -30), Vector2(30, 30), Vector2(-30, 30)])
	vertices.vertex_colors = PackedColorArray([SOLID, SOLID, SOLID, SOLID])
	vertices.position = _next("godot polygon vertex colors")
	world.add_child(vertices)
	for kind: String in ["self_modulate", "bullet_colors", "modulate_ramp", "live modulate", "look own color", "look bullet color", "trail effect color"]:
		var d := _data(_next("bullet " + kind), white, 60.0)
		var one := Gradient.new()
		one.colors = PackedColorArray([SOLID, SOLID])
		match kind:
			"self_modulate": d.self_modulate = SOLID
			"bullet_colors", "look bullet color":
				d.use_bullet_colors = true
				d.bullet_colors = PackedColorArray([SOLID])
			"modulate_ramp": d.modulate_ramp = one
			"trail effect color":
				var layer := EffectLayerData2D.new()
				layer.sprite_frames = _frames([white])
				layer.scale = Vector2(7, 7)
				layer.self_modulate = SOLID
				d.effect_layers = [layer] as Array[EffectLayerData2D]
		if kind.begins_with("look"):
			d.look = BulletLook2D.new()
			var body := LookBody2D.new()
			body.picture = LookLayer2D.PICTURE_BULLET_TEXTURE
			body.gradient = one
			if kind == "look bullet color":
				body.gradient = Gradient.new()
				body.gradient.colors = PackedColorArray([Color.WHITE, Color.WHITE])
			d.look.layers = [body]
		var volley := factory.spawn_volley(d)
		if kind == "live modulate":
			volley.modulate = SOLID
	var layer := EffectLayerData2D.new()
	layer.sprite_frames = _frames([white])
	layer.sprite_frames.set_animation_speed(&"default", 0.5)
	layer.scale = Vector2(7, 7)
	factory.spawn_layer_effect(layer, Transform2D(0.0, _next("one-shot effect color")), 1.0, SOLID)
	for kind: String in ["modulate", "color ramp", "warning color"]:
		var l := _laser(100.0, 50.0)
		if kind == "modulate":
			l.modulate = SOLID
		elif kind == "color ramp":
			l.color_ramp = Gradient.new()
			l.color_ramp.colors = PackedColorArray([SOLID, SOLID])
		else:
			l.charge_sec = 600.0
			l.warning_width = 50.0
			l.warning_color = SOLID
		_shoot(l, _next("laser " + kind) - Vector2(50, 0), 0.0)
	var burst := LookBurst2D.new()
	var flash := LookBody2D.new()
	flash.picture = LookLayer2D.PICTURE_OWN_TEXTURE
	flash.texture = white
	flash.gradient = Gradient.new()
	flash.gradient.colors = PackedColorArray([Color.WHITE, Color.WHITE])
	burst.layers = [flash]
	burst.flash_sec = 20.0
	burst.flash_from = 1.0
	burst.flash_to = 1.0
	factory.play_burst(burst, _next("burst color"), 0.0, Vector2(60, 60), Vector2.ZERO, SOLID)
	for kind: String in ["over one", "see-through"]: # twins: a sprite's modulate against a bullet's color
		var tinted := Color(1.6, 0.4, 0.7) if kind == "over one" else Color(SOLID, 0.5)
		_sprite(_next("godot " + kind), white, 60.0).modulate = tinted
		var d := _data(_next(kind), white, 60.0)
		d.use_bullet_colors = true
		d.bullet_colors = PackedColorArray([tinted])
		factory.spawn_volley(d)
	for kind: String in ["trail ramp", "effect ramp"]:
		var fading := EffectLayerData2D.new()
		fading.sprite_frames = _frames([white])
		fading.sprite_frames.set_animation_speed(&"default", 0.5)
		fading.scale = Vector2(7, 7)
		fading.color_ramp = Gradient.new()
		fading.color_ramp.colors = PackedColorArray([SOLID, SOLID])
		if kind == "trail ramp":
			var d := _data(_next(kind), white, 40.0)
			d.effect_layers = [fading] as Array[EffectLayerData2D]
			factory.spawn_volley(d)
		else:
			factory.spawn_layer_effect(fading, Transform2D(0.0, _next(kind)), 1.0, Color.WHITE)
	var tint := BulletStatus2D.new()
	tint.surface = BulletStatus2D.SURFACE_TINT
	tint.surface_color = SOLID
	tint.grow_sec = 0.0
	tint.duration_sec = 0.0
	var box := BulletHurtbox2D.new()
	box.start_statuses = [tint]
	_sprite(_next("status tint on a sprite"), white, 60.0).add_child(box)


## Statuses painted by the shipped include.
func _dice() -> void:
	var paints := _shader("shader_type canvas_item;\n#include \"res://addons/blastbullets2d/shaders/status_surface.gdshaderinc\"\nvoid fragment() { COLOR = bb_status(COLOR, UV); }")
	for k: int in [BulletStatus2D.PRESET_SHOCKED, BulletStatus2D.PRESET_GLITCHED, BulletStatus2D.PRESET_CHILLED, BulletStatus2D.PRESET_MOLTEN]:
		var s := _sprite(_next("include " + BulletStatus2D.get_preset_names()[k]), orb, 70.0)
		s.material = paints
		var box := BulletHurtbox2D.new()
		box.start_statuses = [_status(k)]
		s.add_child(box)


## Every status after `sec` seconds on bullets (and, from 18 on, on sprites). Pictures some frames
## apart say whether it still moves, and whether it jumps where the clock starts over (4096 s).
func _aged(sec: float) -> void:
	var names := BulletStatus2D.get_preset_names()
	for k in range(1, names.size()):
		factory.spawn_volley(_lasting(_next("%d s bullet %s" % [sec, names[k]]))).bullet_add_status(0, _status(k))
	for k in range(1, names.size()):
		var box := BulletHurtbox2D.new()
		box.start_statuses = [_status(k)]
		_sprite(_next("%d s sprite %s" % [sec, names[k]]), orb, 60.0).add_child(box)
	await physics_frame # the hurtboxes are in the tree
	var left := sec
	while left > 0.0:
		factory.debug_advance_time(0.25)
		left -= 0.25


func _lasting(at: Vector2) -> BulletVolleyData2D:
	var d := _data(at, orb, 60.0)
	d.max_life_time = 60000.0
	return d


## Endless statuses after ten minutes, while their clock is a half float in Compatibility.
func _old_status() -> void:
	var names := BulletStatus2D.get_preset_names()
	for k in range(1, names.size()):
		var d := _data(_next("old bullet " + names[k]), orb, 56.0)
		d.max_life_time = 6000.0
		factory.spawn_volley(d).bullet_add_status(0, _status(k))
	for i in 600 * 4:
		factory.debug_advance_time(0.25)


func _status_sprites() -> void:
	var names := BulletStatus2D.get_preset_names()
	for k in range(1, names.size()):
		var box := BulletHurtbox2D.new()
		box.start_statuses = [_status(k)]
		_sprite(_next("sprite " + names[k]), orb, 70.0).add_child(box)
	var flash := BulletHurtbox2D.new()
	flash.flash_sec = 1000.0
	flash.max_health = 100.0
	flash.health_bar_enabled = true
	_sprite(_next("sprite flash and health bar"), orb, 70.0).add_child(flash)
	flash.take_damage(40.0)


func _laser(length := 120.0, width := 14.0) -> LaserData2D:
	var l := LaserData2D.new()
	l.length = length
	l.width = width
	l.charge_sec = 0.0
	l.grow_sec = 0.0
	l.active_sec = 600.0
	return l


func _shoot(l: LaserData2D, at: Vector2, turn := 0.12) -> void:
	factory.spawn_laser(l, [Transform2D(turn, at)] as Array[Transform2D])


func _beams() -> void:
	var names := LaserBodyLook2D.get_preset_names()
	for k in range(1, names.size()):
		var l := _laser()
		l.body_look = LaserBodyLook2D.create_preset(k as LaserBodyLook2D.Preset)
		_shoot(l, _next("beam " + names[k]) - Vector2(62, 0))


func _lasers() -> void:
	for kind: String in ["beam", "tinted", "warning", "faded end", "ramp", "tiled frames", "sprite looks", "bolt", "curvy", "own material"]:
		var at := _next("laser " + kind) - Vector2(62, 0)
		var l := _laser()
		match kind:
			"tinted": l.modulate = Color(0.3, 1.0, 0.6, 0.6)
			"warning":
				l.charge_sec = 600.0
				l.warning_width = 5.0
			"faded end": l.body_end_fade = 0.6
			"ramp":
				l.color_ramp = Gradient.new()
				l.color_ramp.colors = PackedColorArray([Color.RED, Color(0.1, 0.4, 1.0, 0.3)])
			"tiled frames":
				l.body_frames = _frames([orb, soft])
				l.body_mode = LaserData2D.BODY_TILE
				l.body_scroll_speed = 40.0
			"sprite looks":
				l.muzzle_look = LaserSpriteLook2D.new()
				l.muzzle_look.frames = _frames([orb])
				l.muzzle_look.scale = Vector2(0.5, 0.5)
				l.tip_look = l.muzzle_look
			"bolt", "curvy":
				l.type = LaserData2D.LASER_BOLT if kind == "bolt" else LaserData2D.LASER_CURVY
				l.length = 60.0
				l.speed = 170.0
				l.wave_amplitude = 16.0 if kind == "curvy" else 0.0
			"own material": l.body_material = _blend(CanvasItemMaterial.BLEND_MODE_ADD)
		_shoot(l, at)
	for shape in range(1, 7):
		var l := _laser()
		l.lightning = LaserLightning2D.create(LaserLightning2D.COLOR_BLUE, shape as LaserLightning2D.ShapePreset)
		_shoot(l, _next("lightning shape %d" % shape) - Vector2(62, 0))
	for style in 6:
		var l := _laser()
		l.lightning = LaserLightning2D.new()
		l.lightning.texture_style = style as LaserLightning2D.TextureStyle
		l.lightning.blend = LaserLightning2D.BLEND_MIX
		_shoot(l, _next("lightning texture %d, mix" % style) - Vector2(62, 0))
	var chain := LaserData2D.create_preset(LaserData2D.PRESET_CHAIN_LIGHTNING)
	chain.charge_sec = 0.0
	chain.active_sec = 600.0
	chain.collision_mask = 1 << 10
	chain.length = 60.0
	var from := _next("lightning chain") - Vector2(62, 0)
	for spot: Vector2 in [Vector2(45, 0), Vector2(80, 35), Vector2(110, -25)]:
		var target := Area2D.new()
		target.collision_layer = 1 << 10
		target.position = from + spot
		var shape := CollisionShape2D.new()
		shape.shape = H.make_circle_shape(6.0)
		target.add_child(shape)
		world.add_child(target)
	_shoot(chain, from, 0.0)


## A letter F, red above and blue below: nothing about it is symmetric.
func _letter() -> Texture2D:
	var picture := Image.create_empty(64, 64, false, Image.FORMAT_RGBA8)
	for part: Rect2i in [Rect2i(16, 8, 10, 48), Rect2i(16, 8, 34, 10), Rect2i(16, 28, 24, 10)]:
		picture.fill_rect(part, Color.WHITE)
	for y in 64:
		for x in 64:
			if picture.get_pixel(x, y).a > 0.0:
				picture.set_pixel(x, y, Color(1.0, 0.25, 0.2).lerp(Color(0.2, 0.4, 1.0), y / 63.0))
	return ImageTexture.create_from_image(picture)


## Everything that draws a picture of the user's, each beside a Sprite2D with the same picture and
## transform ("godot <kind>"): `renderer_check.py check` wants the same pixels.
func _upright(kinds: Array) -> void:
	var letter := _letter()
	var nothing := ImageTexture.create_from_image(Image.create_empty(4, 4, false, Image.FORMAT_RGBA8))
	var sheet := Image.create_empty(128, 64, false, Image.FORMAT_RGBA8)
	sheet.fill(Color.GREEN)
	sheet.blit_rect(letter.get_image(), Rect2i(0, 0, 64, 64), Vector2i(64, 0))
	var region := AtlasTexture.new()
	region.atlas = ImageTexture.create_from_image(sheet)
	region.region = Rect2(64, 0, 64, 64)
	var sorted := Node2D.new()
	sorted.y_sort_enabled = true
	world.add_child(sorted)
	var sorting := BulletFactory2D.new()
	world.add_child(sorting)
	sorting.y_sort_root = sorting.get_path_to(sorted)
	sorting.y_sort_bullets = true
	for kind: String in kinds:
		var at := _next(kind)
		var pose := Transform2D(0.0, at)
		var tint := Color.WHITE
		var material: Material = null
		match kind:
			"tinted", "bullet colors": tint = Color(0.4, 1.0, 0.6)
			"turned", "turned one-shot effect", "turned laser": pose = Transform2D(0.7, at)
			"mirrored": pose = Transform2D(0.4, Vector2(-1.0, 1.2), 0.0, at)
			"stretched": pose = Transform2D(0.0, Vector2(1.4, 0.7), 0.0, at)
			"own shader": material = _shader("shader_type canvas_item;\nvoid fragment() { COLOR = vec4(UV, 0.0, 1.0); }")
		var twin := _sprite(_next("godot " + kind), letter, 64.0)
		twin.transform = Transform2D(pose.x, pose.y, twin.position)
		twin.self_modulate = tint
		twin.material = material
		if kind.contains("laser"):
			var l := _laser(64.0, 64.0)
			l.body_frames = _frames([region if kind == "laser atlas frame" else letter])
			l.body_mode = LaserData2D.BODY_STRETCH if kind == "laser stretched" else LaserData2D.BODY_TILE
			l.antialiased = kind != "laser tiled hard edges"
			if kind == "laser point look":
				l.modulate = Color.WHITE
				l.body_width_scale = 0.0
				l.muzzle_look = LaserSpriteLook2D.new()
				l.muzzle_look.frames = _frames([letter])
			_shoot(l, at if kind == "laser point look" else pose * Vector2(-32, 0), pose.get_rotation())
			continue
		var layer := EffectLayerData2D.new()
		layer.sprite_frames = _frames([letter])
		layer.sprite_frames.set_animation_speed(&"default", 0.5)
		if kind.ends_with("one-shot effect"):
			factory.spawn_layer_effect(layer, pose, 1.0, Color.WHITE)
			continue
		if kind == "burst":
			var burst := LookBurst2D.new()
			var flash := LookBody2D.new()
			flash.picture = LookLayer2D.PICTURE_OWN_TEXTURE
			flash.texture = letter
			burst.layers = [flash]
			burst.flash_sec = 20.0
			burst.flash_from = 1.0
			burst.flash_to = 1.0
			factory.play_burst(burst, at, 0.0, Vector2(64, 64), Vector2.ZERO, Color.WHITE)
			continue
		if kind == "pickup":
			var pickup := BulletPickupData2D.new()
			pickup.texture = letter
			factory.spawn_pickups(pickup, [pose] as Array[Transform2D], null)
			continue
		var d := _data(at, letter, 64.0)
		d.transforms = [pose]
		d.material = material
		match kind:
			"animated": d.sprite_frames = _frames([letter, letter])
			"atlas frame": d.sprite_frames = _frames([region])
			"tinted": d.self_modulate = tint
			"bullet colors":
				d.use_bullet_colors = true
				d.bullet_colors = PackedColorArray([tint])
			"look", "look taken off":
				d.look = BulletLook2D.new()
				var body := LookBody2D.new()
				body.picture = LookLayer2D.PICTURE_BULLET_TEXTURE
				d.look.layers = [body]
			"trail effect", "y-sorted trail effect":
				d.sprite_frames = _frames([nothing])
				d.effect_layers = [layer] as Array[EffectLayerData2D]
			"attachment":
				d.sprite_frames = _frames([nothing])
				var rider := BulletAttachment2D.new()
				var picture := Sprite2D.new()
				picture.texture = letter
				rider.add_child(picture)
				picture.owner = rider
				d.shared_bullet_attachment = PackedScene.new()
				d.shared_bullet_attachment.pack(rider)
				rider.free()
		var volley := (sorting if kind.begins_with("y-sorted") else factory).spawn_volley(d)
		if kind == "look taken off":
			volley.set_look(null)


func _explosions() -> void:
	var names := BulletExplosion2D.get_preset_names()
	for k in range(1, names.size()):
		var e := BulletExplosion2D.create_preset(k as BulletExplosion2D.Preset)
		e.shake_px = 0.0
		factory.explode(e, _next("explosion " + names[k]), 0.0, 45.0 / maxf(e.radius, 1.0))


func _misc() -> void:
	var animated := _data(_next("animated frames"), orb)
	animated.sprite_frames = _frames([orb, soft, orb])
	factory.spawn_volley(animated)
	var twin := AnimatedSprite2D.new()
	twin.sprite_frames = animated.sprite_frames
	twin.position = _next("godot animated frames")
	twin.scale = Vector2.ONE * 44.0 / 64.0
	world.add_child(twin)
	twin.play()
	var quad := MultiMesh.new() # which way up Godot draws a QuadMesh in 2D
	quad.mesh = QuadMesh.new()
	(quad.mesh as QuadMesh).size = Vector2(64, 64)
	quad.instance_count = 1
	quad.set_instance_transform_2d(0, Transform2D())
	var quads := MultiMeshInstance2D.new()
	quads.multimesh = quad
	quads.texture = orb
	quads.position = _next("godot multimesh quad")
	factory.spawn_volley(_data(_next("bullet like that quad"), orb, 64.0))
	world.add_child(quads)
	var trailed := _data(_next("trail effect") - Vector2(50, 0), orb, 30.0, 130.0)
	var layer := EffectLayerData2D.new()
	layer.sprite_frames = _frames([soft])
	layer.self_modulate = Color(1.0, 0.5, 0.2, 0.7)
	layer.offset = Vector2(-26, 0)
	layer.z_index = -1
	trailed.effect_layers = [layer] as Array[EffectLayerData2D]
	factory.spawn_volley(trailed)
	var carrying := _data(_next("attachment"), orb, 60.0)
	var rider := BulletAttachment2D.new()
	var picture := Sprite2D.new()
	picture.texture = soft
	picture.scale = Vector2(0.6, 0.6)
	rider.add_child(picture)
	picture.owner = rider
	carrying.shared_bullet_attachment = PackedScene.new()
	carrying.shared_bullet_attachment.pack(rider)
	rider.free()
	factory.spawn_volley(carrying)
	var fading := _data(_next("fade in and scale in"), orb, 60.0)
	fading.fade_in_sec = 1.2
	fading.scale_in_sec = 1.2
	factory.spawn_volley(fading)
	var ramp := _data(_next("color over life"), orb, 60.0)
	ramp.modulate_ramp = Gradient.new()
	ramp.modulate_ramp.colors = PackedColorArray([Color.RED, Color(0.1, 0.4, 1.0, 0.4)])
	ramp.max_life_time = 1.3
	factory.spawn_volley(ramp)
	factory.spawn_layer_effect(layer, Transform2D(0.0, _next("one-shot effect")), 1.4, Color(0.6, 1, 1, 0.8))
	var meshed := _data(_next("own mesh"), orb, 60.0)
	meshed.mesh = PrismMesh.new()
	(meshed.mesh as PrismMesh).size = Vector3(50, 50, 1)
	factory.spawn_volley(meshed)
	var zone := BulletZone2D.new()
	zone.radius = 45.0
	zone.preview_during_runtime = true
	zone.position = _next("zone preview")
	world.add_child(zone)
	var boxed := _data(_next("debugger"), orb, 50.0)
	factory.spawn_volley(boxed)
	factory.is_debugger_enabled = true
