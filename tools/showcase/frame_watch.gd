extends SceneTree
## The half of frame_watch.py that runs in the game: plays a scene and sends every drawn
## frame (small) and the place of everything that moves. The other half finds the faults.
## Works in any project: nothing here needs the plugin.

const EVERY_TEXT_CHECK := 20
const MOST_BULLETS := 600
const MOST_NODES := 600

var _o := {}
var _wire := StreamPeerTCP.new()
var _driver: Object
var _drawn: Dictionary[int, CanvasItem] = {}
var _factories: Dictionary[int, Node] = {}
var _named: Dictionary[int, bool] = {}
var _tick_place: Dictionary[int, Vector2] = {}
var _new: Dictionary[String, int] = {}
var _texts: Dictionary[String, int] = {}
var _tick := 0
var _frame := 0
var _last_usec := 0
var _last := {}
var _scene_id := 0


func _initialize() -> void:
	for a in OS.get_cmdline_user_args():
		if "=" in a:
			_o[a.get_slice("=", 0)] = a.substr(a.find("=") + 1)
	_wire.connect_to_host("127.0.0.1", int(_o.port))
	while _wire.get_status() == StreamPeerTCP.STATUS_CONNECTING:
		_wire.poll()
		OS.delay_msec(1)
	_wire.set_no_delay(true)
	Engine.physics_ticks_per_second = int(_o.physics)
	Engine.max_physics_steps_per_frame = maxi(Engine.max_physics_steps_per_frame, 16)
	Engine.max_fps = int(_o.rate) if _o.mode == "time" else 0
	if _o.has("seed"):
		seed(int(_o.seed))
	node_added.connect(_on_added)
	node_removed.connect(_on_removed)
	physics_frame.connect(_on_tick)
	RenderingServer.frame_post_draw.connect(_on_drawn)
	if _o.has("driver"):
		_driver = (load(_o.driver) as GDScript).new()
		if &"options" in _driver:
			_driver.options = _o
	_start.call_deferred()


func _start() -> void:
	root.mode = Window.MODE_WINDOWED # a project that starts in full screen
	root.size = Vector2i(int(_o.width), int(_o.height))
	if String(_o.scene).ends_with(".gd"):
		var scene: Node = (load(_o.scene) as GDScript).new()
		root.add_child(scene)
		current_scene = scene
	else:
		change_scene_to_file(_o.scene)


func _on_added(node: Node) -> void:
	var what := node.scene_file_path.get_file() if node.scene_file_path != "" else node.get_class()
	_new[what] = _new.get(what, 0) + 1
	if node.is_class("BulletFactory2D"):
		_factories[node.get_instance_id()] = node
	elif node is Sprite2D or node is AnimatedSprite2D or node is Polygon2D or node is MeshInstance2D or node is Label or node is TextureRect:
		_drawn[node.get_instance_id()] = node


func _on_removed(node: Node) -> void:
	var id := node.get_instance_id()
	_drawn.erase(id)
	_factories.erase(id)
	_tick_place.erase(id)


func _on_tick() -> void:
	_tick += 1
	if _driver != null and current_scene != null:
		_driver.step(self, current_scene, _tick)
	if physics_interpolation and _o.mode == "look":
		for id in _drawn:
			if _drawn[id].is_visible_in_tree():
				_tick_place[id] = _place(_drawn[id])
			else:
				_tick_place.erase(id) # what was hidden appears where it is


func _place(item: CanvasItem) -> Vector2:
	var t := item.get_global_transform_with_canvas()
	return t * (item as Control).size * 0.5 if item is Control else t.origin


func _label(node: Node) -> String:
	var parts := PackedStringArray()
	var at := node
	while at != null and at != root and parts.size() < 4:
		parts.append(String(at.name).rstrip("0123456789").replace("@", ""))
		at = at.get_parent()
	parts.reverse()
	return "/".join(parts)


