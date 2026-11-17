extends "res://examples/games/common/shooter.gd"
## Starfall: a bullet hell in three stages. Each stage is a few waves of
## small ships and a boss; everything below is data for the shared shooter
## code (examples/games/common): the stage timeline and three boss
## definitions. A boss attack is a Dictionary of BulletSpawner2D properties,
## exactly what you would set in the inspector.
## Graze bullets for score, bomb (B) when cornered: bullets become gems.

const DOWN := PI / 2

static var WARDEN := {
	"name": "WARDEN", "frames": "boss_warden", "scale": 0.36, "radius": 58.0, "hp": 700, "color": Color(1.0, 0.25, 0.6),
	"phases": [
		{"title": "WARDEN", "below": 1.0, "color": Color(1.0, 0.3, 0.6), "switch_sec": 5.0, "attacks": [
			{"bullets": ["orb_magenta", 160.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 20, "helper_ring_radius": 46.0,
				"shoot_interval_sec": 0.5, "spin_enabled": true, "spin_speed_deg_per_sec": 55.0}},
			{"bullets": ["dart_amber", 230.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, "helper_bullets_amount": 5, "helper_aimed_spread": 0.7,
				"shoot_interval_sec": 0.9, "burst_enabled": true, "burst_count": 3, "burst_interval_sec": 0.1}},
		]},
		{"title": "PETAL STORM", "below": 0.5, "color": Color(1.0, 0.6, 0.9), "switch_sec": 5.0, "sway_speed": 0.9, "attacks": [
			{"bullets": ["rice_white", 150.0, {"texture_size": Vector2(42, 42)}], "colors": [Color(1.0, 0.3, 0.6), Color(1.0, 0.85, 0.4)],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER, "helper_bullets_amount": 36, "helper_flower_petals": 6, "helper_flower_radius": 60.0,
				"shoot_interval_sec": 0.75, "spin_enabled": true, "spin_speed_deg_per_sec": 30.0}},
			{"bullets": ["orb_magenta", 190.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, "helper_bullets_amount": 4, "helper_multispiral_arms": 4,
				"shoot_interval_sec": 0.1, "spin_enabled": true, "spin_speed_deg_per_sec": 120.0}},
		]},
	],
}

static var HIVE := {
	"name": "HIVE", "frames": "boss_hive", "scale": 0.36, "radius": 56.0, "hp": 900, "color": Color(0.3, 1.0, 0.55),
	"phases": [
		{"title": "HIVE", "below": 1.0, "color": Color(0.35, 1.0, 0.6), "switch_sec": 6.0, "attacks": [
			# Carriers: slow orbs that fire rings of needles (emitter bullets).
			{"bullets": ["big_green", 80.0, {"texture_size": Vector2(72, 72), "radius": 12.0}],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 5, "helper_ring_radius": 50.0, "shoot_interval_sec": 2.4,
				"spin_enabled": true, "spin_speed_deg_per_sec": 22.0},
				"emitter": {"bullets": ["needle_green", 210.0, {"radius": 4.0, "max_life_time": 2.6}], "interval": 0.55,
					"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 6, "helper_ring_radius": 8.0}}},
			{"bullets": ["orb_amber", 170.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL, "helper_bullets_amount": 8, "shoot_interval_sec": 0.14,
				"spin_enabled": true, "spin_speed_deg_per_sec": 140.0}},
		]},
		{"title": "THE SWARM", "below": 0.5, "color": Color(0.8, 1.0, 0.3), "switch_sec": 6.0, "sway_speed": 0.8, "attacks": [
			# A homing flock: it arrives as a cloud (flock_enabled + homing).
			{"bullets": ["dart_green", 170.0, {"max_life_time": 6.0, "homing_take_control_of_texture_rotation": true}],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_SCATTER, "helper_bullets_amount": 16, "helper_scatter_burst_radius": 60.0, "shoot_interval_sec": 1.2,
				"homing_enabled": true, "homing_node_group": &"player", "homing_smoothing": 1.4, "homing_take_control_of_texture_rotation": true,
				"flock_enabled": true, "max_live_bullets": 120}},
			{"bullets": ["star_amber", 150.0, {"texture_size": Vector2(42, 42)}], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_STAR, "helper_bullets_amount": 40,
				"helper_star_outer_radius": 70.0, "helper_star_inner_radius": 30.0, "shoot_interval_sec": 0.9, "spin_enabled": true, "spin_speed_deg_per_sec": 45.0}},
		]},
	],
}

