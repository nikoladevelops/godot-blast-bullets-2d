extends "res://examples/games/common/game.gd"
## Neon Bastion: a tower defense on the plugin.
## - Creeps (creep.gd) walk the Path2D; their hurtboxes are in the group "creep".
## - Towers (tower.gd, scenes in towers/) are spawners that find that group:
##   aimed bullets, homing missiles that split, a tracking laser, a mortar
##   whose shells burst into rings, a shield of orbiting orbs.
## - This script is the game around them: gold, lives, waves, the build menu.
## Click a pad to build, click a tower to upgrade or sell. Space sends the
## next wave early.

const Creep := preload("res://examples/games/neon_bastion/creep.gd")
const PAD := preload("res://shared/art/towers/pad.png")
const PAD_SELECTED := preload("res://shared/art/towers/pad_selected.png")
const SND_BUILD := preload("res://shared/kit/sounds/build.tres")
const SND_UPGRADE := preload("res://shared/kit/sounds/upgrade.tres")
const SND_SELL := preload("res://shared/kit/sounds/sell.tres")
const SND_ERROR := preload("res://shared/kit/sounds/ui_error.tres")
const SND_WAVE := preload("res://shared/kit/sounds/wave_start.tres")
const SND_BOSS := preload("res://shared/kit/sounds/boss_warning.tres")
const TOWERS := {
	"gatling": preload("res://examples/games/neon_bastion/towers/gatling.tscn"),
	"missile": preload("res://examples/games/neon_bastion/towers/missile.tscn"),
	"tesla": preload("res://examples/games/neon_bastion/towers/tesla.tscn"),
	"mortar": preload("res://examples/games/neon_bastion/towers/mortar.tscn"),
	"halo": preload("res://examples/games/neon_bastion/towers/halo.tscn"),
}
## Each wave: groups of [creep type, count, seconds between two of them].
const WAVES := [
	[["scout", 8, 0.9]],
	[["scout", 10, 0.7], ["mite", 8, 0.35]],
	[["guard", 6, 1.1], ["scout", 8, 0.6]],
	[["mite", 24, 0.25]],
	[["brute", 5, 1.6], ["guard", 6, 0.9]],
	[["scout", 16, 0.4], ["brute", 4, 1.4]],
	[["guard", 12, 0.6], ["mite", 20, 0.22]],
	[["brute", 10, 1.0], ["scout", 14, 0.4]],
	[["mite", 40, 0.16], ["guard", 10, 0.7], ["brute", 6, 1.0]],
	[["titan", 1, 1.0], ["guard", 10, 0.8], ["brute", 6, 1.2]],
]
const PAD_RADIUS := 34.0

var gold := 260
var lives := 20
var wave := 0 # the wave being fought (1-based), 0 before the first
var towers := {} # pad index -> tower
var selected := -1
var _to_spawn := [] # [type, seconds until it enters]
var _next_wave_in := 6.0
var _wave_running := false
var _pads: Array[Sprite2D] = []
var _menu: PanelContainer
var _menu_row: HBoxContainer
var _menu_text: Label
var _ring: Node2D
var _catalog := {} # tower kind -> [display name, cost, about], read once from the tower scenes
@onready var path: Path2D = $Path


func _ready() -> void:
	super()
	_draw_road()
	for marker: Node2D in $Pads.get_children():
		var pad := Sprite2D.new()
		pad.texture = PAD
		pad.scale = Vector2(0.3, 0.3)
		pad.position = marker.position
		$Board.add_child(pad)
		_pads.append(pad)
	for kind: String in TOWERS:
		var sample: Node2D = TOWERS[kind].instantiate()
		_catalog[kind] = [sample.display_name, sample.cost, sample.about]
		sample.free()
	_build_menu()
	_ring = Node2D.new() # draws the selected tower's range over the board
	_ring.z_index = 3
	_ring.draw.connect(_draw_range)
	add_child(_ring)
	hud.set_hint("Click a pad  build      Click a tower  upgrade / sell      Space  next wave now      P  pause")
	_show_stats()


func start_game() -> void:
	hud.announce("DEFEND THE CORE", Color(0.4, 1.0, 1.0))


func _process(delta: float) -> void:
	_ring.queue_redraw()
	if not playing:
		return
	# Creeps of the running wave enter one by one.
	if not _to_spawn.is_empty():
		_to_spawn[0][1] -= delta
		while not _to_spawn.is_empty() and _to_spawn[0][1] <= 0.0:
			var carry: float = _to_spawn[0][1]
			_spawn_creep(_to_spawn.pop_front()[0])
			if not _to_spawn.is_empty():
				_to_spawn[0][1] += carry
	elif _wave_running and creeps_alive() == 0:
		_wave_cleared()
	elif not _wave_running and wave < WAVES.size():
		_next_wave_in -= delta
		hud.set_counter("next", "Next wave in", "%d s" % ceili(_next_wave_in))
		if _next_wave_in <= 0.0:
			start_wave()


