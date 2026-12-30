extends "res://examples/games/common/game.gd"
## Neon Bastion: a tower defense on the plugin. Everything is a scene:
## - creeps/ walk the Road (a Path2D); their hurtboxes are in the group "creep";
## - towers/ are spawners that find that group: aimed bullets, homing
##   missiles that split, a tracking laser, a mortar whose shells burst into
##   rings, a shield of orbiting orbs;
## - the Waves node lists every wave and its creep groups;
## - the board (Pads, Road, RangeRing) and the BuildMenu are nodes.
## This script is the game around them: gold, lives, waves, building.
## Click a pad to build, click a tower to upgrade or sell. Space sends the
## next wave early.

const SND_BUILD := preload("res://shared/kit/sounds/build.tres")
const SND_UPGRADE := preload("res://shared/kit/sounds/upgrade.tres")
const SND_SELL := preload("res://shared/kit/sounds/sell.tres")
const SND_ERROR := preload("res://shared/kit/sounds/ui_error.tres")
const SND_WAVE := preload("res://shared/kit/sounds/wave_start.tres")
const SND_BOSS := preload("res://shared/kit/sounds/boss_warning.tres")

## The towers a pad can get, in the build menu's order.
@export var tower_scenes: Array[PackedScene] = []
@export var gold := 260
@export var lives := 20
## The pause before the first wave and between two waves.
@export var first_wave_in_sec := 6.0
@export var wave_break_sec := 8.0
## Creeps of wave n have 1 + (n - 1) x this of their health.
@export var health_per_wave := 0.2
## The reach the range ring shows on an empty pad.
@export var default_range_px := 190.0

var wave := 0 # the wave being fought (1-based), 0 before the first
var wave_running := false
var selected := -1
var next_wave_in := 0.0
var _to_spawn: Array[Array] = [] # [creep scene, seconds until it enters]
var _catalog: Array[Dictionary] = [] # {kind, name, cost, about, scene}, read once from the tower scenes
@onready var pads: Array[Node] = $Pads.get_children()
@onready var road: Path2D = $Road
@onready var waves: Array[Node] = $Waves.get_children()
@onready var range_ring: Node2D = $RangeRing
@onready var build_menu: PanelContainer = $HUD/BuildMenu


func _ready() -> void:
	super()
	next_wave_in = first_wave_in_sec
	for scene in tower_scenes:
		var sample: Node2D = scene.instantiate()
		var icon: Texture2D = sample.heads[0] if not sample.heads.is_empty() else null
		_catalog.append({kind = scene.resource_path.get_file().get_basename(), name = sample.display_name, cost = sample.cost, about = sample.about, icon = icon, scene = scene})
		sample.free()
	build_menu.build_pressed.connect(func(kind: String) -> void: build(selected, kind))
	build_menu.upgrade_pressed.connect(func() -> void: upgrade(selected))
	build_menu.sell_pressed.connect(func() -> void: sell(selected))
	_show_stats()


func start_game() -> void:
	hud.announce("DEFEND THE CORE", Color(0.949, 0.906, 0.812))


func _process(delta: float) -> void:
	if not playing:
		return
	# Creeps of the running wave enter one by one.
	if not _to_spawn.is_empty():
		_to_spawn[0][1] -= delta
		while not _to_spawn.is_empty() and _to_spawn[0][1] <= 0.0:
			var carry: float = _to_spawn[0][1]
			spawn_creep(_to_spawn.pop_front()[0])
			if not _to_spawn.is_empty():
				_to_spawn[0][1] += carry
	elif wave_running and creeps_alive() == 0:
		_wave_cleared()
	elif not wave_running and wave < waves.size():
		next_wave_in -= delta
		hud.set_counter("next", "Next wave in", "%d s" % ceili(next_wave_in))
		if next_wave_in <= 0.0:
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
		if not wave_running and wave < waves.size():
			gold += ceili(next_wave_in) # a bonus for the courage
			start_wave()