static var SOVEREIGN := {
	"name": "SOVEREIGN", "frames": "boss_sovereign", "scale": 0.38, "radius": 60.0, "hp": 1200, "color": Color(0.7, 0.45, 1.0),
	"phases": [
		{"title": "SOVEREIGN", "below": 1.0, "color": Color(0.7, 0.5, 1.0), "switch_sec": 5.5, "attacks": [
			{"bullets": ["orb_violet", 170.0], "laser": {"shoot_interval_sec": 3.4, "helper_bullets_amount": 1},
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 16, "helper_ring_radius": 46.0, "shoot_interval_sec": 0.7,
				"spin_enabled": true, "spin_speed_deg_per_sec": 40.0}},
			{"bullets": ["shard_violet", 200.0], "gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_COUNTER_SPIRAL, "helper_bullets_amount": 6,
				"helper_counter_spiral_arms": 3, "shoot_interval_sec": 0.12, "spin_enabled": true, "spin_speed_deg_per_sec": 80.0}},
		]},
		{"title": "CROSSFIRE", "below": 0.66, "color": Color(1.0, 0.4, 0.9), "switch_sec": 5.0, "sway_speed": 0.8, "attacks": [
			{"bullets": ["dart_magenta", 240.0], "laser": {"shoot_interval_sec": 3.0, "helper_bullets_amount": 3, "helper_fan_spread": 1.6},
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, "helper_bullets_amount": 7, "helper_aimed_spread": 0.9, "shoot_interval_sec": 0.8,
				"burst_enabled": true, "burst_count": 3, "burst_interval_sec": 0.09}},
			{"bullets": ["rice_white", 160.0, {"texture_size": Vector2(42, 42)}], "colors": [Color(0.6, 0.4, 1.0), Color(1.0, 0.3, 0.6)],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_ROSE, "helper_bullets_amount": 50, "helper_rose_petals": 5, "helper_rose_radius": 70.0,
				"shoot_interval_sec": 0.9, "spin_enabled": true, "spin_speed_deg_per_sec": 35.0}},
		]},
		{"title": "RAGE", "below": 0.33, "color": Color(1.0, 0.25, 0.2), "switch_sec": 4.0, "sway_speed": 1.2, "rage": true, "attacks": [
			{"bullets": ["orb_red", 210.0], "laser": {"shoot_interval_sec": 2.6, "helper_bullets_amount": 3, "helper_fan_spread": 1.2},
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, "helper_bullets_amount": 5, "helper_multispiral_arms": 5, "shoot_interval_sec": 0.08,
				"spin_enabled": true, "spin_speed_deg_per_sec": 170.0}},
			{"bullets": ["big_red", 120.0, {"texture_size": Vector2(70, 70), "radius": 12.0}],
				"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 8, "helper_ring_radius": 50.0, "shoot_interval_sec": 1.2,
				"spin_enabled": true, "spin_speed_deg_per_sec": 30.0},
				"emitter": {"bullets": ["needle_red", 230.0, {"radius": 4.0, "max_life_time": 2.4}], "interval": 0.5,
					"gun": {"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 5, "helper_ring_radius": 8.0}}},
		]},
	],
}

var stage := 1


func start_game() -> void:
	run_timeline(_stage_one() + _stage_two() + _stage_three())


func enemy_health_scale() -> float:
	return 1.0 + 0.35 * (stage - 1)


func on_step(step: Array) -> void:
	if step[1] == "stage":
		stage = step[2]
		hud.set_counter("stage", "Stage", "%d / 3" % stage)
		hud.announce("STAGE %d" % stage, Color(0.5, 1.0, 1.0), 1.2)


func _stage_one() -> Array:
	return [
		[0.5, "stage", 1],
		[2.0, "enemy", "drone", 200, 260, 140, 6.0], [0.3, "enemy", "drone", 950, 890, 140, 6.0],
		[2.5, "enemy", "drone", 400, 440, 200, 6.0], [0.3, "enemy", "drone", 750, 710, 200, 6.0],
		[3.0, "enemy", "fighter", 576, 576, 150, 7.0],
		[2.0, "enemy", "drone", 150, 180, 110, 5.0], [0.2, "enemy", "drone", 1000, 970, 110, 5.0],
		[1.0, "clear"],
		[1.0, "enemy", "fighter", 300, 340, 140, 7.0], [0.4, "enemy", "fighter", 850, 810, 140, 7.0],
		[2.0, "enemy", "bomber", 576, 576, 110, 8.0],
		[1.0, "clear"],
		[1.5, "boss", WARDEN], [1.0, "clear"],
	]


func _stage_two() -> Array:
	return [
		[2.5, "stage", 2],
		[2.0, "enemy", "lancer", 250, 250, 120, 6.0], [0.3, "enemy", "lancer", 900, 900, 120, 6.0],
		[1.5, "enemy", "drone", 420, 460, 210, 6.0], [0.2, "enemy", "drone", 576, 576, 240, 6.0], [0.2, "enemy", "drone", 730, 690, 210, 6.0],
		[3.0, "enemy", "bomber", 330, 360, 120, 8.0], [0.5, "enemy", "bomber", 820, 790, 120, 8.0],
		[1.0, "clear"],
		[1.0, "enemy", "fighter", 200, 230, 130, 7.0], [0.3, "enemy", "fighter", 576, 576, 100, 7.0], [0.3, "enemy", "fighter", 950, 920, 130, 7.0],
		[2.0, "enemy", "lancer", 400, 400, 220, 6.0], [0.3, "enemy", "lancer", 750, 750, 220, 6.0],
		[1.0, "clear"],
		[1.5, "boss", HIVE], [1.0, "clear"],
	]


func _stage_three() -> Array:
	return [
		[2.5, "stage", 3],
		[2.0, "enemy", "bomber", 576, 576, 110, 9.0],
		[0.8, "enemy", "lancer", 200, 220, 160, 7.0], [0.2, "enemy", "lancer", 950, 930, 160, 7.0],
		[2.0, "enemy", "fighter", 350, 380, 220, 7.0], [0.2, "enemy", "fighter", 800, 770, 220, 7.0],
		[2.5, "enemy", "drone", 150, 170, 100, 6.0], [0.15, "enemy", "drone", 290, 310, 130, 6.0], [0.15, "enemy", "drone", 860, 840, 130, 6.0],
		[0.15, "enemy", "drone", 1000, 980, 100, 6.0],
		[1.0, "clear"],
		[1.5, "boss", SOVEREIGN], [1.0, "clear"],
		[2.5, "win", "Three bosses down."],
	]