func _unhandled_input(event: InputEvent) -> void:
	if not playing:
		super(event) # the title card
		return
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		select(_pad_at(get_global_mouse_position()))
	elif event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_RIGHT:
		select(-1)
	elif event is InputEventKey and event.pressed and not event.echo and event.physical_keycode == KEY_SPACE:
		if not _wave_running and wave < WAVES.size():
			gold += ceili(_next_wave_in) # a bonus for the courage
			start_wave()


# ---------------------------------------------------------------- waves
## Sends the next wave now.
func start_wave() -> void:
	if _wave_running or wave >= WAVES.size():
		return
	wave += 1
	_wave_running = true
	hud.set_counter("next", "Next wave in", "-")
	var boss_wave := wave == WAVES.size()
	hud.announce("FINAL WAVE" if boss_wave else "WAVE %d" % wave, Color(1.0, 0.35, 0.5) if boss_wave else Color(1.0, 0.8, 0.3))
	factory.play_sound(SND_BOSS if boss_wave else SND_WAVE, Vector2.ZERO)
	for group: Array in WAVES[wave - 1]:
		for i in group[1]:
			_to_spawn.append([group[0], group[2] if not _to_spawn.is_empty() or i > 0 else 0.0])
	_show_stats()


func _spawn_creep(type: String) -> Creep:
	var creep := Creep.new()
	creep.setup(type, 1.0 + 0.2 * (wave - 1))
	creep.died.connect(_on_creep_died)
	creep.escaped.connect(_on_creep_escaped)
	path.add_child(creep)
	creep.reset_physics_interpolation() # it starts at the road's first point
	return creep


func creeps_alive() -> int:
	return get_tree().get_nodes_in_group(&"creep").size() if is_inside_tree() else 0


func _on_creep_died(creep: Creep) -> void:
	gold += creep.gold
	add_score(creep.gold * 10)
	FX.explosion(factory, creep.global_position, 2 if creep.type == "titan" else 0)
	_show_stats()


func _on_creep_escaped(creep: Creep) -> void:
	lives = maxi(lives - (5 if creep.type == "titan" else 1), 0)
	Juice.shake(self, 0.35)
	_show_stats()
	if lives == 0 and not over:
		for tower: Node2D in towers.values():
			tower.set_physics_process(false)
			tower.weapon.shooting_enabled = false
		lose("The core fell on wave %d." % wave)


func _wave_cleared() -> void:
	_wave_running = false
	if wave >= WAVES.size():
		add_score(lives * 100)
		win("All %d waves stopped with %d lives left." % [WAVES.size(), lives])
		return
	gold += 40 + wave * 10
	_next_wave_in = 8.0
	_show_stats()


# ---------------------------------------------------------------- towers
## Builds a tower on a free pad. False (and a buzz) when it cannot.
func build(pad: int, kind: String) -> bool:
	if towers.has(pad) or pad < 0 or pad >= _pads.size() or gold < _catalog[kind][1] or over:
		factory.play_sound(SND_ERROR, Vector2.ZERO)
		return false
	var tower: Node2D = TOWERS[kind].instantiate()
	gold -= tower.cost
	tower.position = _pads[pad].position
	$Towers.add_child(tower)
	towers[pad] = tower
	factory.play_sound(SND_BUILD, tower.position)
	factory.spawn_layer_effect(FX.SHOCKWAVE, Transform2D(0.0, tower.position))
	_show_stats()
	select(pad)
	return true


func upgrade(pad: int) -> bool:
	var tower: Node2D = towers.get(pad)
	if tower == null or tower.tier >= 3 or gold < tower.upgrade_cost():
		factory.play_sound(SND_ERROR, Vector2.ZERO)
		return false
	gold -= tower.upgrade_cost()
	tower.upgrade()
	factory.play_sound(SND_UPGRADE, tower.position)
	_show_stats()
	select(pad)
	return true


func sell(pad: int) -> bool:
	var tower: Node2D = towers.get(pad)
	if tower == null:
		return false
	gold += tower.sell_value()
	factory.play_sound(SND_SELL, tower.position)
	towers.erase(pad)
	tower.queue_free() # its bullets and beams go with it (orphan policies of the weapon)
	_show_stats()
	select(-1)
	return true


