extends CanvasLayer
## The HUD of the examples and the games, built in code on the neon theme:
## - title and tip (top left / bottom left): what the scene shows
## - counters (top left, under the title): set_counter("score", "Score", 120)
## - bars (top centre): set_bar("boss", "WARDEN", hp, max, color)
## - a weapon bar (bottom centre), a controls hint (top right)
## - announce("PHASE 2") banners and a full-screen end card

const THEME := preload("res://shared/kit/ui/neon_theme.tres")
const ACCENT := Color(0.21, 0.91, 1.0)
const DIM := Color(0.55, 0.62, 0.75, 0.55)

var _root: Control
var _slots: Array[PanelContainer] = []
var _bars := {}
var _bar_box: VBoxContainer
var _counters := {}
var _counter_box: VBoxContainer
var _title: Label
var _tip: Label
var _tip_panel: PanelContainer
var _hint: Label
var _weapon_bar: HBoxContainer
var _end: Control


func _init() -> void:
	layer = 10
	name = "HUD"
	_root = Control.new()
	_root.set_anchors_preset(Control.PRESET_FULL_RECT)
	_root.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.theme = THEME
	add_child(_root)
	var left := VBoxContainer.new()
	left.position = Vector2(18, 12)
	left.add_theme_constant_override(&"separation", 2)
	_root.add_child(left)
	_title = _label("", 22)
	_title.modulate = Color(1.5, 1.5, 1.5)
	left.add_child(_title)
	_counter_box = VBoxContainer.new()
	_counter_box.add_theme_constant_override(&"separation", 0)
	left.add_child(_counter_box)
	_bar_box = VBoxContainer.new()
	_bar_box.set_anchors_preset(Control.PRESET_CENTER_TOP)
	_bar_box.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_bar_box.offset_top = 12
	_bar_box.add_theme_constant_override(&"separation", 6)
	_root.add_child(_bar_box)
	_hint = _label("", 13, HORIZONTAL_ALIGNMENT_RIGHT)
	_hint.set_anchors_preset(Control.PRESET_TOP_RIGHT)
	_hint.grow_horizontal = Control.GROW_DIRECTION_BEGIN
	_hint.offset_right = -18
	_hint.offset_top = 14
	_hint.modulate = Color(1, 1, 1, 0.6)
	_root.add_child(_hint)
	_tip_panel = PanelContainer.new()
	_tip_panel.set_anchors_preset(Control.PRESET_BOTTOM_LEFT)
	_tip_panel.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_tip_panel.offset_left = 18
	_tip_panel.offset_bottom = -16
	_tip_panel.custom_minimum_size = Vector2(330, 0)
	_tip_panel.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_tip = _label("", 14)
	_tip.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	_tip.custom_minimum_size = Vector2(310, 0)
	_tip_panel.add_child(_tip)
	_tip_panel.hide()
	_root.add_child(_tip_panel)
	_weapon_bar = HBoxContainer.new()
	_weapon_bar.add_theme_constant_override(&"separation", 8)
	_weapon_bar.set_anchors_preset(Control.PRESET_CENTER_BOTTOM)
	_weapon_bar.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_weapon_bar.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_weapon_bar.offset_bottom = -14
	_root.add_child(_weapon_bar)


func set_title(text: String) -> void:
	_title.text = text


## The scene's explanation, in a panel at the bottom left.
func set_tip(text: String) -> void:
	_tip.text = text
	_tip_panel.visible = text != ""


func set_hint(text: String) -> void:
	_hint.text = text


