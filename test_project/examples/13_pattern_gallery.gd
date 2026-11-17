extends "res://examples/common/example.gd"
## Every pattern source of a spawner, one after another. Left / Right step
## through them, Space pauses the tour. Each entry only sets pattern_source
## and a few knobs: the same values you would type in the inspector's
## Patterns group. The dotted preview is the spawner's own (Preview group).

## name, pattern source, bullets, knobs
const PATTERNS := [
	["Ring", BulletSpawner2D.PATTERN_FROM_HELPER_RING, 24, {"helper_ring_radius": 60.0}],
	["Fan", BulletSpawner2D.PATTERN_FROM_HELPER_FAN, 9, {"helper_fan_spread": 1.6, "helper_fan_direction_angle": PI / 2}],
	["Spiral", BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL, 30, {"helper_spiral_start_radius": 20.0, "helper_spiral_radius_step": 5.0, "helper_spiral_angle_step": 0.45}],
	["Multi spiral", BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, 40, {"helper_multispiral_arms": 4, "helper_multispiral_radius_step": 7.0}],
	["Flower", BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, 60, {"helper_flower_radius": 120.0, "helper_flower_petals": 6}],
	["Rose", BulletSpawner2D.PATTERN_FROM_HELPER_ROSE, 70, {"helper_rose_petals": 5, "helper_rose_radius": 130.0}],
	["Star", BulletSpawner2D.PATTERN_FROM_HELPER_STAR, 50, {"helper_star_points": 5, "helper_star_outer_radius": 130.0, "helper_star_inner_radius": 55.0}],
	["Heart", BulletSpawner2D.PATTERN_FROM_HELPER_HEART, 44, {"helper_heart_size": 110.0}],
	["Polygon", BulletSpawner2D.PATTERN_FROM_HELPER_POLYGON, 36, {"helper_polygon_vertices": 6, "helper_polygon_radius": 110.0}],
	["Square", BulletSpawner2D.PATTERN_FROM_HELPER_SQUARE, 40, {"helper_square_size": 190.0}],
	["Triangle", BulletSpawner2D.PATTERN_FROM_HELPER_TRIANGLE, 36, {"helper_triangle_size_a": 220.0}],
	["Diamond", BulletSpawner2D.PATTERN_FROM_HELPER_DIAMOND, 36, {"helper_diamond_diagonal_x": 180.0, "helper_diamond_diagonal_y": 260.0}],
	["Ellipse", BulletSpawner2D.PATTERN_FROM_HELPER_ELLIPSE, 40, {"helper_ellipse_radius_x": 160.0, "helper_ellipse_radius_y": 80.0}],
	["Lissajous", BulletSpawner2D.PATTERN_FROM_HELPER_LISSAJOUS, 80, {"helper_lissajous_size_x": 150.0, "helper_lissajous_size_y": 110.0}],
	["Cross", BulletSpawner2D.PATTERN_FROM_HELPER_CROSS, 32, {"helper_cross_arm_count": 4, "helper_cross_arm_length": 130.0}],
	["Lattice", BulletSpawner2D.PATTERN_FROM_HELPER_LATTICE, 48, {"helper_lattice_columns": 8, "helper_lattice_rows": 6}],
	["Wave", BulletSpawner2D.PATTERN_FROM_HELPER_WAVE, 30, {"helper_wave_width": 420.0, "helper_wave_amplitude": 50.0, "helper_wave_waves": 2.0}],
	["Scatter", BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER, 40, {"helper_scatter_burst_radius": 110.0, "helper_scatter_seed": 7}],
]
const TOUR_SEC := 2.6

var index := 0
var touring := true
var _next_in := TOUR_SEC
var _defaults := {}
@onready var spawner: BulletSpawner2D = $Spawner
@onready var gradient: Gradient = spawner.bullet_color_gradient


func _ready() -> void:
	super()
	hud.set_hint("Left / Right  previous / next pattern      Space  pause the tour")
	for entry: Array in PATTERNS: # remember the knobs' defaults: every pattern starts clean
		for key: String in entry[3]:
			_defaults[key] = spawner.get(key)
	show_pattern(0)


func _process(delta: float) -> void:
	if touring:
		_next_in -= delta
		if _next_in <= 0.0:
			show_pattern(index + 1)


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if not event.pressed or event.echo:
		return
	match event.physical_keycode:
		KEY_RIGHT, KEY_D:
			show_pattern(index + 1)
		KEY_LEFT, KEY_A:
			show_pattern(index - 1)
		KEY_SPACE:
			touring = not touring


func show_pattern(new_index: int) -> void:
	index = posmod(new_index, PATTERNS.size())
	_next_in = TOUR_SEC
	var entry: Array = PATTERNS[index]
	for key: String in _defaults:
		spawner.set(key, _defaults[key])
	spawner.pattern_source = entry[1]
	spawner.helper_bullets_amount = entry[2]
	for key: String in entry[3]:
		spawner.set(key, entry[3][key])
	spawner.shoot_once() # show it at once, then the spawner's own interval repeats it
	hud.set_counter("pattern", "%d / %d" % [index + 1, PATTERNS.size()], entry[0])