func _on_drawn() -> void:
	var now := Time.get_ticks_usec()
	var head := {frame = _frame, tick = _tick, ms = (now - _last_usec) / 1000.0 if _last_usec else 0.0}
	head.scene = String(current_scene.scene_file_path) if current_scene != null else "(between scenes)"
	var scene_id := current_scene.get_instance_id() if current_scene != null else 0
	head.new_scene = scene_id != _scene_id
	_scene_id = scene_id
	var counts := {
		objects = Performance.get_monitor(Performance.OBJECT_COUNT), nodes = Performance.get_monitor(Performance.OBJECT_NODE_COUNT),
		orphans = Performance.get_monitor(Performance.OBJECT_ORPHAN_NODE_COUNT), resources = Performance.get_monitor(Performance.OBJECT_RESOURCE_COUNT),
		memory = OS.get_static_memory_usage(), video = Performance.get_monitor(Performance.RENDER_VIDEO_MEM_USED),
		pipelines = Performance.get_monitor(Performance.PIPELINE_COMPILATIONS_CANVAS) + Performance.get_monitor(Performance.PIPELINE_COMPILATIONS_DRAW),
	}
	if _o.mode == "time":
		if head.ms > float(_o.long) and _frame > 0:
			head.long = {new = _new.duplicate(), process = Performance.get_monitor(Performance.TIME_PROCESS) * 1000.0,
				physics = Performance.get_monitor(Performance.TIME_PHYSICS_PROCESS) * 1000.0}
			for key: String in counts:
				head.long["+" + key] = counts[key] - _last.get(key, 0)
		if head.has("long") or _frame % int(_o.rate) == 0:
			head.counts = counts
			_send(head)
		else:
			head.erase("scene")
			_send(head)
	else:
		if _frame % 30 == 0:
			head.counts = counts
		if _frame % EVERY_TEXT_CHECK == 0:
			head.texts = _cut_texts()
		_send_picture(head)
	_last = counts
	_new.clear()
	_frame += 1
	_last_usec = Time.get_ticks_usec() if _o.mode == "look" else now
	if _tick >= float(_o.seconds) * Engine.physics_ticks_per_second or _wire.get_status() != StreamPeerTCP.STATUS_CONNECTED:
		RenderingServer.frame_post_draw.disconnect(_on_drawn)
		_wire.disconnect_from_host()
		quit()


func _send(head: Dictionary, bytes := PackedByteArray()) -> void:
	_wire.poll()
	var text := JSON.stringify(head).to_utf8_buffer()
	var size := PackedByteArray()
	size.resize(8)
	size.encode_u32(0, text.size())
	size.encode_u32(4, bytes.size())
	_wire.put_data(size + text + bytes)


func _send_picture(head: Dictionary) -> void:
	var picture := root.get_texture().get_image()
	picture.resize(int(_o.width) / 2, int(_o.height) / 2, Image.INTERPOLATE_BILINEAR) # first: a quarter of the work
	if picture.get_format() >= Image.FORMAT_RF and picture.get_format() <= Image.FORMAT_RGBE9995:
		picture.linear_to_srgb() # HDR 2D
	picture.convert(Image.FORMAT_RGB8)
	var ids := PackedInt64Array()
	var places := PackedFloat32Array() # x, y, half size, seen (0 to 1)
	var names := {}
	var to_screen := root.get_final_transform()
	var part := Engine.get_physics_interpolation_fraction()
	for id in _drawn:
		var item := _drawn[id]
		if not item.is_visible_in_tree() or item.get_viewport() != root or ids.size() >= MOST_NODES:
			continue
		var alpha := item.modulate.a * item.self_modulate.a
		var at := item.get_parent()
		while at is CanvasItem and alpha > 0.0:
			alpha *= (at as CanvasItem).modulate.a
			at = at.get_parent()
		if alpha <= 0.02:
			continue
		var place := _place(item)
		if physics_interpolation and item.is_physics_interpolated_and_enabled() and _tick_place.has(id):
			place = _tick_place[id].lerp(place, part)
		place = to_screen * place
		ids.append(id)
		places.append_array([place.x, place.y, _half_size(item), alpha])
		if not _named.has(id):
			_named[id] = true
			names[str(id)] = _label(item)
	var left := MOST_BULLETS
	for factory: Node in _factories.values():
		if not (factory as CanvasItem).is_visible_in_tree():
			continue
		var canvas := to_screen * (factory as CanvasItem).get_canvas_transform()
		for volley: Object in factory.get_active_volleys():
			var life: int = volley.debug_get_volley_info().get("generation", 0)
			var base := -(((volley.get_instance_id() ^ (life * 2654435761)) & 0x3ffffffffff) * 1048576) - 1
			for i: int in volley.get_active_bullet_indexes():
				if left <= 0:
					break
				left -= 1
				var place: Vector2 = canvas * volley.get_bullet_drawn_transform(i).origin
				ids.append(base - i)
				places.append_array([place.x, place.y, 0.0, 1.0])
	head.names = names
	head.things = ids.size()
	head.size = [picture.get_width(), picture.get_height()]
	_send(head, ids.to_byte_array() + places.to_byte_array() + picture.get_data())


