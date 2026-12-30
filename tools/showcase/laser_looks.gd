extends "../tool_tree.gd"
## Draws the presets of LaserBodyLook2D (and of the weapons' lasers) in a window
## and saves the sheet.
##   godot --path test_project --script <this file, absolute> -- <out.png> [width px] [columns]

const SIZE := Vector2(1600, 900)
const FRAMES := 100

var _n := 0
var _out := ""


func _initialize() -> void:
	var a := OS.get_cmdline_user_args()
	_out = a[0]
	var width := float(a[1]) if a.size() > 1 else 14.0
	var columns := int(a[2]) if a.size() > 2 else 2
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	root.content_scale_size = Vector2i(SIZE)
	RenderingServer.set_default_clear_color(Color(0.05, 0.055, 0.09))
	var names := LaserBodyLook2D.get_preset_names()
	var count := names.size() - 1
	var cell := Vector2(SIZE.x / columns, SIZE.y / ceilf(count / float(columns)))
	for c in columns: # what covers shows on something bright only
		_box(Rect2(cell.x * (c + 0.55), 0.0, cell.x * 0.2, SIZE.y), Color(0.36, 0.42, 0.33))
	var factory := BulletFactory2D.new()
	root.add_child(factory)
	for k in count:
		var at := cell * Vector2(k % columns, floorf(k / float(columns)))
		var data := LaserData2D.new()
		data.length = cell.x - 150.0
		data.width = width
		data.active_sec = 0.0
		data.body_look = LaserBodyLook2D.create_preset((k + 1) as LaserBodyLook2D.Preset)
		var pose: Array[Transform2D] = [Transform2D(0.0, at + Vector2(75.0, cell.y * 0.58))]
		factory.call_deferred("spawn_laser", data, pose)
		var label := Label.new()
		label.text = "%d %s" % [k + 1, names[k + 1]]
		label.position = at + Vector2(6.0, 2.0)
		label.add_theme_font_size_override("font_size", 13)
		root.add_child(label)
	physics_frame.connect(_on_physics)


func _box(rect: Rect2, color: Color) -> void:
	var box := ColorRect.new()
	box.position = rect.position
	box.size = rect.size
	box.color = color
	root.add_child(box)


func _on_physics() -> void:
	_n += 1
	if _n != FRAMES:
		return
	await RenderingServer.frame_post_draw
	var image := root.get_texture().get_image()
	if image.get_format() == Image.FORMAT_RGBAH:
		image.linear_to_srgb()
	image.convert(Image.FORMAT_RGBA8)
	image.save_png(_out)
	quit()
