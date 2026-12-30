extends "../tool_tree.gd"
## Draws the presets of BulletStatus2D on a sprite in a window and saves
## pictures of them (or of BulletExplosion2D going off).
##   -- <out_prefix> <"status"|"explosion"> <sprite path> <px> [frames, comma separated] [first] [last]

const SIZE := Vector2(1600, 900)

var _n := 0
var _out := ""
var _kind := ""
var _frames: PackedInt32Array = []
var _factory: BulletFactory2D
var _spots: Array[Vector2] = []
var _first := 1
var _last := 1
var _px := 96.0


func _initialize() -> void:
	var a := OS.get_cmdline_user_args()
	_out = a[0]
	_kind = a[1]
	var picture: Texture2D = load(a[2])
	_px = float(a[3])
	for f in (a[4] if a.size() > 4 else "20,60,170").split(","):
		_frames.push_back(int(f))
	var names: PackedStringArray = BulletStatus2D.get_preset_names() if _kind == "status" else BulletExplosion2D.get_preset_names()
	_first = int(a[5]) if a.size() > 5 else 1
	_last = int(a[6]) if a.size() > 6 else names.size() - 1
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	root.content_scale_size = Vector2i(SIZE)
	RenderingServer.set_default_clear_color(Color(0.13, 0.14, 0.18))
	_factory = BulletFactory2D.new()
	_factory.camera_shake_scale = 0.0
	root.add_child(_factory)
	var count := _last - _first + 1
	var columns := ceili(sqrt(count * SIZE.x / SIZE.y))
	var rows := ceili(count / float(columns))
	var cell := Vector2(SIZE.x / columns, SIZE.y / rows)
	for k in count:
		var at := Vector2(k % columns, floorf(k / float(columns))) * cell + cell * Vector2(0.5, 0.55)
		_spots.push_back(at)
		var label := Label.new()
		label.text = "%d %s" % [_first + k, names[_first + k]]
		label.position = at - cell * Vector2(0.48, 0.55)
		root.add_child(label)
		if _kind == "status":
			var sprite := Sprite2D.new()
			sprite.texture = picture
			sprite.position = at
			sprite.scale = Vector2.ONE * _px / maxf(picture.get_width(), picture.get_height())
			root.add_child(sprite)
			var box := BulletHurtbox2D.new()
			box.max_health = 1000.0
			box.start_statuses = [BulletStatus2D.create_preset((_first + k) as BulletStatus2D.Preset)]
			sprite.add_child(box)
	physics_frame.connect(_on_physics)


func _on_physics() -> void:
	_n += 1
	if _kind == "explosion" and _n == 5:
		for k in _spots.size():
			var boom := BulletExplosion2D.create_preset((_first + k) as BulletExplosion2D.Preset)
			boom.radius = _px
			boom.hit_stop_sec = 0.0
			_factory.explode(boom, _spots[k])
	if not _n in _frames:
		return
	var n := _n
	await RenderingServer.frame_post_draw
	var picture := root.get_texture().get_image()
	if root.use_hdr_2d: # drawn in linear light
		picture.linear_to_srgb()
	picture.convert(Image.FORMAT_RGB8)
	picture.save_png("%s_%03d.png" % [_out, n])
	if n == _frames[-1]:
		quit()
