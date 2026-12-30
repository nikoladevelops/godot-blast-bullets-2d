extends "../tool_tree.gd"
## The Y-Sorting of BulletFactory2D against real pixels (the headless renderer
## draws nothing). Prints "Y-SORT PIXELS: OK" or what is wrong.
##   godot --path test_project --rendering-method forward_plus --script <absolute path of this> -- [out_dir]
## 1. A crowd: what the tests take for Godot's painting order (YSortProbe) is what
##    is on the screen, bullets and enemies overlapping at random heights.
## 2. Everything the plugin draws looks the same sorted and unsorted: bullets,
##    tints, looks, trails, effects, bursts, lasers, their looks, lightning; in an HDR
##    viewport and without, in a sorted node that is moved, turned and stretched.

const SIZE := Vector2i(1280, 720)

var factory: BulletFactory2D
var world: Node2D
var out_dir := ""
var wrong := 0


func _initialize() -> void:
	var args := OS.get_cmdline_user_args()
	out_dir = args[0] if not args.is_empty() else ""
	_run.call_deferred()


func _run() -> void:
	root.size = SIZE
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_DISABLED
	RenderingServer.set_default_clear_color(Color(0.1, 0.1, 0.1))
	for hdr: bool in [false, true]:
		root.use_hdr_2d = hdr
		for snap: bool in [false, true]:
			root.snap_2d_transforms_to_pixel = snap
			await _crowd(hdr, snap)
		root.snap_2d_transforms_to_pixel = false
		for place: Transform2D in [Transform2D(), Transform2D(0.4, Vector2(1.5, 0.7), 0.0, Vector2(200, -120))]:
			for what: String in ["same", "lightning", "beams"]:
				await _same(hdr, place, what)
	print("Y-SORT PIXELS: %s (%s)" % ["OK" if wrong == 0 else "%d WRONG" % wrong, RenderingServer.get_current_rendering_method()])
	quit()


func _new_world(place := Transform2D()) -> void:
	world = Node2D.new()
	world.y_sort_enabled = true
	world.transform = place
	root.add_child(world)
	factory = BulletFactory2D.new()
	root.add_child(factory)
	factory.y_sort_root = factory.get_path_to(world)


func _drop_world() -> void:
	factory.queue_free()
	world.queue_free()
	await _frames(3)


func _frames(n: int) -> void:
	for i in n:
		await physics_frame
	await process_frame


func _picture() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	var image := root.get_texture().get_image()
	if root.use_hdr_2d and RenderingServer.get_current_rendering_method() != "gl_compatibility":
		image.linear_to_srgb()
	image.convert(Image.FORMAT_RGBA8)
	return image


func _save(image: Image, name: String) -> void:
	if out_dir != "":
		image.save_png(out_dir.path_join(name + ".png"))


func _quad(size: float) -> Texture2D:
	var image := Image.create(4, 4, false, Image.FORMAT_RGBA8)
	image.fill(Color.WHITE)
	var texture := ImageTexture.create_from_image(image)
	texture.set_size_override(Vector2i(int(size), int(size)))
	return texture


func _data(spots: Array, size := 40.0) -> BulletVolleyData2D:
	var d := BulletVolleyData2D.new()
	d.transforms = spots
	d.texture = _quad(size)
	d.texture_size = Vector2(size, size)
	d.max_life_time = 600.0
	var speed := BulletSpeedData2D.new()
	speed.speed = 0.0
	d.shared_bullet_speed_data = speed
	return d


# ---- 1. The order ----