## One slot per weapon (key 1 = names[0]).
func set_weapons(names: Array) -> void:
	for slot in _slots:
		slot.queue_free()
	_slots.clear()
	for i in names.size():
		var slot := PanelContainer.new()
		slot.custom_minimum_size = Vector2(96, 62)
		slot.mouse_filter = Control.MOUSE_FILTER_IGNORE
		var box := VBoxContainer.new()
		box.alignment = BoxContainer.ALIGNMENT_CENTER
		box.add_theme_constant_override(&"separation", 0)
		var icon := _WeaponIcon.new()
		icon.kind = i
		icon.custom_minimum_size = Vector2(84, 30)
		box.add_child(icon)
		box.add_child(_label("%d  %s" % [i + 1, names[i]], 13, HORIZONTAL_ALIGNMENT_CENTER))
		slot.add_child(box)
		_weapon_bar.add_child(slot)
		_slots.append(slot)


## Lights slot `index`.
func select_weapon(index: int) -> void:
	for i in _slots.size():
		var on := i == index
		var style := StyleBoxFlat.new()
		style.bg_color = Color(0.07, 0.2, 0.3, 0.92) if on else Color(0.035, 0.05, 0.11, 0.8)
		style.border_color = ACCENT if on else Color(0.25, 0.3, 0.42, 0.7)
		style.set_border_width_all(2 if on else 1)
		style.set_corner_radius_all(8)
		style.set_content_margin_all(4)
		style.shadow_color = Color(ACCENT, 0.45) if on else Color(0, 0, 0, 0)
		style.shadow_size = 8 if on else 0
		_slots[i].add_theme_stylebox_override(&"panel", style)
		_slots[i].modulate = Color(1.3, 1.3, 1.3) if on else Color(1, 1, 1, 0.7)
		var icon := _slots[i].get_child(0).get_child(0) as _WeaponIcon
		icon.active = on
		icon.queue_redraw()


## A bar at the top centre, created on first use (`key` names it).
func set_bar(key: String, label: String, value: float, max_value: float, color: Color) -> void:
	if not _bars.has(key):
		var row := VBoxContainer.new()
		row.add_theme_constant_override(&"separation", 1)
		var title := _label(label, 13, HORIZONTAL_ALIGNMENT_CENTER)
		title.modulate = Color(color.r * 1.4, color.g * 1.4, color.b * 1.4)
		var bar := ProgressBar.new()
		bar.show_percentage = false
		bar.custom_minimum_size = Vector2(440, 12)
		bar.max_value = max_value
		bar.value = value
		var fill := StyleBoxFlat.new()
		fill.bg_color = Color(color.r * 1.5, color.g * 1.5, color.b * 1.5) # above 1: it glows
		fill.set_corner_radius_all(5)
		bar.add_theme_stylebox_override(&"fill", fill)
		row.add_child(title)
		row.add_child(bar)
		_bar_box.add_child(row)
		_bars[key] = bar
	var shown: ProgressBar = _bars[key]
	shown.max_value = max_value
	shown.create_tween().tween_property(shown, "value", value, 0.15)


func remove_bar(key: String) -> void:
	if _bars.has(key):
		(_bars[key] as ProgressBar).get_parent().queue_free()
		_bars.erase(key)


## A counter under the title ("Score  120"), created on first use.
func set_counter(key: String, label: String, value: Variant) -> void:
	if not _counters.has(key):
		var l := _label("", 18)
		_counter_box.add_child(l)
		_counters[key] = l
	var counter: Label = _counters[key]
	var text := "%s  %s" % [label, value]
	if counter.text != text and counter.text != "": # a small pop when it changes
		counter.pivot_offset = Vector2(0, 12)
		counter.scale = Vector2(1.18, 1.18)
		counter.create_tween().tween_property(counter, "scale", Vector2.ONE, 0.15)
	counter.text = text


## A big centred banner for a moment ("PHASE 2", "WAVE 3").
func announce(text: String, color := Color.WHITE, hold := 1.0) -> void:
	var banner := _label(text, 46, HORIZONTAL_ALIGNMENT_CENTER)
	banner.set_anchors_preset(Control.PRESET_HCENTER_WIDE)
	banner.anchor_top = 0.36
	banner.anchor_bottom = 0.36
	banner.modulate = Color(color.r * 1.7, color.g * 1.7, color.b * 1.7, 0.0)
	banner.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(banner)
	var t := banner.create_tween()
	t.tween_property(banner, "modulate:a", 1.0, 0.15)
	t.tween_interval(hold)
	t.tween_property(banner, "modulate:a", 0.0, 0.5)
	t.tween_callback(banner.queue_free)


