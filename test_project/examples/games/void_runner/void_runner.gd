extends "res://examples/games/common/shooter.gd"
## Void Runner: a scrolling shmup. Formations sweep in along curves, amber
## carriers drop power-ups that upgrade your guns (the player's weapon
## spawners: more bolts, then homing missiles and a spread firing along),
## a mid-boss guards the halfway point and a final boss the end.
## The stage is data again: a timeline of formations and two boss definitions.

const PowerUp := preload("res://examples/games/void_runner/power_up.gd")
const MAX_POWER := 5
## Formation paths: points a smooth curve is drawn through.
const PATHS := {
	"sweep_right": [Vector2(-60, 80), Vector2(300, 180), Vector2(700, 140), Vector2(1220, 300)],
	"sweep_left": [Vector2(1210, 80), Vector2(850, 180), Vector2(450, 140), Vector2(-70, 300)],
	"dive_left": [Vector2(200, -60), Vector2(240, 260), Vector2(480, 330), Vector2(520, -70)],
	"dive_right": [Vector2(950, -60), Vector2(910, 260), Vector2(670, 330), Vector2(630, -70)],
	"loop": [Vector2(-60, 200), Vector2(400, 120), Vector2(760, 260), Vector2(576, 380), Vector2(390, 260), Vector2(750, 120), Vector2(1220, 200)],
}

static var GATEKEEPER := {
	"name": "GATEKEEPER", "frames": "boss_warden", "scale": 0.36, "radius": 58.0, "hp": 650, "color": Color(1.0, 0.25, 0.6),
	"phases": [
		{"title": "GATEKEEPER", "below": 1.0, "color": Color(1.0, 0.3, 0.6), "switch_sec": 4.5, "attacks": [
			{"bullets": ["shard_magenta", 190.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_FAN, "helper_bullets_amount": 9, "helper_fan_spread": 2.2,
				"helper_fan_direction_angle": PI / 2, "shoot_interval_sec": 0.5, "spin_enabled": true, "spin_mode": 1, "spin_amplitude_deg": 25.0, "spin_frequency_hz": 0.5}},
			{"bullets": ["orb_magenta", 170.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 22, "helper_ring_radius": 46.0,
				"shoot_interval_sec": 0.55, "spin_enabled": true, "spin_speed_deg_per_sec": 50.0}},
		]},
		{"title": "LOCKDOWN", "below": 0.45, "color": Color(1.0, 0.6, 0.3), "switch_sec": 4.5, "sway_speed": 0.9, "attacks": [
			{"bullets": ["dart_amber", 240.0], "laser": {"shoot_interval_sec": 3.2, "helper_bullets_amount": 2, "helper_fan_spread": 1.4},
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, "helper_bullets_amount": 5, "helper_aimed_spread": 0.8, "shoot_interval_sec": 0.8,
				"burst_enabled": true, "burst_count": 3, "burst_interval_sec": 0.1}},
		]},
	],
}

static var DREADNOUGHT := {
	"name": "DREADNOUGHT", "frames": "boss_sovereign", "scale": 0.38, "radius": 60.0, "hp": 1000, "color": Color(0.7, 0.45, 1.0),
	"phases": [
		{"title": "DREADNOUGHT", "below": 1.0, "color": Color(0.7, 0.5, 1.0), "switch_sec": 5.0, "attacks": [
			{"bullets": ["orb_violet", 180.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, "helper_bullets_amount": 3,
				"helper_multispiral_arms": 3, "shoot_interval_sec": 0.11, "spin_enabled": true, "spin_speed_deg_per_sec": 110.0}},
			{"bullets": ["rice_white", 160.0, {"texture_size": Vector2(42, 42)}], "colors": [Color(0.5, 0.8, 1.0), Color(0.8, 0.4, 1.0)],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_WAVE, "helper_bullets_amount": 22, "helper_wave_width": 900.0,
				"helper_wave_amplitude": 40.0, "helper_wave_waves": 3.0, "helper_wave_direction": Vector2.DOWN, "shoot_interval_sec": 0.8}},
		]},
		{"title": "BROADSIDE", "below": 0.6, "color": Color(1.0, 0.4, 0.9), "switch_sec": 5.0, "sway_speed": 0.8, "attacks": [
			{"bullets": ["big_violet", 100.0, {"texture_size": Vector2(70, 70), "radius": 12.0}],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_FAN, "helper_bullets_amount": 5, "helper_fan_spread": 2.0, "helper_fan_direction_angle": PI / 2,
				"shoot_interval_sec": 1.8},
				"emitter": {"bullets": ["needle_cyan", 220.0, {"radius": 4.0, "max_life_time": 2.4}], "interval": 0.5,
					"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 6, "helper_ring_radius": 8.0}}},
			{"bullets": ["dart_magenta", 230.0], "laser": {"shoot_interval_sec": 2.8, "helper_bullets_amount": 3, "helper_fan_spread": 1.5},
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, "helper_bullets_amount": 7, "helper_aimed_spread": 1.0, "shoot_interval_sec": 0.9}},
		]},
		{"title": "MELTDOWN", "below": 0.25, "color": Color(1.0, 0.25, 0.2), "switch_sec": 4.0, "sway_speed": 1.2, "rage": true, "attacks": [
			{"bullets": ["orb_red", 220.0], "laser": {"shoot_interval_sec": 2.4, "helper_bullets_amount": 3, "helper_fan_spread": 1.2},
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_COUNTER_SPIRAL, "helper_bullets_amount": 8, "helper_counter_spiral_arms": 4,
				"shoot_interval_sec": 0.1, "spin_enabled": true, "spin_speed_deg_per_sec": 120.0}},
		]},
	],
}