func _crowd(hdr: bool, snap: bool) -> void:
	_new_world(Transform2D(0.0, Vector2(3.3, 7.6)))
	factory.y_sort_step = 5.0
	factory.y_sort_bullets = true
	var rng := RandomNumberGenerator.new()
	rng.seed = 5
	var colors := {}
	var any := func() -> Vector2: return Vector2(rng.randf_range(40, 1200), rng.randf_range(40, 660))
	for wave in 6:
		var spots := []
		var tints := PackedColorArray()
		for i in 40:
			spots.append(Transform2D(0.0, any.call()))
			tints.append(Color(0.0, 0.2 + 0.02 * i, 0.4 + 0.1 * wave))
		var d := _data(spots)
		d.use_bullet_colors = true
		d.bullet_colors = tints
		factory.spawn_volley(d)
		for i in 40:
			var foe := Polygon2D.new()
			foe.polygon = PackedVector2Array([Vector2(-20, -20), Vector2(20, -20), Vector2(20, 20), Vector2(-20, 20)])
			foe.color = Color(0.5 + 0.08 * wave, 0.02 * i, 0.0)
			foe.position = any.call() if i % 4 else world.to_local((spots[i] as Transform2D).origin) # on top of a bullet
			world.add_child(foe)
			colors[foe] = foe.color
		await _frames(2)
	var image := await _picture()
	var painting := YSortProbe.new(factory, world).painted()
	var bad := 0
	var checked := 0
	for n in 4000:
		var at := Vector2(rng.randi_range(2, SIZE.x - 3), rng.randi_range(2, SIZE.y - 3)) + Vector2(0.5, 0.5)
		var top: Variant = null
		var clear := true
		for one: Dictionary in painting:
			var way: Vector2 = (at - one.at).abs()
			var reach := maxf(way.x, way.y)
			if reach < 18.5:
				top = one
			elif reach < 21.5:
				clear = false # an edge: rounding decides
		if not clear or top == null:
			continue
		checked += 1
		var want: Color = colors[top.who] if top.who != null else top.color
		if hdr and top.who == null and RenderingServer.get_current_rendering_method() != "gl_compatibility":
			want = want.linear_to_srgb() # the colors of a MultiMesh are taken as they are
		var got := image.get_pixelv(Vector2i(at))
		if absf(got.r - want.r) + absf(got.g - want.g) + absf(got.b - want.b) > 0.04:
			bad += 1
			if bad < 4:
				print("  at %s: %s on the screen, %s (%s) expected" % [at, got, want, top.who if top.who != null else "a bullet"])
	_save(image, "crowd_%s_%s" % [hdr, snap])
	print("crowd (hdr %s, snap %s): %d of %d spots wrong" % [hdr, snap, bad, checked])
	wrong += bad + (1 if checked < 500 else 0)
	await _drop_world()


# ---- 2. The look ----


func _frames_of(size: float) -> SpriteFrames:
	var frames := SpriteFrames.new()
	frames.add_frame(&"default", _quad(size))
	frames.set_animation_speed(&"default", 0.5)
	return frames


func _layer(trigger: int, z: int) -> EffectLayerData2D:
	var layer := EffectLayerData2D.new()
	layer.sprite_frames = _frames_of(30.0)
	layer.trigger = trigger
	layer.z_index = z
	layer.offset = Vector2(-26, 12)
	layer.self_modulate = Color(1.0, 0.5, 0.2, 0.7)
	return layer


