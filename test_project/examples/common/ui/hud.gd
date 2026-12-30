extends CanvasLayer
## The HUD of the examples and the games. The layout is in hud.tscn: open it
## to move things around. The scenes talk to it through a few calls:
##   set_counter("score", "Score", 120)        a line under the title
##   set_bar("boss", "WARDEN", hp, max)       a slim bar at the very top ("player": bottom left)
##   announce("PHASE 2")                       a big banner for a moment
##   show_end_screen("VICTORY", "...", color)  the end card

const COUNTER := preload("res://examples/common/ui/hud_counter.tscn")
const BAR := preload("res://examples/common/ui/hud_bar.tscn")
const BANNER := preload("res://examples/common/ui/banner.tscn")
const WEAPON_SLOT := preload("res://examples/common/ui/weapon_slot.tscn")

## The keys in the hint bar, and the two bars.
const KEY_COLOR := Color(0.55, 0.8, 0.93)
const PLAYER_COLOR := Color(0.3, 0.53, 0.68)
const ENEMY_COLOR := Color(0.77, 0.23, 0.18)

var _counters := {}
var _bars := {}
@onready var _title: Label = $Root/TopLeftPanel/TopLeft/Title
@onready var _counter_list: VBoxContainer = $Root/TopLeftPanel/TopLeft/Counters
@onready var _bar_list: VBoxContainer = $Root/Bars
## Your own health, bottom left: out of the way of a boss.
@onready var _player_bar_list: VBoxContainer = $Root/BottomLeft/PlayerBars
@onready var _hint_panel: PanelContainer = $Root/HintPanel
@onready var _hints: VBoxContainer = $Root/HintPanel/Hints
@onready var _tip_panel: PanelContainer = $Root/BottomLeft/TipPanel
@onready var _tip: Label = $Root/BottomLeft/TipPanel/Tip
@onready var _weapon_bar: HBoxContainer = $Root/WeaponBar
## The mouse wheel and + / - on the guns of the scene: fire_rate.control(guns).
@onready var fire_rate := $Root/FireRate
@onready var _banners: Control = $Root/Banners
@onready var _end_screen: Control = $Root/EndScreen


func set_title(text: String) -> void:
	_title.text = text


## The scene's explanation, in a panel at the bottom left (hidden when empty).
func set_tip(text: String) -> void:
	_tip.text = text
	_tip_panel.visible = text != ""


## The controls, bottom right: "Space  fire      B  bomb". Two spaces stand between
## a key and what it does, more of them between two controls; a new line is a
## second row.
func set_hint(text: String) -> void:
	for old in _hints.get_children():
		_hints.remove_child(old)
		old.queue_free()
	for line in text.split("\n", false):
		var row := HBoxContainer.new()
		row.alignment = BoxContainer.ALIGNMENT_END
		row.add_theme_constant_override(&"separation", 14)
		for control in line.split("   ", false):
			row.add_child(_hint_pair(control.strip_edges().split("  ", false, 1)))
		_hints.add_child(row)
	_hint_panel.visible = text != ""


func _hint_pair(words: PackedStringArray) -> HBoxContainer:
	var pair := HBoxContainer.new()
	pair.add_theme_constant_override(&"separation", 6)
	for i in words.size():
		var label := Label.new()
		label.text = words[i].strip_edges()
		label.theme_type_variation = &"HUDLabel"
		label.add_theme_font_size_override(&"font_size", 16)
		if i == 0 and words.size() > 1:
			label.modulate = KEY_COLOR
		pair.add_child(label)
	return pair


## One slot per weapon (key 1 = names[0]).
func set_weapons(names: Array) -> void:
	for slot in _weapon_bar.get_children():
		slot.queue_free()
	for i in names.size():
		var slot := WEAPON_SLOT.instantiate()
		_weapon_bar.add_child(slot)
		slot.setup(i, names[i])


## Lights slot `index`, dims the others.
func select_weapon(index: int) -> void:
	var slots := weapon_slots()
	for i in slots.size():
		slots[i].set_selected(i == index)


func weapon_slots() -> Array[Node]:
	var slots: Array[Node] = []
	for slot in _weapon_bar.get_children():
		if not slot.is_queued_for_deletion(): # set_weapons() frees the old ones at the end of the frame
			slots.append(slot)
	return slots


## A bar, created on first use (`key` names it): "player" is yours, blue and at
## the bottom left, every other one is an enemy's, red and at the very top.
func set_bar(key: String, label: String, value: float, max_value: float) -> void:
	if not _bars.has(key):
		var bar := BAR.instantiate()
		(_player_bar_list if key == "player" else _bar_list).add_child(bar)
		bar.setup(label, PLAYER_COLOR if key == "player" else ENEMY_COLOR, 230.0 if key == "player" else 400.0)
		_bars[key] = bar
	_bars[key].set_value_smoothly(value, max_value)


## The same for anybody with a health of their own: the bar follows by itself.
func follow_health(key: String, label: String, who: BulletHurtbox2D) -> void:
	set_bar(key, label, who.health, who.max_health)
	who.health_changed.connect(func(health: float, max_health: float) -> void: set_bar(key, label, health, max_health))


func remove_bar(key: String) -> void:
	if _bars.has(key):
		_bars[key].queue_free()
		_bars.erase(key)


## A counter under the title ("Score  120"), created on first use.
func set_counter(key: String, label: String, value: Variant) -> void:
	if not _counters.has(key):
		var counter := COUNTER.instantiate()
		_counter_list.add_child(counter)
		_counters[key] = counter
	_counters[key].show_value(label, value)


func remove_counter(key: String) -> void:
	if _counters.has(key):
		_counters[key].queue_free()
		_counters.erase(key)


## A big centred banner for a moment ("PHASE 2", "WAVE 3").
func announce(text: String, color := Color.WHITE, hold_sec := 0.65) -> void:
	for existing in _banners.get_children():
		existing.queue_free()
	var banner := BANNER.instantiate()
	_banners.add_child(banner)
	banner.play(text, color, hold_sec)


## The end card: a title, a line under it and what the keys do.
func show_end_screen(title: String, subtitle: String, color: Color, keys := "R  play again        Esc  menu") -> void:
	var clamped := Color(minf(color.r, 1.0), minf(color.g, 1.0), minf(color.b, 1.0), 1.0)
	_end_screen.present(title, subtitle, keys, "", clamped, 0.6)


func hide_end_screen() -> void:
	_end_screen.hide()