var power := 1
var _curves := {}


func _ready() -> void:
	super()
	player.weapon_keys_locked = true # the guns come from power-ups here
	hud.set_weapons([])
	hud.set_hint("WASD  move      Shift  focus      Space  fire      B  bomb      P  pause")
	hud.set_counter("power", "Power", "1 / %d" % MAX_POWER)
	for path_name: String in PATHS:
		_curves[path_name] = _smooth_curve(PATHS[path_name])
	# The stage scrolls: this scene's own copy of the backdrop material drifts faster.
	var backdrop: ColorRect = $SpaceBackground/Backdrop
	backdrop.material = backdrop.material.duplicate()
	(backdrop.material as ShaderMaterial).set_shader_parameter(&"drift", Vector2(0.0, -70.0))
	_apply_power()


func start_game() -> void:
	run_timeline([
		[1.5, "banner", "SECTOR 1", Color(0.5, 1.0, 1.0)],
		[2.0, "formation", "drone", "sweep_right", 5, 70.0, 230.0],
		[3.5, "formation", "drone", "sweep_left", 5, 70.0, 230.0],
		[3.5, "formation", "fighter", "dive_left", 3, 110.0, 200.0],
		[1.0, "formation", "fighter", "dive_right", 3, 110.0, 200.0],
		[4.0, "formation", "drone", "loop", 7, 70.0, 250.0],
		[5.0, "enemy", "bomber", 576, 576, 120, 7.0],
		[1.0, "formation", "lancer", "sweep_right", 3, 120.0, 210.0],
		[1.0, "clear"],
		[1.0, "boss", GATEKEEPER], [1.0, "clear"],
		[2.5, "banner", "SECTOR 2", Color(0.5, 1.0, 1.0)],
		[2.0, "formation", "fighter", "sweep_left", 4, 100.0, 220.0],
		[1.5, "formation", "drone", "dive_left", 5, 60.0, 260.0],
		[1.5, "formation", "drone", "dive_right", 5, 60.0, 260.0],
		[3.5, "enemy", "bomber", 330, 360, 120, 7.0], [0.4, "enemy", "bomber", 820, 790, 120, 7.0],
		[2.0, "formation", "lancer", "loop", 5, 110.0, 230.0],
		[5.0, "formation", "fighter", "sweep_right", 5, 90.0, 230.0],
		[1.0, "clear"],
		[1.0, "boss", DREADNOUGHT], [1.0, "clear"],
		[2.5, "win", "The lane is clear."],
	])


func on_step(step: Array) -> void:
	if step[1] == "formation":
		spawn_formation(step[2], step[3], step[4], step[5], step[6])


## `count` ships of a type along a path, `gap` px apart. The last one is a
## carrier: it glows amber and drops a power-up. Keep gap * (count - 1) shorter
## than the path: ships further back wait at its start until their turn.
func spawn_formation(type: String, path_name: String, count: int, gap: float, speed: float) -> Array:
	var ships := []
	for i in count:
		var enemy := Enemy.create(type, 1.0)
		enemies.add_child(enemy)
		arm_graze(enemy.gun)
		enemy.died.connect(_on_enemy_died)
		enemy.follow(_curves[path_name], speed, -gap * i)
		if i == count - 1:
			enemy.carrier = true
			enemy.modulate = Color(1.8, 1.3, 0.6)
		ships.append(enemy)
	return ships


func on_enemy_died(enemy: Node2D) -> void:
	if enemy.carrier:
		var item := PowerUp.new()
		item.position = enemy.global_position
		item.collected.connect(power_up)
		add_child(item)
		item.reset_physics_interpolation()


## One level up: see _apply_power for what each level adds.
func power_up() -> void:
	add_score(500)
	factory.play_sound(SND_POWER, player.global_position)
	if power >= MAX_POWER:
		bombs += 1 # nothing left to upgrade: a bomb instead
		_show_stats()
		return
	power += 1
	_apply_power()
	hud.announce("POWER UP", Color(0.4, 1.0, 1.0), 0.4)


## The guns ARE the player's weapon spawners; a level only changes their
## properties and which of them fire together.
func _apply_power() -> void:
	var rapid: BulletSpawner2D = player.weapons[0]
	rapid.helper_bullets_amount = [2, 3, 3, 5, 5][power - 1]
	rapid.helper_fan_spread = [0.07, 0.14, 0.14, 0.3, 0.3][power - 1]
	rapid.shoot_interval_sec = [0.1, 0.095, 0.09, 0.085, 0.075][power - 1]
	player.extra_weapons.clear()
	if power >= 3:
		player.extra_weapons.append(2) # the Homing weapon fires along
	if power >= 5:
		player.extra_weapons.append(1) # and the Spread
	hud.set_counter("power", "Power", "%d / %d" % [power, MAX_POWER])


func player_hit() -> void:
	var before := lives
	super()
	if lives < before and power > 1 and not over: # a hit costs a power level
		power -= 1
		_apply_power()


## A Curve2D through the points with smooth handles (a quarter of the way to the neighbours).
func _smooth_curve(points: Array) -> Curve2D:
	var curve := Curve2D.new()
	for i in points.size():
		var before: Vector2 = points[maxi(i - 1, 0)]
		var after: Vector2 = points[mini(i + 1, points.size() - 1)]
		var handle := (after - before) * 0.25
		curve.add_point(points[i], -handle, handle)
	return curve
