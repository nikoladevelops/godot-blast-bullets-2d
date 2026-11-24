extends Node2D
## The test project's front door: the games, the feature examples and the
## test lab, one click each. Esc in any of them comes back here.
## The bullets behind the menu are a plain BulletSpawner2D (Backdrop/Spawner)
## that hits nothing: a rose pattern, colored from a gradient.

const THEME := preload("res://shared/kit/ui/neon_theme.tres")
const CLICK := preload("res://shared/sound/game/ui_click.wav")
const HOVER := preload("res://shared/sound/game/ui_hover.wav")

## section, title, scene, what it shows
const ENTRIES := [
	["GAMES", "Neon Bastion", "res://examples/games/neon_bastion/neon_bastion.tscn", "Tower defense: build and upgrade five towers against ten waves."],
	["GAMES", "Starfall", "res://examples/games/starfall/starfall.tscn", "Bullet hell: three bosses, graze for score, bombs turn bullets into gems."],
	["GAMES", "Void Runner", "res://examples/games/void_runner/void_runner.tscn", "Shmup: formations on curves, power-ups that upgrade your guns, two bosses."],
	["EXAMPLES", "01  Ring turret", "res://examples/01_ring_turret.tscn", "One spawner, set up in the inspector."],
	["EXAMPLES", "02  Homing", "res://examples/02_homing.tscn", "Bullets that chase the player or the cursor."],
	["EXAMPLES", "03  Graze score", "res://examples/03_graze_score.tscn", "Points for near misses."],
	["EXAMPLES", "04  Laser", "res://examples/04_laser.tscn", "A charging beam that sweeps."],
	["EXAMPLES", "05  Split", "res://examples/05_split.tscn", "Orbs that burst into smaller bullets, twice."],
	["EXAMPLES", "06  Boss phases", "res://examples/06_boss_phases.tscn", "A boss that changes its attack."],
	["EXAMPLES", "07  Player gun", "res://examples/07_player_gun.tscn", "One hit handler, damage data, a bomb."],
	["EXAMPLES", "08  Gem pickups", "res://examples/08_gem_pickups.tscn", "Bullets become pickups that fly to you."],
	["EXAMPLES", "09  Shmup boss", "res://examples/09_shmup_boss.tscn", "A complete three-phase fight."],
	["EXAMPLES", "10  Emitter bullets", "res://examples/10_emitter_bullets.tscn", "Bullets that fire another spawner's pattern."],
	["EXAMPLES", "11  Flocking swarm", "res://examples/11_flocking_swarm.tscn", "A homing swarm that behaves like a flock."],
	["EXAMPLES", "12  Bounce and sound", "res://examples/12_bounce_and_sound.tscn", "Ricochets with sparks and mixed sound."],
	["EXAMPLES", "13  Pattern gallery", "res://examples/13_pattern_gallery.tscn", "Every pattern source, one after another."],
	["EXAMPLES", "14  Curves and wobble", "res://examples/14_curves_and_wobble.tscn", "Motion shaped by curves, wobble and spin."],
	["EXAMPLES", "15  Time and bombs", "res://examples/15_time_and_bombs.tscn", "Slow motion, area clears, despawn bounds."],
	["EXAMPLES", "16  Bullet clash", "res://examples/16_bullet_clash.tscn", "Shots and beams cancel bullets; bullets bounce off bullets."],
	["TOOLS", "Stress test", "res://stress/stress_test.tscn", "Push the bullet count until the frame rate drops; collision shapes, overdrive gun."],
	["TOOLS", "Test lab", "res://benchmark_scene/benchmark.tscn", "Every feature live: counts, collision, pools, physics rates."],
]

var buttons: Array[Button] = []
var _info: Label
var _sound: AudioStreamPlayer


func _ready() -> void:
	get_tree().physics_interpolation = true # the backdrop bullets stay smooth above 60 Hz
	_sound = AudioStreamPlayer.new()
	_sound.volume_db = -12.0
	add_child(_sound)
	var layer := CanvasLayer.new()
	add_child(layer)
	var root := MarginContainer.new()
	root.theme = THEME
	root.set_anchors_preset(Control.PRESET_FULL_RECT)
	for side: String in ["left", "right"]:
		root.add_theme_constant_override("margin_" + side, 56)
	root.add_theme_constant_override(&"margin_top", 30)
	root.add_theme_constant_override(&"margin_bottom", 24)
	layer.add_child(root)
	var column := VBoxContainer.new()
	column.add_theme_constant_override(&"separation", 10)
	root.add_child(column)
	var title := _label("BlastBullets2D", 52)
	title.modulate = Color(0.55, 1.5, 1.8)
	column.add_child(title)
	column.add_child(_label("Games and examples made with the plugin. Open any scene in the editor to see how it is built.", 16, 0.7))
	var scroll := ScrollContainer.new()
	scroll.size_flags_vertical = Control.SIZE_EXPAND_FILL
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	scroll.follow_focus = true # keyboard / gamepad focus scrolls the card into view
	column.add_child(scroll)
	var list := VBoxContainer.new()
	list.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	list.add_theme_constant_override(&"separation", 8)
	scroll.add_child(list)
	var grid: GridContainer
	var section := ""
	for entry: Array in ENTRIES:
		if not ResourceLoader.exists(entry[2]):
			continue
		if entry[0] != section:
			section = entry[0]
			var head := _label(section, 18)
			head.modulate = Color(1.6, 0.55, 1.1)
			list.add_child(head)
			grid = GridContainer.new()
			grid.columns = 3
			grid.add_theme_constant_override(&"h_separation", 10)
			grid.add_theme_constant_override(&"v_separation", 10)
			list.add_child(grid)
		grid.add_child(_card(entry[1], entry[2], entry[3], section == "GAMES"))
	_info = _label("Click a card to play it.      In a scene:  Esc  back to this menu      R  restart      F2  live inspector", 14, 0.6)
	column.add_child(_info)
	if not buttons.is_empty():
		buttons[0].grab_focus.call_deferred()


func _card(title: String, scene: String, about: String, big: bool) -> Button:
	var button := Button.new()
	button.custom_minimum_size = Vector2(340, 92 if big else 64)
	button.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	button.set_meta(&"scene", scene)
	var box := VBoxContainer.new()
	box.set_anchors_preset(Control.PRESET_FULL_RECT)
	box.offset_left = 14
	box.offset_right = -14
	box.alignment = BoxContainer.ALIGNMENT_CENTER
	box.mouse_filter = Control.MOUSE_FILTER_IGNORE
	box.add_theme_constant_override(&"separation", 0)
	var head := _label(title, 24 if big else 17)
	if big:
		head.modulate = Color(1.3, 1.3, 1.3)
	box.add_child(head)
	var line := _label(about, 13, 0.65)
	line.autowrap_mode = TextServer.AUTOWRAP_WORD_SMART
	box.add_child(line)
	button.add_child(box)
	button.pressed.connect(open.bind(scene))
	button.mouse_entered.connect(_play.bind(HOVER))
	button.focus_entered.connect(_play.bind(HOVER))
	buttons.append(button)
	return button


## Opens a scene of the list (the cards call it).
func open(scene: String) -> void:
	_play(CLICK)
	get_tree().change_scene_to_file(scene)


func _play(stream: AudioStream) -> void:
	if _sound.is_inside_tree():
		_sound.stream = stream
		_sound.play()


func _label(text: String, size: int, alpha := 1.0) -> Label:
	var l := Label.new()
	l.text = text
	l.add_theme_font_size_override(&"font_size", size)
	l.modulate.a = alpha
	l.mouse_filter = Control.MOUSE_FILTER_IGNORE
	return l
