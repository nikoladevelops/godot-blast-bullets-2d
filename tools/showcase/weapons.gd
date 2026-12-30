extends "../tool_tree.gd"
## Draws the ready-made weapons of a spawner in a window, each firing at a
## target, and saves the sheet.
##   godot --path test_project --script <this file, absolute> -- <bullets|lasers> <out.png> [columns] [frame] [first] [last]

const SIZE := Vector2(1600, 900)

var _n := 0
var _frame := 100
var _out := ""


func _initialize() -> void:
	var a := OS.get_cmdline_user_args()
	var lasers := a[0] == "lasers"
	_out = a[1]
	var columns := int(a[2]) if a.size() > 2 else 2
	_frame = int(a[3]) if a.size() > 3 else 100
	var names := LaserSpawner2D.get_weapon_preset_names() if lasers else BulletSpawner2D.get_weapon_preset_names()
	var first := int(a[4]) if a.size() > 4 else 1
	var last := int(a[5]) if a.size() > 5 else names.size() - 1
	root.content_scale_mode = Window.CONTENT_SCALE_MODE_CANVAS_ITEMS
	root.content_scale_size = Vector2i(SIZE)
	RenderingServer.set_default_clear_color(Color(0.05, 0.055, 0.09))
	var factory := BulletFactory2D.new()
	root.add_child(factory)
	factory.body_entered.connect(func(_target: Object, _volley: BulletVolley2D, _bullet: int) -> void: pass)
	factory.area_entered.connect(func(_target: Object, _volley: BulletVolley2D, _bullet: int) -> void: pass)
	factory.laser_hit.connect(func(_a: Variant, _b: Variant, _c: Variant, _d: Variant) -> void: pass)
	var count := last - first + 1
	var cell := Vector2(SIZE.x / columns, SIZE.y / ceilf(count / float(columns)))
	for k in count:
		var at := cell * Vector2(k % columns, floorf(k / float(columns)))
		_show(first + k, names[first + k], lasers, Rect2(at, cell))
	physics_frame.connect(_on_physics)


func _show(weapon: int, title: String, lasers: bool, cell: Rect2) -> void:
	var y := cell.position.y + cell.size.y * 0.55
	var group := StringName("cell%d" % weapon)
	for k in 3:
		var target := Area2D.new()
		target.position = Vector2(cell.end.x - 90.0 - (2 - k) * 110.0, y + [0.0, -0.22, 0.24][k] * cell.size.y)
		var shape := CollisionShape2D.new()
		shape.shape = CircleShape2D.new()
		(shape.shape as CircleShape2D).radius = 11.0
		target.add_child(shape)
		target.add_to_group(group)
		root.add_child(target)
		var dot := Polygon2D.new()
		dot.polygon = PackedVector2Array([Vector2(-11, -11), Vector2(11, -11), Vector2(11, 11), Vector2(-11, 11)])
		dot.color = Color(0.3, 0.33, 0.42)
		target.add_child(dot)
	var spawner: PatternSpawner2D
	if lasers:
		var laser := LaserSpawner2D.new()
		laser.apply_weapon_preset(weapon as LaserSpawner2D.Weapon)
		if laser.laser_data.aim != LaserData2D.LASER_AIM_PATTERN:
			laser.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_GROUP
			laser.laser_target_group = group
		spawner = laser
	else:
		var gun := BulletSpawner2D.new()
		gun.homing_node_group = group
		gun.apply_weapon_preset(weapon as BulletSpawner2D.Weapon)
		spawner = gun
	spawner.position = Vector2(cell.position.x + 60.0, y)
	root.add_child(spawner)
	var label := Label.new()
	label.text = "%d %s" % [weapon, title]
	label.position = cell.position + Vector2(6.0, 2.0)
	label.add_theme_font_size_override("font_size", 13)
	root.add_child(label)


func _on_physics() -> void:
	_n += 1
	if _n != _frame:
		return
	await RenderingServer.frame_post_draw
	var picture := root.get_texture().get_image()
	if root.use_hdr_2d: # drawn in linear light
		picture.linear_to_srgb()
	picture.convert(Image.FORMAT_RGB8)
	picture.save_png(_out)
	quit()
