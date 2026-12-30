extends "../tool_tree.gd"
## Draws the presets of BulletLook2D in a window, each flying at a wall, and
## saves the sheet (tools/showcase/looks.sh runs it).
##   -- <first preset> <last preset> <out.png> [columns] [bullet px] [speed]

const SIZE := Vector2(1600, 900)
const FRAMES := 150

var _n := 0
var _out := ""


func _initialize() -> void:
	var a := OS.get_cmdline_user_args()
	var first := int(a[0])
	var count := int(a[1]) - first + 1
	_out = a[2]
	var columns := int(a[3]) if a.size() > 3 else 2
	var px := float(a[4]) if a.size() > 4 else 32.0
	var speed := float(a[5]) if a.size() > 5 else 520.0
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	root.content_scale_size = Vector2i(SIZE)
	RenderingServer.set_default_clear_color(Color(0.05, 0.055, 0.09))
	var cell := Vector2(SIZE.x / columns, SIZE.y / ceilf(count / float(columns)))
	for c in columns: # dark smoke shows on something bright only
		_box(Rect2(cell.x * (c + 0.55), 0.0, cell.x * 0.2, SIZE.y), Color(0.36, 0.42, 0.33))
	var factory := BulletFactory2D.new()
	root.add_child(factory)
	factory.body_entered.connect(func(_target: Object, _volley: BulletVolley2D, _bullet: int) -> void: pass)
	for k in count:
		_show(first + k, Rect2(cell * Vector2(k % columns, floorf(k / float(columns))), cell), px, speed)
	physics_frame.connect(_on_physics)


func _show(preset: int, cell: Rect2, px: float, speed: float) -> void:
	var y := cell.position.y + cell.size.y * 0.55
	var wall := StaticBody2D.new()
	wall.position = Vector2(cell.end.x - 60.0, y)
	var shape := CollisionShape2D.new()
	shape.shape = RectangleShape2D.new()
	(shape.shape as RectangleShape2D).size = Vector2(12.0, cell.size.y * 0.8)
	wall.add_child(shape)
	root.add_child(wall)
	_box(Rect2(wall.position - Vector2(6.0, cell.size.y * 0.4), Vector2(12.0, cell.size.y * 0.8)), Color(0.25, 0.27, 0.35))
	var data := BulletVolleyData2D.new()
	data.look = BulletLook2D.create_preset(preset as BulletLook2D.Preset)
	data.texture_size = Vector2(px, px)
	data.shared_bullet_speed_data = BulletSpeedData2D.new()
	data.shared_bullet_speed_data.speed = speed
	data.shared_bullet_speed_data.max_speed = speed
	data.collision_mask = wall.collision_layer
	data.monitorable = true # static bodies are hit by monitorable volleys only
	data.max_life_time = 5.0
	var circle := CircleShape2D.new()
	circle.radius = px * 0.35
	data.collision_shape = circle
	var spawner := BulletSpawner2D.new()
	spawner.position = Vector2(cell.position.x + 40.0, y)
	spawner.spawn_data = data
	spawner.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FAN
	spawner.helper_bullets_amount = 1
	spawner.shoot_interval_sec = 0.42
	root.add_child(spawner)
	var label := Label.new()
	label.text = "%d %s" % [preset, ClassDB.class_get_enum_constants("BulletLook2D", "Preset")[preset].trim_prefix("PRESET_").capitalize()]
	label.position = cell.position + Vector2(6.0, 2.0)
	label.add_theme_font_size_override("font_size", 13)
	root.add_child(label)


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
	var picture := root.get_texture().get_image()
	if root.use_hdr_2d: # drawn in linear light
		picture.linear_to_srgb()
	picture.convert(Image.FORMAT_RGB8)
	picture.save_png(_out)
	quit()