func _everything() -> void:
	var spot := func(i: int, row: int) -> Transform2D: return Transform2D(0.3 * i, Vector2(80 + 110 * i, 70 + 110 * row))
	var spots := func(row: int, n: int) -> Array: return range(n).map(func(i: int) -> Transform2D: return spot.call(i, row))
	factory.spawn_volley(_data(spots.call(0, 3)))
	var tinted := factory.spawn_volley(_data([spot.call(3, 0), spot.call(4, 0)]))
	tinted.modulate = Color(0.2, 0.9, 0.5, 0.6)
	tinted.self_modulate = Color(1, 0.6, 1, 1)
	var colored := _data([spot.call(5, 0), spot.call(6, 0)])
	colored.use_bullet_colors = true
	colored.bullet_colors = PackedColorArray([Color(0.9, 0.1, 0.4), Color(0.3, 0.4, 1.0, 0.5)])
	factory.spawn_volley(colored).modulate = Color(1, 1, 0.5, 0.8)
	var trailed := _data([spot.call(7, 0), spot.call(8, 0)])
	trailed.effect_layers = [_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, -1)] as Array[EffectLayerData2D]
	var ice := BulletStatus2D.new()
	ice.surface = BulletStatus2D.SURFACE_ICE
	ice.grow_sec = 0
	ice.duration_sec = 0
	factory.spawn_volley(trailed).all_bullets_add_status(ice)
	var presets := [BulletLook2D.PRESET_FIREBALL, BulletLook2D.PRESET_FROST_ORB, BulletLook2D.PRESET_ICE_SHARD]
	for k in presets.size():
		var dressed := _data([spot.call(k * 2, 1), spot.call(k * 2 + 1, 1)], 34.0)
		(dressed.shared_bullet_speed_data as BulletSpeedData2D).speed = 60.0
		dressed.look = BulletLook2D.create_preset(presets[k])
		factory.spawn_volley(dressed).bullet_add_status(0, ice)
	factory.spawn_layer_effect(_layer(EffectLayerData2D.EFFECT_ON_CLEAR, 1), spot.call(7, 1), 1.5, Color(0.6, 1, 1, 0.8))
	var laser := LaserData2D.new()
	laser.length = 260.0
	laser.width = 14.0
	laser.charge_sec = 0.0
	laser.grow_sec = 0.0
	laser.active_sec = 600.0
	laser.modulate = Color(0.3, 1.0, 0.6, 0.8)
	factory.spawn_laser(laser, [Transform2D(1.1, Vector2(140, 360))])
	var warning := laser.duplicate() as LaserData2D
	warning.charge_sec = 600.0
	warning.warning_width = 5.0
	factory.spawn_laser(warning, [Transform2D(1.4, Vector2(820, 360))])
	await _frames(30)
	var ball := BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	factory.play_burst(ball.bursts[0], Vector2(1020, 480), 0.7)


func _lightning() -> void:
	for i in 3:
		var arc := LaserData2D.new()
		arc.length = 260.0
		arc.width = 14.0
		arc.charge_sec = 0.0
		arc.grow_sec = 0.0
		arc.active_sec = 600.0
		arc.lightning = LaserLightning2D.new()
		factory.spawn_laser(arc, [Transform2D(0.8 * i, Vector2(200 + 260 * i, 200))])


func _beams() -> void:
	for i in 23: # apart: where two cross, Y-Sorting orders them
		var beam := LaserData2D.new()
		beam.length = 150.0
		beam.width = 9.0
		beam.charge_sec = 0.0
		beam.grow_sec = 0.0
		beam.active_sec = 600.0
		beam.body_look = LaserBodyLook2D.create_preset(i + 1 as LaserBodyLook2D.Preset)
		factory.spawn_laser(beam, [Transform2D(0.4 + 0.02 * i, Vector2(60 + 210 * (i % 6), 50 + 170 * (i / 6)))])


func _same(hdr: bool, place: Transform2D, what: String) -> void:
	_new_world(place)
	if what == "lightning":
		_lightning()
	elif what == "beams":
		_beams()
	else:
		await _everything()
	await _frames(4)
	factory.time_scale = 0.0
	await _frames(3)
	var before := await _picture()
	factory.y_sort_bullets = true
	await _frames(3)
	var after := await _picture()
	var name := "%s_%s_%s" % [what, hdr, place != Transform2D()]
	_save(before, name + "_off")
	_save(after, name + "_on")
	var worst := 0.0
	var off := 0
	var at := Vector2i()
	for y in SIZE.y:
		for x in SIZE.x:
			var a := before.get_pixel(x, y)
			var b := after.get_pixel(x, y)
			var diff := maxf(absf(a.r - b.r), maxf(absf(a.g - b.g), absf(a.b - b.b)))
			if diff > 0.03:
				off += 1
			if diff > worst:
				worst = diff
				at = Vector2i(x, y)
	# A turned node is one more matrix: edges may round to the other side. The
	# texture of an arc or a widening jet spreads a little evener over more pieces.
	var allowed := 2500 if what != "same" else (150 if place != Transform2D() else 20)
	print("%s: %d pixels differ, the most by %.3f at %s" % [name, off, worst, at])
	wrong += off if off > allowed else 0
	await _drop_world()