## A full-screen end card: a title, a line under it and what the keys do.
func show_end_screen(title: String, subtitle: String, color: Color, keys := "R  play again        Esc  menu") -> void:
	hide_end_screen()
	_end = Control.new()
	_end.set_anchors_preset(Control.PRESET_FULL_RECT)
	_end.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_root.add_child(_end)
	var dim := ColorRect.new()
	dim.color = Color(0.02, 0.03, 0.07, 0.72)
	dim.set_anchors_preset(Control.PRESET_FULL_RECT)
	dim.mouse_filter = Control.MOUSE_FILTER_IGNORE
	_end.add_child(dim)
	var box := VBoxContainer.new()
	box.set_anchors_preset(Control.PRESET_CENTER)
	box.grow_horizontal = Control.GROW_DIRECTION_BOTH
	box.grow_vertical = Control.GROW_DIRECTION_BOTH
	box.alignment = BoxContainer.ALIGNMENT_CENTER
	box.add_theme_constant_override(&"separation", 8)
	var head := _label(title, 64, HORIZONTAL_ALIGNMENT_CENTER)
	head.modulate = Color(color.r * 1.6, color.g * 1.6, color.b * 1.6)
	box.add_child(head)
	box.add_child(_label(subtitle, 20, HORIZONTAL_ALIGNMENT_CENTER))
	var again := _label(keys, 15, HORIZONTAL_ALIGNMENT_CENTER)
	again.modulate = Color(1, 1, 1, 0.65)
	box.add_child(again)
	_end.add_child(box)
	_end.modulate.a = 0.0
	_end.create_tween().tween_property(_end, "modulate:a", 1.0, 0.6)


func hide_end_screen() -> void:
	if is_instance_valid(_end):
		_end.queue_free()
	_end = null


func _label(text: String, size: int, align := HORIZONTAL_ALIGNMENT_LEFT) -> Label:
	var l := Label.new()
	l.text = text
	l.horizontal_alignment = align
	l.add_theme_font_size_override(&"font_size", size)
	l.add_theme_constant_override(&"outline_size", 4)
	l.add_theme_color_override(&"font_outline_color", Color(0, 0, 0, 0.75))
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l


## A small drawing of each weapon's pattern (the shot goes up).
class _WeaponIcon extends Control:
	var kind := 0
	var active := false

	func _draw() -> void:
		var c := size / 2.0 + Vector2(0, 8)
		var col := ACCENT if active else DIM
		match kind:
			0: # Rapid: two tight streams
				for x: float in [-5.0, 5.0]:
					for k in 3:
						draw_circle(c + Vector2(x, -k * 8.0), 2.4, col)
			1: # Spread: a wide fan
				for k in 7:
					draw_circle(c + Vector2.from_angle(-PI / 2 + (k - 3) * 0.17) * 17.0, 2.4, col)
			2: # Homing: curving trails toward a target
				for side: float in [-1.0, 1.0]:
					var pts := PackedVector2Array()
					for t in 9:
						var f := t / 8.0
						pts.append(c + Vector2(side * 13.0 * (1.0 - f) * (1.0 - f), -f * 20.0))
					draw_polyline(pts, col, 2.0, true)
				draw_circle(c + Vector2(0, -21), 3.4, Color(1.0, 0.45, 0.45, col.a))
			_: # Nova: a ring
				for k in 12:
					draw_circle(c + Vector2(0, -8) + Vector2.from_angle(TAU * k / 12.0) * 12.0, 2.0, col)