# ---------------------------------------------------------------- waves
## Sends the next wave now.
func start_wave() -> void:
	if wave_running or wave >= waves.size():
		return
	wave += 1
	wave_running = true
	hud.remove_counter("next")
	var current: Node = waves[wave - 1]
	hud.announce("FINAL WAVE" if current.final else "WAVE %d" % wave, Color(0.9, 0.26, 0.26) if current.final else Color(0.83, 0.81, 0.66))
	factory.play_sound(SND_BOSS if current.final else SND_WAVE, Vector2.ZERO)
	for group: Node in current.get_children():
		for i in group.count:
			_to_spawn.append([group.creep, group.interval_sec if not _to_spawn.is_empty() or i > 0 else 0.0])
	_show_stats()


## Puts a creep at the start of the road, as tough as the current wave makes it.
func spawn_creep(scene: PackedScene) -> PathFollow2D:
	var creep: PathFollow2D = scene.instantiate()
	creep.died.connect(_on_creep_died)
	creep.escaped.connect(_on_creep_escaped)
	road.add_child(creep)
	creep.scale_health(1.0 + health_per_wave * maxi(wave - 1, 0))
	creep.reset_physics_interpolation() # it starts at the road's first point
	return creep


func creeps_alive() -> int:
	return get_tree().get_nodes_in_group(&"creep").size() if is_inside_tree() else 0


func _on_creep_died(creep: PathFollow2D) -> void:
	gold += creep.gold
	add_score(creep.gold * 10)
	_show_stats()


func _on_creep_escaped(creep: PathFollow2D) -> void:
	lives = maxi(lives - creep.core_damage, 0)
	Juice.shake(self, 0.35)
	_show_stats()
	if lives == 0 and not over:
		for pad: Node in pads:
			if pad.tower != null:
				pad.tower.set_physics_process(false)
				pad.tower.weapon.shooting_enabled = false
		lose("The core fell on wave %d." % wave)


func _wave_cleared() -> void:
	wave_running = false
	if wave >= waves.size():
		add_score(lives * 100)
		win("All %d waves stopped with %d lives left." % [waves.size(), lives])
		return
	gold += 40 + wave * 10
	next_wave_in = wave_break_sec
	_show_stats()


# ---------------------------------------------------------------- towers
func tower_on(pad: int) -> Node2D:
	return pads[pad].tower if pad >= 0 and pad < pads.size() else null


## Builds a tower (`kind` = its scene's file name) on a free pad. False (and a
## buzz) when it cannot.
func build(pad: int, kind: String) -> bool:
	var entry := _entry(kind)
	if pad < 0 or pad >= pads.size() or tower_on(pad) != null or entry.is_empty() or gold < entry.cost or over:
		factory.play_sound(SND_ERROR, Vector2.ZERO)
		return false
	var tower: Node2D = entry.scene.instantiate()
	gold -= tower.cost
	tower.position = pads[pad].position
	$Towers.add_child(tower)
	pads[pad].tower = tower
	factory.play_sound(SND_BUILD, tower.position)
	factory.spawn_layer_effect(FX.SHOCKWAVE, Transform2D(0.0, tower.position))
	_show_stats()
	select(pad)
	return true


func upgrade(pad: int) -> bool:
	var tower := tower_on(pad)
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
	var tower := tower_on(pad)
	if tower == null:
		return false
	gold += tower.sell_value()
	factory.play_sound(SND_SELL, tower.position)
	pads[pad].tower = null
	tower.queue_free() # its bullets and beams go with it (orphan policies of the weapon)
	_show_stats()
	select(-1)
	return true


## Selects a pad (-1: none): lights it, shows the reach and the menu.
func select(pad: int) -> void:
	selected = pad
	for i in pads.size():
		pads[i].selected = i == pad
	if pad < 0:
		build_menu.hide()
		range_ring.hide()
		return
	var tower := tower_on(pad)
	range_ring.show_around(pads[pad].position, tower.range_px if tower != null else default_range_px)
	if tower != null:
		build_menu.show_tower(tower, gold)
	else:
		build_menu.show_build_choices(_catalog, gold)


func _entry(kind: String) -> Dictionary:
	for entry in _catalog:
		if entry.kind == kind:
			return entry
	return {}


func _pad_at(at: Vector2) -> int:
	for i in pads.size():
		if pads[i].contains(at):
			return i
	return -1


func _show_stats() -> void:
	hud.set_counter("gold", "Gold", gold)
	hud.set_counter("lives", "Lives", lives)
	hud.set_counter("wave", "Wave", "%d / %d" % [wave, waves.size()])
	hud.set_counter("score", "Score", score)
	build_menu.update_gold(gold)