func _half_size(item: CanvasItem) -> float:
	var size := Vector2(16, 16)
	if item is Sprite2D:
		size = (item as Sprite2D).get_rect().size
	elif item is AnimatedSprite2D:
		var s := item as AnimatedSprite2D
		if s.sprite_frames != null and s.sprite_frames.has_animation(s.animation):
			var texture := s.sprite_frames.get_frame_texture(s.animation, s.frame)
			size = texture.get_size() if texture != null else size
	elif item is Control:
		size = (item as Control).size
	size *= item.get_global_transform_with_canvas().get_scale().abs()
	return minf(size.x, size.y) * 0.5


## Texts that do not fit: cut by their own box, or partly outside of the screen. Only
## what is still so at the next check counts (things slide in).
func _cut_texts() -> Array:
	var found := []
	var seen: Dictionary[String, int] = {}
	var view := Rect2(Vector2.ZERO, root.get_visible_rect().size)
	for node: Node in root.find_children("*", "Control", true, false):
		var c := node as Control
		if not c.is_visible_in_tree() or not (c is Label or c is Button) or c.get_viewport() != root or c.get(&"text") == "":
			continue
		var why := ""
		var inner := Rect2(Vector2.ZERO, c.size)
		if c is Label and (c as Label).autowrap_mode == TextServer.AUTOWRAP_OFF: # the letters, not the empty box around them
			var free := c.size.x - c.get_combined_minimum_size().x
			inner.position.x = free * [0.0, 0.5, 1.0, 0.0][(c as Label).horizontal_alignment]
			inner.size.x -= free
		var box := c.get_global_transform_with_canvas() * inner
		if c is Label and (c as Label).get_visible_line_count() < (c as Label).get_line_count():
			why = "lines cut"
		elif not (c is Label and (c as Label).autowrap_mode != TextServer.AUTOWRAP_OFF):
			var font := c.get_theme_font(&"font")
			var width := 0.0
			for line: String in tr(c.get(&"text")).split("\n"):
				width = maxf(width, font.get_string_size(line, HORIZONTAL_ALIGNMENT_LEFT, -1, c.get_theme_font_size(&"font_size")).x)
			if width > c.size.x + 2.0 and c.get(&"text_overrun_behavior") == TextServer.OVERRUN_NO_TRIMMING: # "..." says it
				why = "wider than its box"
		if why == "" and box.intersects(view) and not view.grow(1.0).encloses(box) and not _scrolls(c):
			why = "over the edge of the screen"
		if why == "":
			continue
		var key := "%s: %s \"%s\"" % [_label(c), why, String(c.get(&"text")).left(60).replace("\n", " / ")]
		seen[key] = 1
		if _texts.has(key):
			found.append([key, (to_picture(box.get_center())).x, (to_picture(box.get_center())).y])
	_texts = seen
	return found


func to_picture(place: Vector2) -> Vector2:
	return root.get_final_transform() * place


func _scrolls(c: Control) -> bool:
	var at := c.get_parent()
	while at != null:
		if at is ScrollContainer:
			return true
		at = at.get_parent()
	return false