# ---------------------------------------------------------------- the build menu
func select(pad: int) -> void:
	selected = pad
	for i in _pads.size():
		_pads[i].texture = PAD_SELECTED if i == pad else PAD
	for child in _menu_row.get_children():
		child.queue_free()
	_menu.visible = pad >= 0
	if pad < 0:
		return
	if towers.has(pad):
		var tower: Node2D = towers[pad]
		_menu_text.text = "%s  tier %d      damage %d   every %.2f s   range %d" % [tower.display_name, tower.tier, tower.damage[tower.tier - 1], tower.interval[tower.tier - 1], tower.range_px]
		if tower.tier < 3:
			_menu_row.add_child(_button("Upgrade   %d" % tower.upgrade_cost(), upgrade.bind(pad), tower.upgrade_cost()))
		_menu_row.add_child(_button("Sell   +%d" % tower.sell_value(), sell.bind(pad), 0))
	else:
		_menu_text.text = "Build a tower"
		for kind: String in TOWERS:
			var b := _button("%s   %d" % [_catalog[kind][0], _catalog[kind][1]], build.bind(pad, kind), _catalog[kind][1])
			b.tooltip_text = _catalog[kind][2]
			_menu_row.add_child(b)


func _pad_at(at: Vector2) -> int:
	for i in _pads.size():
		if _pads[i].position.distance_to(at) <= PAD_RADIUS:
			return i
	return -1


func _build_menu() -> void:
	_menu = PanelContainer.new()
	_menu.theme = preload("res://shared/kit/ui/neon_theme.tres")
	_menu.set_anchors_preset(Control.PRESET_CENTER_BOTTOM)
	_menu.grow_horizontal = Control.GROW_DIRECTION_BOTH
	_menu.grow_vertical = Control.GROW_DIRECTION_BEGIN
	_menu.offset_bottom = -12
	var box := VBoxContainer.new()
	_menu_text = Label.new()
	_menu_text.horizontal_alignment = HORIZONTAL_ALIGNMENT_CENTER
	box.add_child(_menu_text)
	_menu_row = HBoxContainer.new()
	_menu_row.alignment = BoxContainer.ALIGNMENT_CENTER
	_menu_row.add_theme_constant_override(&"separation", 8)
	box.add_child(_menu_row)
	_menu.add_child(box)
	_menu.hide()
	hud.add_child(_menu)


func _button(text: String, action: Callable, cost: int) -> Button:
	var b := Button.new()
	b.text = text
	b.set_meta(&"cost", cost)
	b.disabled = gold < cost
	b.focus_mode = Control.FOCUS_NONE
	b.pressed.connect(action)
	return b


func _show_stats() -> void:
	hud.set_counter("gold", "Gold", gold)
	hud.set_counter("lives", "Lives", lives)
	hud.set_counter("wave", "Wave", "%d / %d" % [wave, WAVES.size()])
	hud.set_counter("score", "Score", score)
	# Prices may have become affordable: the buttons are updated in place
	# (rebuilding them would swallow a click that is half way through).
	if selected >= 0 and is_instance_valid(_menu) and _menu.visible:
		for b in _menu_row.get_children():
			if b is Button and b.has_meta(&"cost"):
				b.disabled = gold < int(b.get_meta(&"cost"))


# ---------------------------------------------------------------- the board
## The road is drawn from the Path2D's curve: a dark band with neon edges.
func _draw_road() -> void:
	var points := path.curve.get_baked_points()
	for look: Array in [[58.0, Color(0.25, 0.9, 1.0, 0.55)], [52.0, Color(0.03, 0.045, 0.1, 1.0)], [2.0, Color(0.25, 0.9, 1.0, 0.18)]]:
		var line := Line2D.new()
		line.points = points
		line.width = look[0]
		line.default_color = look[1]
		line.joint_mode = Line2D.LINE_JOINT_ROUND
		line.begin_cap_mode = Line2D.LINE_CAP_ROUND
		line.end_cap_mode = Line2D.LINE_CAP_ROUND
		$Board.add_child(line)


## The range of the selected tower (or of the pad's future tower).
func _draw_range() -> void:
	if selected < 0 or selected >= _pads.size():
		return
	var reach: float = towers[selected].range_px if towers.has(selected) else 190.0
	_ring.draw_circle(_pads[selected].position, reach, Color(0.4, 1.0, 0.7, 0.05))
	_ring.draw_arc(_pads[selected].position, reach, 0.0, TAU, 96, Color(0.4, 1.0, 0.7, 0.6), 1.5, true)
