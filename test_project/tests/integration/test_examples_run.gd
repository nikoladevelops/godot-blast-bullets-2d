extends BlastTest
## Every scene in res://examples runs as shipped: it loads, puts bullets or
## lasers on screen within a few seconds, reports no error or warning and
## leaks nothing. Each runs in its own World2D (the harness keeps a factory of
## its own in the main world). The examples with a lesson to prove are also
## played: the weapons, the one-handler fight, the bomb, the phases, the fuel,
## the launcher, the sound keys.
## own process: long

const EXAMPLES_DIR := "res://examples"

## The example's own viewport: key events reach its _unhandled_input there
## (a SubViewport does not receive the main window's input).
var _viewport: SubViewport


func _example_scenes() -> Array:
	var out := []
	for file in DirAccess.get_files_at(EXAMPLES_DIR):
		if file.ends_with(".tscn"):
			out.append(EXAMPLES_DIR.path_join(file))
	out.sort()
	return out


func _play(path: String) -> Node:
	H.audio_used = true # the examples play sounds: drain headless audio at the end of the file
	var scene: Node = (load(path) as PackedScene).instantiate()
	add_in_own_world(scene)
	_viewport = scene.get_viewport() as SubViewport
	_viewport.size = Vector2i(1152, 648) # the examples' layout (the player clamps to it)
	await idle(2)
	return scene


func after_each() -> void:
	for action: StringName in [&"player_shoot", &"move_left", &"move_right", &"move_up", &"move_down"]:
		Input.action_release(action)
	await super()


func _key(code: Key, pressed: bool) -> void:
	var e := InputEventKey.new()
	e.physical_keycode = code
	e.keycode = code
	e.pressed = pressed
	Input.parse_input_event(e) # polled keys and actions (movement)
	if _viewport != null:
		_viewport.push_input(e) # event keys (weapons, bombs)


func _fire(on: bool) -> void:
	if on:
		Input.action_press(&"player_shoot")
	else:
		Input.action_release(&"player_shoot")


func _texts(root: Node) -> String:
	var texts := []
	for n in root.find_children("*", "Label", true, false):
		texts.append((n as Label).text)
	return " | ".join(texts)


func test_there_are_examples_to_run() -> void:
	assert_gte(_example_scenes().size(), 15, "the examples folder holds the scenes")


func test_every_example_fires_cleanly(path: String = use_parameters(_example_scenes())) -> void:
	var scene := await _play(path)
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	var peak := 0
	for i in 240: # four seconds: every example fires well within that
		await physics(1)
		peak = maxi(peak, example_factory.get_active_bullet_count() + example_factory.get_active_lasers().size())
	assert_gt(peak, 0, "%s puts bullets or lasers on screen" % path)
	scene.queue_free()
	await idle(2)


func test_the_player_moves_switches_weapons_and_fires() -> void:
	var scene := await _play("res://examples/01_ring_turret.tscn")
	var player: BulletPlayer2D = scene.get_node("Player")
	var start := player.position
	_key(KEY_D, true)
	await physics(20)
	_key(KEY_D, false)
	assert_gt(player.position.x, start.x + 50.0, "D moves right")
	_key(KEY_W, true)
	await physics(10)
	_key(KEY_W, false)
	assert_lt(player.position.y, start.y - 20.0, "W moves up")
	assert_eq(player.weapon_names(), ["Rapid", "Spread", "Homing", "Nova"], "four weapons, each a spawner node")
	for slot in 4:
		_key([KEY_1, KEY_2, KEY_3, KEY_4][slot], true)
		await idle(1)
		_key([KEY_1, KEY_2, KEY_3, KEY_4][slot], false)
		assert_eq(player.weapon, slot, "key %d selects weapon %d" % [slot + 1, slot + 1])
		for i in 4:
			assert_eq(scene.hud.weapon_slots()[i].is_selected(), i == slot, "HUD slot %d lit only when selected (picked %d)" % [i, slot])
	_key(KEY_2, true)
	await idle(1)
	_key(KEY_2, false)
	var spread: BulletSpawner2D = player.weapons[1]
	await physics(20)
	assert_eq(spread.get_volleys_fired(), 0, "nothing fires without the button")
	_fire(true)
	await physics(30)
	_fire(false)
	assert_gt(spread.get_volleys_fired(), 0, "holding fire shoots the selected weapon")
	for other: int in [0, 2, 3]:
		assert_eq(player.weapons[other].get_volleys_fired(), 0, "the other weapons stay silent")
	var fired := spread.get_volleys_fired()
	await physics(30)
	assert_eq(spread.get_volleys_fired(), fired, "letting go stops the gun")
	scene.queue_free()
	await idle(2)


func test_a_hit_makes_the_player_invulnerable_for_a_moment() -> void:
	var scene := await _play("res://examples/01_ring_turret.tscn")
	var player: BulletPlayer2D = scene.get_node("Player")
	assert_true(player.take_damage(1.0) > 0.0, "the first hit counts")
	assert_false(player.take_damage(1.0) > 0.0, "a second one right after does not")
	assert_true(player.is_invulnerable(), "the ship is invulnerable")
	await physics(20)
	scene.queue_free()
	await idle(2)


## The gun art points along +x: its global +x axis must point at the player,
## and so must the shots the spawner fires.
func test_the_turret_faces_the_player_and_flashes_when_hit() -> void:
	var scene := await _play("res://examples/02_homing.tscn")
	var turret: Node2D = scene.get_node("Turret")
	var spawner: BulletSpawner2D = turret.get_node("Spawner")
	var player: BulletPlayer2D = scene.get_node("Player")
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	for spot: Vector2 in [Vector2(200, 500), Vector2(950, 500), Vector2(576, 600), Vector2(1000, 160)]:
		player.global_position = spot
		await physics(90) # the turn rate needs under a second
		var to_player: Vector2 = (player.global_position - turret.global_position).normalized()
		var gun_forward: Vector2 = (turret.get_node("Gun") as Node2D).global_transform.x.normalized()
		assert_gt(gun_forward.dot(to_player), 0.995, "the gun points at the player at %s" % spot)
		var shots := Vector2.ZERO
		for t: Transform2D in spawner.collect_spawn_transforms():
			shots += t.x.normalized()
		assert_gt(shots.normalized().dot(to_player), 0.995, "the fan is centred on the player at %s" % spot)
	# Fire straight up into the turret: the shot's On Hit effect layer sparks.
	spawner.shooting_enabled = false
	example_factory.clear_active_bullets()
	player.global_position = Vector2(turret.global_position.x, 500)
	_fire(true)
	var sparked := false
	for i in 120:
		await physics(1)
		if example_factory.get_active_effect_count() > 0:
			sparked = true
			break
	_fire(false)
	assert_true(sparked, "a shot on the turret sparks")
	scene.queue_free()
	await idle(2)


## The homing example's right-click redirect survives the spawner's own
## retarget passes (every 0.5 s): the source itself switches to Mouse.
func test_the_homing_redirect_holds() -> void:
	var scene := await _play("res://examples/02_homing.tscn")
	var spawner: BulletSpawner2D = scene.get_node("Turret/Spawner")
	await physics(120) # bullets in flight
	scene.set_chase_mouse(true)
	await physics(90) # longer than homing_retarget_interval_sec (0.5 s)
	assert_eq(spawner.homing_target_source, BulletSpawner2D.HOMING_SOURCE_MOUSE, "still hunting the mouse after several retarget passes")
	scene.set_chase_mouse(false)
	await physics(10)
	assert_eq(spawner.homing_target_source, BulletSpawner2D.HOMING_SOURCE_NODE_GROUP, "back to the player")
	expect_no_errors()
	scene.queue_free()
	await idle(2)


func test_grazing_scores() -> void:
	var scene := await _play("res://examples/03_graze_score.tscn")
	var player: BulletPlayer2D = scene.get_node("Player")
	player.global_position = Vector2(576, 330) # close under the turret: bullets pass on every side
	for i in 600:
		await physics(1)
		if scene.score > 0:
			break
	assert_gt(scene.score, 0, "near misses score")
	assert_string_contains(_texts(scene.hud), "Graze score  %d" % scene.score, "the counter shows the score")
	scene.queue_free()
	await idle(2)


func test_the_split_example_bursts_twice() -> void:
	var scene := await _play("res://examples/05_split.tscn")
	var depths := {}
	scene.get_node("Turret/Spawner").bullet_split.connect(func(_at: Vector2, _cause: int, _children: BulletVolley2D, depth: int) -> void: depths[depth] = true)
	for i in 400:
		await physics(1)
		if depths.size() >= 2:
			break
	assert_eq(depths.size(), 2, "both stages split (orb -> ring -> fans)")
	assert_gt(scene.bursts, 0, "the counter counts them")
	scene.queue_free()
	await idle(2)


func test_the_boss_changes_phase_and_blows_up() -> void:
	var scene := await _play("res://examples/06_boss_phases.tscn")
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	var boss: BulletActor2D = scene.get_node("Boss")
	scene.get_node("Player").global_position = Vector2(boss.global_position.x, 540)
	boss.health = boss.max_health / 2 + 2
	_fire(true)
	for i in 300:
		await physics(1)
		if boss.get_state() == &"DoubleSpiral":
			break
	assert_eq(boss.get_state(), &"DoubleSpiral", "half health starts phase two")
	var gun: BulletSpawner2D = boss.get_node("DoubleSpiral/Gun")
	assert_eq(gun.pattern_source, BulletSpawner2D.PATTERN_FROM_HELPER_MULTISPIRAL, "with a new pattern")
	boss.health = 2.0
	for i in 300:
		await physics(1)
		if boss.is_dead():
			break
	_fire(false)
	assert_eq(boss.health, 0.0, "the boss went down")
	assert_false(boss.visible, "and is gone")
	var fired := gun.get_volleys_fired()
	await physics(10)
	assert_eq(gun.get_volleys_fired(), fired, "it stopped shooting")
	assert_gt(example_factory.get_active_effect_count(), 0, "explosions play")
	assert_string_contains(_texts(scene.hud), "BOSS DEFEATED", "the end card")
	await physics(90) # let the chain of blasts finish
	scene.queue_free()
	await idle(2)


func test_the_player_gun_example_plays() -> void:
	var scene := await _play("res://examples/07_player_gun.tscn")
	var player: BulletPlayer2D = scene.get_node("Player")
	var gun: BulletSpawner2D = player.weapons[0]
	var boss: BulletActor2D = scene.get_node("Boss")
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	await physics(30)
	assert_eq(gun.get_volleys_fired(), 0, "the gun waits for input")
	var boss_start: Vector2 = boss.global_position
	_fire(true)
	for i in 600: # follow the boss under its path until it loses health
		player.global_position = Vector2(boss.global_position.x, 540)
		player.make_invulnerable(1.0e9) # this test is about the gun
		await physics(1)
		if boss.health < boss.max_health - 10:
			break
	_fire(false)
	assert_gt(gun.get_volleys_fired(), 0, "holding fire shoots")
	assert_lt(boss.health, boss.max_health - 10, "the shots hurt the boss")
	assert_ne(boss.global_position, boss_start, "the boss strafes along its path")
	# The bomb clears the boss's bullets (they can hit the player) and nothing else.
	for i in 120:
		await physics(1)
		if example_factory.count_bullets_in_circle(Vector2.ZERO, 1.0e6, scene.PLAYER_LAYER) > 0:
			break
	assert_gt(example_factory.count_bullets_in_circle(Vector2.ZERO, 1.0e6, scene.PLAYER_LAYER), 0, "boss bullets on screen")
	assert_gt(scene.bomb(), 0, "the bomb cleared bullets")
	assert_eq(example_factory.get_nearest_bullet(Vector2.ZERO, 1.0e6, scene.PLAYER_LAYER), {}, "nothing left that can hit the player")
	await physics(30)
	scene.queue_free()
	await idle(2)


func test_the_strafing_boss_explodes_where_it_dies() -> void:
	var scene := await _play("res://examples/07_player_gun.tscn")
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	var boss: BulletActor2D = scene.get_node("Boss")
	var player: BulletPlayer2D = scene.get_node("Player")
	await physics(120) # let it strafe away from the path's start
	var start: Vector2 = scene.get_node("StrafePath").curve.get_point_position(0)
	boss.health = 1.0
	var died_at := Vector2.INF
	_fire(true)
	for i in 300:
		player.global_position = Vector2(boss.global_position.x, 540) # follow it
		player.make_invulnerable(1.0e9)
		await physics(1)
		if boss.is_dead():
			died_at = boss.global_position
			break
	_fire(false)
	assert_eq(boss.health, 0.0, "the boss went down")
	assert_gt(died_at.distance_to(start), 50.0, "it died away from the path's start")
	# The chain plays over ~1 s: collect every live explosion's pose meanwhile.
	var seen := {}
	for i in 80:
		await physics(1)
		for bake: Dictionary in example_factory.debug_get_effect_state()["manual"]:
			for slot: Dictionary in bake["live_slots"]:
				var pose: Transform2D = slot["fixed"]
				seen["%s:%s" % [bake["layer"], slot["slot"]] + str(pose.origin)] = pose
	var biggest := 0.0
	for pose: Transform2D in seen.values():
		assert_lt(pose.origin.distance_to(died_at), 160.0, "every blast goes off where the boss died, not at %s" % pose.origin)
		biggest = maxf(biggest, pose.get_scale().x)
	assert_gt(seen.size(), 6, "a chain of blasts")
	assert_gt(biggest, 1.5, "ending in a big one")
	assert_string_contains(_texts(scene.hud), "BOSS DEFEATED", "the end card")
	scene.queue_free()
	await idle(2)


func test_the_fuel_example_turns_bullets_into_fuel_you_collect() -> void:
	var scene := await _play("res://examples/08_gem_pickups.tscn")
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	scene.get_node("Player").global_position = Vector2(576, 560)
	for i in 180:
		await physics(1)
		if example_factory.get_active_bullet_count() > 20:
			break
	assert_gt(scene.bomb(), 0, "the bomb made fuel")
	assert_eq(example_factory.get_nearest_bullet(Vector2.ZERO, 1.0e6, scene.PLAYER_LAYER), {}, "nothing dangerous is left")
	for i in 240:
		await physics(1)
		if scene.fuel > 0:
			break
	assert_gt(scene.fuel, 0, "the cans flew to the player and were collected")
	assert_string_contains(_texts(scene.hud), "Fuel  %d" % scene.fuel, "the counter shows them")
	scene.queue_free()
	await idle(2)


func test_the_boss_fight_runs_its_phases_to_victory() -> void:
	var scene := await _play("res://examples/09_shmup_boss.tscn")
	var boss: Node2D = scene.get_node("Boss")
	var player: BulletPlayer2D = scene.get_node("Player")
	for i in 200: # it flies in, then opens
		await physics(1)
		if boss.arrived:
			break
	assert_eq(boss.phase, boss.phases[0], "phase 1 first")
	var first_attack: int = boss.phase.attack
	await physics(int(boss.phase.attack_sec * 60) + 20) # past the phase's switch time
	assert_ne(boss.phase.attack, first_attack, "attacks switch within a phase")
	_fire(true)
	var colors: Array = boss.phases.map(func(phase: Node) -> PackedColorArray: return phase.get_child(0).bullet_color_gradient.colors)
	assert_ne(colors[0], colors[1], "each phase has its own bullet colors")
	assert_ne(colors[1], colors[2], "the rage too")
	assert_gt(boss.phases[2].sway_speed, boss.phases[0].sway_speed, "the rage strafes faster")
	var phases_seen := [0]
	for fraction: float in [0.66, 0.33, 0.0]: # just above each threshold: a few hits cross it
		boss.health.health = int(boss.health.max_health * fraction) + 4
		for i in 600:
			player.global_position = Vector2(boss.global_position.x, 560)
			player.make_invulnerable(1.0e9) # this test is about the boss
			await physics(1)
			if scene.over or boss.phases.find(boss.phase) != phases_seen[-1]:
				break
		if not scene.over:
			phases_seen.append(boss.phases.find(boss.phase))
	_fire(false)
	assert_eq(phases_seen, [0, 1, 2], "phase 2 at 66 %, rage at 33 %")
	assert_true(scene.over, "the boss went down")
	await physics(30)
	assert_string_contains(_texts(scene.hud), "BOSS DEFEATED", "the victory screen")
	await physics(80)
	scene.queue_free()
	await idle(2)


func test_the_boss_fight_shows_the_death_screen() -> void:
	var scene := await _play("res://examples/09_shmup_boss.tscn")
	var player: BulletPlayer2D = scene.get_node("Player")
	await idle(3)
	player.health = 1.0
	for i in 900:
		player.global_position = Vector2(scene.get_node("Boss").global_position.x, 260) # right under the boss's fire
		await physics(1)
		if scene.over:
			break
	assert_true(scene.over, "the player died")
	assert_eq(player.health, 0.0, "out of health")
	assert_false(player.visible, "the ship is gone")
	await physics(30)
	assert_string_contains(_texts(scene.hud), "YOU DIED", "the death screen")
	scene.queue_free()
	await idle(2)


## 24_status_lab: orbs freeze, burn and split on their way, the shots stack
## statuses on the tanks, and every number key has an explosion.
func test_the_status_lab_freezes_burns_splits_and_explodes() -> void:
	var scene := await _play("res://examples/24_status_lab.tscn")
	var lab: BulletFactory2D = scene.factory
	var seen := {}
	for lane: String in ["Freeze", "Burn", "Split"]:
		var spawner: BulletSpawner2D = scene.get_node(lane + "/Turret/Spawner")
		spawner.bullet_status_started.connect(func(volley: BulletVolley2D, bullet: int, _status: BulletStatus2D) -> void: seen[lane] = volley.bullet_get_status_speed_scale(bullet))
		spawner.bullet_split.connect(func(_at: Vector2, _cause: int, children: BulletVolley2D, _depth: int) -> void: seen["pieces"] = children.get_amount_bullets())
	for tank: BulletActor2D in scene.get_node("Tanks").get_children():
		assert_eq(tank.get_statuses().size(), 2, "%s starts with two statuses" % tank.name)
	await physics(180)
	assert_eq(seen.get("Freeze", -1.0), 0.0, "a frozen orb hangs still")
	assert_eq(seen.get("Burn", -1.0), 1.0, "a burning one flies on")
	assert_eq(seen.get("pieces", 0), 6, "the third kind breaks into six")
	assert_string_contains(_texts(scene.get_node("Freeze")), "Shattered  ", "the sign counts")
	var tank: BulletActor2D = scene.get_node("Tanks/Tank1")
	tank.clear_statuses()
	scene.choose(BulletStatus2D.PRESET_POISONED - 1)
	scene.gun.spawn_data.damage = 0.0 # this test is about the statuses
	for i in 240:
		scene.player.global_position = tank.global_position + Vector2(0, 90)
		_fire(true)
		await physics(1)
		if tank.get_status_stacks(&"poisoned") > 1:
			break
	_fire(false)
	assert_gt(tank.get_status_stacks(&"poisoned"), 1, "two hits, two stacks")
	assert_eq(scene.explosions.size(), 20, "a number key each, with and without Shift")
	for i in 20:
		scene.explode(i)
		await physics(4)
	assert_gt(lab.get_active_effect_count() + lab.get_active_bullet_count(), 0, "they go off")
	expect_no_errors()
	scene.queue_free()
	await idle(2)


func test_carrier_bullets_fire_the_template() -> void:
	var scene := await _play("res://examples/10_emitter_bullets.tscn")
	var template: BulletSpawner2D = scene.get_node("Turret/Needles")
	for i in 240:
		await physics(1)
		if template.get_volleys_fired() > 0:
			break
	assert_gt(template.get_volleys_fired(), 0, "the flying carriers fired the template's pattern")
	assert_false(template.shooting_enabled, "the template itself never auto-fires")
	scene.queue_free()
	await idle(2)


func test_the_flock_switch_reaches_bullets_in_flight() -> void:
	var scene := await _play("res://examples/11_flocking_swarm.tscn")
	var spawner: BulletSpawner2D = scene.get_node("Hive/Spawner")
	await physics(120)
	assert_true(spawner.flock_enabled, "flocking starts on")
	_key(KEY_F, true)
	await idle(1)
	_key(KEY_F, false)
	assert_false(spawner.flock_enabled, "F turns it off")
	await physics(30)
	expect_no_errors()
	scene.queue_free()
	await idle(2)


func test_the_blades_fill_fly_out_and_come_back() -> void:
	var scene := await _play("res://examples/17_formation.tscn")
	var blades: BulletFormation2D = scene.get_node("Player/Blades")
	for i in 400:
		await idle(1)
		if blades.is_full() and blades.get_seated_count() == 8:
			break
	assert_eq(blades.get_seated_count(), 8, "the gun filled the ring")
	watch_signals(blades)
	watch_signals(scene.get_node("Turret/Halo"))
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_RIGHT
	click.pressed = true
	_viewport.push_input(click)
	for i in 300:
		await idle(1)
	assert_signal_emit_count(blades, "bullet_launched", 8, "one click throws all eight")
	assert_gt(blades.get_seated_count(), 5, "and they are back (or replaced)")
	assert_signal_emitted(scene.get_node("Turret/Halo"), "formation_filled", "the halo fills up")
	assert_gt(get_signal_emit_count(scene.get_node("Turret/Halo"), "bullet_launched"), 10, "and launches by itself")


func test_zones_shield_parry_and_bend() -> void:
	var scene := await _play("res://examples/18_zones.tscn")
	var shield: BulletZone2D = scene.get_node("Player/Shield")
	watch_signals(shield)
	watch_signals(scene.player)
	for i in 900:
		await idle(1)
		if shield.is_used_up():
			break
	assert_true(shield.is_used_up(), "the shield took its 12 orbs")
	assert_signal_not_emitted(scene.player, "damaged")
	assert_gt(scene.returned, 0, "the turret got some of them back")
	var parry: BulletZone2D = scene.get_node("Player/Parry")
	for i in 400:
		await idle(1)
		if parry.count_bullets() > 0:
			break
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_RIGHT
	click.pressed = true
	_viewport.push_input(click)
	assert_gt(scene.parried, 0, "the press turned them into fuel")
	for i in 240:
		await idle(1)
	assert_false(shield.is_used_up(), "the shield grew back")


## A click sends a rocket: one bullet that becomes the shape of its mortar.
func test_a_rocket_becomes_a_shape_and_clicks_aim_it() -> void:
	var scene := await _play("res://examples/20_fireworks.tscn")
	for mortar: BulletSpawner2D in scene.mortars:
		mortar.shooting_enabled = false
	scene.factory.clear_active_bullets()
	await idle(2)
	var burst: BulletSpawner2D = scene.get_node("Mortars/Heart/Burst")
	var sparks: Array = []
	burst.volley_fired.connect(func(volley: BulletVolley2D, _n: int) -> void: sparks.append(volley))
	var click := InputEventMouseButton.new()
	click.button_index = MOUSE_BUTTON_LEFT
	click.pressed = true
	click.position = Vector2(500, 200)
	_viewport.push_input(click)
	for i in 120:
		await idle(1)
		if sparks.size() > 0:
			break
	assert_eq(sparks.size(), 1, "the rocket burst once")
	await idle(20)
	var heart: BulletVolley2D = sparks[0]
	assert_eq(heart.get_active_bullet_count(), burst.helper_bullets_amount, "a spark per slot")
	var box := Rect2(heart.get_bullet_transform(0).origin, Vector2.ZERO)
	for i in heart.get_amount_bullets():
		box = box.expand(heart.get_bullet_transform(i).origin)
	assert_gt(minf(box.size.x, box.size.y), 100.0, "grown to a heart")


## Every spell of 21_escorts flies its escorts; the splinters shoot and hunt.
func test_escorts_circle_shoot_and_hunt() -> void:
	var scene := await _play("res://examples/21_escorts.tscn")
	var ice: BulletSpawner2D = scene.get_node("Player/Weapons/FrostShells")
	var seen := {}
	ice.get_node("Splinters").escort_broke_away.connect(func(_volley: BulletVolley2D, _bullet: int, target: Object) -> void:
		seen["hunted"] = seen.get("hunted", 0) + int(target is HurtboxComponent))
	ice.get_node("Needles").volley_fired.connect(func(_volley: BulletVolley2D, _n: int) -> void: seen["needles"] = seen.get("needles", 0) + 1)
	for i in 1200:
		await idle(1)
		if scene.downed > 1 and seen.get("hunted", 0) > 4:
			break
	assert_gt(seen.get("hunted", 0), 4, "splinters break away to a drone (%s)" % [seen])
	assert_gt(seen.get("needles", 0), 10, "and shoot needles")
	assert_gt(scene.downed, 1, "drones go down")
	for slot in scene.player.weapons.size():
		scene.player.select_weapon(slot)
		scene.factory.clear_active_bullets()
		var spell: BulletSpawner2D = scene.player.weapons[slot]
		var most := 0
		for i in 120:
			await idle(1)
			for volley: BulletVolley2D in spell.get_live_volleys():
				for escorts: BulletVolley2D in volley.get_escort_volleys():
					most = maxi(most, escorts.get_active_bullet_count())
		assert_eq(most, spell.get_escorts_spawner().helper_bullets_amount, "%s: every place is taken" % spell.name)
	scene.recolor(Color.RED)
	await idle(5)
	assert_eq(scene.player.weapons[scene.player.weapon].spawn_data.look.color, Color.RED, "recolored in flight")


## 22_y_sorting: every spell draws in the rows of the grove, at the heights a
## y-sorted node would, and Tab gives the drawing back to the volleys.
func test_y_sorting_draws_every_spell_in_the_grove() -> void:
	var scene := await _play("res://examples/22_y_sorting.tscn")
	var lab: BulletFactory2D = scene.factory
	var probe := YSortProbe.new(lab, scene.get_node("Field"))
	for slot in scene.player.weapons.size():
		scene.player.select_weapon(slot)
		for i in 90:
			await get_tree().create_timer(0.0).timeout # the end of a frame: everything glided to its place
			if i % 6 == 0:
				var problems := probe.problems(lab.get_active_volleys(), lab.y_sort_step)
				assert_eq(problems, [], "spell %d, frame %d" % [slot, i])
				if not problems.is_empty():
					return
	var stats: Dictionary = lab.debug_get_y_sort_stats()
	assert_eq(stats.root, scene.get_node("Field"))
	assert_gt(stats.rows, 10, "in rows all over the grove")
	assert_gt(scene.downed, 0, "and the shots still hit")
	var tab := InputEventKey.new()
	tab.physical_keycode = KEY_TAB
	tab.pressed = true
	_viewport.push_input(tab)
	await idle(2)
	assert_false(lab.debug_get_y_sort_stats().active, "Tab switches it off")


func test_lightning_chains_strikes_and_changes_its_look_live() -> void:
	var scene := await _play("res://examples/19_lightning.tscn")
	var coil: LaserSpawner2D = scene.get_node("Coil/Spawner")
	var hit := {} # laser life -> the drones it jumped through
	coil.laser_hit.connect(func(target: Object, laser: LaserVolley2D, _beam: int, _at: Vector2) -> void:
		hit.get_or_add(laser.get_life_id(), {})[target] = true)
	for i in 600:
		await idle(1)
		if scene.downed > 2:
			break
	assert_gt(scene.downed, 2, "the coil takes drones down")
	var longest := 0
	for drones: Dictionary in hit.values():
		longest = maxi(longest, drones.size())
	assert_between(longest, 3, 5, "one arc jumps from drone to drone")
	for i in 200:
		await idle(1)
	var up: Array = scene.get_node("Tanks").get_children().filter(func(drone: Node) -> bool: return drone.is_in_group(&"enemy"))
	assert_gt(up.size(), 0, "and they come back")

	coil.shooting_enabled = false
	for i in 60:
		await idle(1)
	var drone: HurtboxComponent = up[0]
	var before: int = drone.health.health
	scene.strike_at(drone.global_position)
	for i in 30:
		await idle(1)
	assert_true(drone.health.health < before or not drone.is_in_group(&"enemy"), "a strike hits the drone it was called on")

	var looks: LaserLightning2D = scene.looks
	assert_same(coil.laser_data.lightning, looks, "one look for every arc")
	for i in LaserLightning2D.SHAPE_ZAP:
		_key(KEY_E, true)
		_key(KEY_E, false)
		assert_eq(looks.get_matching_shape_preset(), (i + 1) % LaserLightning2D.SHAPE_ZAP + 1, "E goes through every shape")
	_key(KEY_Q, true)
	_key(KEY_Q, false)
	assert_eq(looks.get_matching_shape_preset(), LaserLightning2D.SHAPE_ZAP, "Q goes back, around the start")
	for i in 9:
		_key((KEY_1 + i) as Key, true)
		_key((KEY_1 + i) as Key, false)
		assert_eq(looks.get_matching_color_preset(), scene.COLORS[i], "the number keys pick the color")
	_key(KEY_T, true)
	_key(KEY_T, false)
	expect_no_errors()
	scene.queue_free()
	await idle(2)


func test_bullets_bounce_off_the_walls() -> void:
	var scene := await _play("res://examples/12_bounce_and_sound.tscn")
	for i in 400:
		await physics(1)
		if scene.bounces > 3:
			break
	assert_gt(scene.bounces, 3, "bullets ricochet (bounce_body_entered on the factory)")
	scene.queue_free()
	await idle(2)


func test_the_pattern_gallery_shows_every_pattern_cleanly() -> void:
	var scene := await _play("res://examples/13_pattern_gallery.tscn")
	scene.touring = false
	var sources := {}
	for i in scene.patterns.size():
		scene.show_pattern(i)
		var spawner: BulletSpawner2D = scene.patterns[i]
		var shown: Array = scene.patterns.filter(func(node: Node) -> bool: return node.visible or node.shooting_enabled)
		assert_eq(shown, [spawner], "only %s shows and fires" % spawner.name)
		assert_eq(spawner.collect_spawn_transforms().size(), spawner.helper_bullets_amount, "%s draws its bullet count" % spawner.name)
		sources[spawner.pattern_source] = true
		await physics(4)
	assert_eq(sources.size(), scene.patterns.size(), "every spawner shows another pattern")
	expect_no_errors()
	scene.queue_free()
	await idle(2)


## Runs the node at `ticks` physics ticks per second for `seconds`, driven by hand.
func _drive(node: Node, ticks: int, seconds: float) -> void:
	node.set_physics_process(false)
	for i in roundi(ticks * seconds):
		node._physics_process(1.0 / ticks)


func test_the_pattern_gallery_fires_the_same_at_every_tick_rate() -> void:
	var fired := []
	for ticks: int in [30, 60, 120, 144]:
		var scene := await _play("res://examples/13_pattern_gallery.tscn")
		scene.set_physics_process(false)
		var before: Array = scene.patterns.map(func(gun: BulletSpawner2D) -> int: return gun.get_volleys_fired())
		scene.show_pattern(0)
		_drive(scene, ticks, scene.TOUR_SEC * 3.0 + 0.1)
		assert_eq(scene.index, 3, "three patterns have passed at %d ticks" % ticks)
		var shots := []
		for i in 3:
			shots.append(scene.patterns[i].get_volleys_fired() - before[i])
		fired.append(shots)
		scene.queue_free()
		await idle(2)
	assert_eq(fired, [[6, 6, 6], [6, 6, 6], [6, 6, 6], [6, 6, 6]], "two at once, one every 0.65 s, also at the end")


func test_a_boss_phase_keeps_time_at_every_tick_rate() -> void:
	for ticks: int in [30, 60, 120, 144]:
		var phase: Node2D = load("res://examples/games/common/shooter/boss_phase.gd").new()
		for i in 3:
			phase.add_child(Node2D.new())
		add_child_autofree(phase)
		phase.attack_sec = 0.52
		phase.start()
		_drive(phase, ticks, 0.5)
		assert_eq(phase.attack, 0, "the first attack has its whole time at %d ticks" % ticks)
		_drive(phase, ticks, 52.0)
		assert_eq(phase.attack, 100, "a hundred attacks later nothing is lost at %d ticks" % ticks)


func test_a_moving_target_turns_at_the_same_place_at_every_tick_rate() -> void:
	for ticks: int in [30, 60, 120, 144]:
		var target: Node2D = load("res://test_lab/moving_target.tscn").instantiate()
		add_child_autofree(target)
		_drive(target, ticks, 20.0)
		# 200 px/s for 20 s = 4000 px: 33 rounds of 120 px, then 30 right and 10 back.
		assert_almost_eq(target.global_position.x, 20.0, 0.05, "at %d ticks" % ticks)


func test_slow_motion_and_the_bomb() -> void:
	var scene := await _play("res://examples/15_time_and_bombs.tscn")
	var example_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	await physics(120)
	var full_speed: float = scene.get_node("Player").speed
	_key(KEY_Q, true)
	await physics(3)
	assert_almost_eq(example_factory.time_scale, scene.SLOW, 0.001, "holding Q slows the bullet world")
	var player: BulletPlayer2D = scene.get_node("Player")
	var turret_gun: BulletSpawner2D = scene.get_node("Turret/Spawner")
	assert_almost_eq(player.speed * example_factory.time_scale / full_speed, scene.SLOW, 0.001, "the ship slows with the world")
	var fired := turret_gun.get_volleys_fired()
	await physics(120)
	var slow_shots := turret_gun.get_volleys_fired() - fired
	_key(KEY_T, true)
	await physics(2)
	_key(KEY_T, false)
	assert_almost_eq(player.speed * example_factory.time_scale / full_speed, 1.0, 0.001, "T: the ship ignores the slow motion (bullet time)")
	_key(KEY_Q, false)
	await physics(3)
	assert_almost_eq(example_factory.time_scale, 1.0, 0.001, "letting go resumes it")
	fired = turret_gun.get_volleys_fired()
	await physics(120)
	assert_gt(turret_gun.get_volleys_fired() - fired, slow_shots * 3, "spawners fire about four times slower in slow motion (the factory's time scale reaches them)")
	scene.get_node("Player").global_position = Vector2(576, 330)
	await physics(40)
	var bombed: int = scene.bomb()
	assert_gt(bombed, 0, "the bomb clears the bullets around the player")
	assert_eq(scene.cleared, bombed, "bullets_cleared reported every one of them")
	var bounds: Rect2 = example_factory.despawn_bounds_rect.grow(40.0)
	for volley: BulletVolley2D in example_factory.get_active_volleys():
		for index: int in volley.get_active_bullet_indexes():
			assert_true(bounds.has_point(volley.get_bullet_transform(index).origin), "no bullet outlives the despawn bounds")
	await physics(30)
	scene.queue_free()
	await idle(2)


func test_the_launcher_lists_every_example_and_opens_them() -> void:
	H.audio_used = true
	var launcher: Node = (load("res://main.tscn") as PackedScene).instantiate()
	add_in_own_world(launcher)
	await idle(2)
	var listed := {}
	var chosen := []
	for card: Button in launcher.cards:
		assert_true(card.visible, "%s is shown" % card.title)
		assert_true(ResourceLoader.exists(card.scene), "the card %s points at a scene" % card.title)
		assert_eq(card.get_node("%Title").text, card.title, "%s shows its title" % card.title)
		listed[card.scene] = true
		card.chosen.disconnect(launcher.open) # the test stays on the launcher
		card.chosen.connect(func(scene: String) -> void: chosen.append(scene))
		card.pressed.emit()
	assert_eq(chosen, launcher.cards.map(func(card: Button) -> String: return card.scene), "every card opens its own scene")
	for path: String in _example_scenes():
		assert_true(listed.has(path), "%s is on the launcher" % path)
	assert_true(listed.has("res://stress/stress_test.tscn") and listed.has("res://test_lab/test_lab.tscn"), "the tools are listed")
	for game: String in ["neon_bastion", "starfall", "void_runner"]:
		assert_true(listed.has("res://examples/games/%s/%s.tscn" % [game, game]), "%s is listed" % game)
	await physics(120)
	assert_gt((launcher.get_node("BulletFactory2D") as BulletFactory2D).get_active_bullet_count(), 0, "the backdrop pattern plays")
	launcher.queue_free()
	await idle(2)


## The stress test scene (on the launcher): the load controls change the
## spawners, the overdrive gun fires its fan, the collision debugger and the
## interpolation switch toggle, and nothing errors or warns under load.
func test_the_stress_scene_takes_a_load() -> void:
	var scene := await _play("res://stress/stress_test.tscn")
	var stress_factory: BulletFactory2D = scene.get_node("BulletFactory2D")
	scene.set_load(12, 128)
	assert_eq(scene.get_node("Spawners").get_child_count(), 12, "twelve spawners")
	scene.set_overdrive(true)
	assert_eq((scene.player.weapons[0] as BulletSpawner2D).helper_bullets_amount, 96, "overdrive: a 96-bullet fan")
	Input.action_press(&"player_shoot")
	for i in 150:
		scene.player.make_invulnerable(1.0)
		await physics(1)
	Input.action_release(&"player_shoot")
	assert_gt(stress_factory.get_active_bullet_count(), 5000, "thousands of bullets in the air")
	stress_factory.is_debugger_enabled = true
	await physics(10)
	scene.set_overdrive(false)
	assert_eq((scene.player.weapons[0] as BulletSpawner2D).helper_bullets_amount, 2, "back to the normal gun")
	scene.set_load(1, 8)
	await idle(1) # the removed spawners were queue_free()d
	assert_eq(scene.get_node("Spawners").get_child_count(), 1, "down to one spawner")
	expect_no_errors()
	expect_warning_sequence([])
	scene.queue_free()
	await idle(3)


## The test lab (on the launcher): the player fires volleys (and plain Area2D
## bullets), enemies come and fight, and every control of the sidebar does its
## job without an error. The lab changes engine settings (physics rate, FPS
## limit, collision hints): they are put back afterwards.
func test_the_test_lab_runs_every_control() -> void:
	H.audio_used = true
	var ticks := Engine.physics_ticks_per_second
	var jitter := Engine.physics_jitter_fix
	var lab: Node = (load("res://test_lab/test_lab.tscn") as PackedScene).instantiate()
	add_in_own_world(lab)
	var lab_factory: BulletFactory2D = lab.get_node("BulletFactory2D")
	var player: Node2D = lab.get_node("Player")
	var health_bar: Range = lab.get_node("UI").player_health_bar
	await idle(2)
	player.is_trying_to_shoot = true
	await physics(30)
	assert_gt(lab_factory.get_active_bullet_count(), 0, "the player fires volleys")
	var enemies: Array[Node] = []
	for i in 400: # the enemy spawners start on a timer
		await physics(1)
		enemies = lab.find_children("*", "AbstractEnemy", true, false)
		if enemies.size() >= 2:
			break
	assert_gte(enemies.size(), 2, "enemies come")
	var health: float = health_bar.health
	player.take_damage(3)
	assert_eq(health_bar.health, health - 3, "the player's health bar takes the damage")
	var spawned_before := lab_factory.debug_get_active_volleys_amount()
	(enemies[0] as AbstractEnemy).take_damage(1000000)
	await idle(2)
	assert_false(is_instance_valid(enemies[0]), "a killed enemy is gone")
	assert_gte(lab_factory.debug_get_active_volleys_amount(), 0, "the factory kept running (%d volleys before)" % spawned_before)
	# Every control of the sidebar, in tree order (owned: the lab's own buttons,
	# never the ColorPicker's internal ones, whose eyedropper crashes Godot headless).
	var pressed := 0
	for button: BaseButton in lab.get_node("UI").find_children("*", "BaseButton", true, true):
		if button is CheckBox:
			button.button_pressed = not button.button_pressed
		button.pressed.emit()
		pressed += 1
		await idle(1)
		await physics(2)
	assert_gt(pressed, 40, "the sidebar's controls were all pressed")
	for bullet_type: String in ["GodotArea2DBulletsBtn", "VolleyBtn"]: # both kinds of bullets still fire
		lab.get_node("UI").find_child(bullet_type, true, false).pressed.emit()
		await physics(30)
	assert_gt(lab_factory.get_active_bullet_count() + lab.get_node("AllGodotArea2DBulletsContainer").get_child_count(), 0, "still firing after every control")
	player.is_trying_to_shoot = false
	expect_no_errors()
	lab.queue_free()
	await idle(3)
	Engine.physics_ticks_per_second = ticks
	Engine.physics_jitter_fix = jitter
	Engine.max_fps = 0
	get_tree().physics_interpolation = false
	get_tree().debug_collisions_hint = false


## The lab's enemy ship and turret fire their inspector-set bullet data
## (ship_bullets.tres / turret_bullets.tres) through spawn_volley: each enemy
## fires its own copy, so a mask change reaches one enemy and never the file.
func test_the_lab_enemies_fire_their_bullet_data() -> void:
	var lab_factory := factory
	var target := Node2D.new()
	add(target)
	var shipfile: BulletVolleyData2D = load("res://test_lab/enemies/enemy_ship/ship_bullets.tres")
	for path: String in ["res://test_lab/enemies/enemy_ship/enemy_ship.tscn", "res://test_lab/enemies/enemy_turret/enemy_turret.tscn"]:
		var enemy: AbstractEnemy = (load(path) as PackedScene).instantiate()
		enemy.factory = lab_factory
		enemy.target = target
		enemy.position = Vector2(300, 300)
		add(enemy)
		await idle(1)
		var data: BulletVolleyData2D = enemy.get("bullets_data")
		assert_not_null(data, "%s has its bullet data" % path)
		assert_not_null(data.sprite_frames, "%s: the bullets have art" % path)
		assert_true(data.shared_bullets_custom_data is DamageData, "%s: the bullets carry damage" % path)
		assert_eq(data.collision_mask, BulletVolleyData2D.calculate_bitmask([1, 3]), "%s: the spawner's default mask" % path)
		var volleys_before := lab_factory.debug_get_active_volleys_amount()
		enemy.call("shoot")
		assert_eq(lab_factory.debug_get_active_volleys_amount(), volleys_before + 1, "%s fires one volley" % path)
		enemy.set_bullet_collision_mask([1])
		assert_eq(data.collision_mask, 1, "%s: the mask changes on the enemy" % path)
	assert_eq(shipfile.collision_mask, BulletVolleyData2D.calculate_bitmask([1, 3]), "the shared file keeps its mask")
	await idle(2)


## The live inspector (an instanced scene in several examples): F2 opens it,
## the picker lists the scene's plugin nodes, a nested resource opens and Back
## returns, the search filters, Rescan keeps the selection.
func test_the_live_inspector_opens_browses_and_filters() -> void:
	var scene := await _play("res://examples/04_laser.tscn")
	var inspector: LiveInspector = scene.find_children("*", "LiveInspector", true, false)[0]
	var panel: Control = inspector.get_node("%Panel")
	assert_false(panel.visible, "closed at start")
	_key(KEY_F2, true)
	_key(KEY_F2, false)
	await idle(1)
	assert_true(panel.visible, "F2 opens it")
	var picker: OptionButton = inspector.get_node("%Picker")
	assert_gt(picker.item_count, 1, "the factory and the spawners are listed")
	var list: Control = inspector.get_node("%List")
	assert_gt(list.get_child_count(), 0, "the first target's groups are shown")
	var crumbs: Label = inspector.get_node("%Crumbs")
	var first_crumb := crumbs.text
	for i in picker.item_count: # open a spawner, then one of its resources
		if picker.get_item_text(i).contains("LaserSpawner2D"): # the enemy lancer (the player's guns are BulletSpawner2D)
			picker.select(i)
			picker.item_selected.emit(i)
			break
	assert_string_contains(crumbs.text, "Spawner2D", "a spawner is open")
	var opened := false
	for b: Button in list.find_children("*", "Button", true, false):
		if b.text.ends_with("  >"):
			b.pressed.emit()
			opened = true
			break
	assert_true(opened, "a nested resource can be opened")
	assert_string_contains(crumbs.text, " / ", "the breadcrumb names the nested resource")
	(inspector.get_node("%Back") as Button).pressed.emit()
	assert_false(crumbs.text.contains(" / "), "Back returns to the spawner")
	var search: LineEdit = inspector.get_node("%Search")
	var rows_before := _visible_rows(list)
	search.text = "helper_bullets_amount"
	search.text_changed.emit(search.text)
	var rows_found := _visible_rows(list)
	assert_between(rows_found, 1, rows_before - 1, "the search keeps the matching row (and the Actions group)")
	search.text = ""
	search.text_changed.emit(search.text)
	var selected := picker.selected
	(inspector.find_child("Rescan", true, false) as Button).pressed.emit()
	assert_eq(picker.selected, selected, "Rescan keeps the selection")
	var shown_spawner: Node = null
	for n: Node in scene.find_children("*", "PatternSpawner2D", true, false):
		if crumbs.text.begins_with(String(n.name)):
			shown_spawner = n
	assert_not_null(shown_spawner, "the open spawner is found")
	shown_spawner.queue_free() # an enemy dies while the inspector shows its gun
	for i in 30:
		await idle(1)
	assert_eq(inspector.call("_current"), null, "a freed target reads as nothing")
	(inspector.get_node("Toggle") as Button).pressed.emit()
	assert_false(panel.visible, "the button closes it")
	assert_ne(first_crumb, "", "the first target was named")
	expect_no_errors()
	scene.queue_free()
	await idle(2)


func _visible_rows(list: Control) -> int:
	var shown := 0
	for c: Control in list.find_children("*", "HBoxContainer", true, false):
		if c.is_visible_in_tree():
			shown += 1
	return shown


## 23_arsenal: every weapon shoots from the hand in a color and in its own; T
## arms the towers with it, and they shoot it at the drones.
func test_every_weapon_of_the_arsenal_shoots() -> void:
	var scene := await _play("res://examples/23_arsenal.tscn")
	var arsenal: BulletFactory2D = scene.factory
	var count: int = scene.gun.weapon_names().size()
	assert_eq(count, 31, "as the tip says")
	_fire(true)
	for tower: Node in scene.towers:
		tower.enabled = false
	for weapon in count:
		scene.choose(weapon, Color.CYAN if weapon % 2 else Color.TRANSPARENT)
		arsenal.clear_active_bullets()
		arsenal.clear_active_lasers()
		var most := 0
		for i in 90:
			await idle(1)
			most = maxi(most, arsenal.get_active_bullet_count() + arsenal.get_active_lasers().size())
			if most > 0 and i > 10:
				break
		assert_gt(most, 0, "%s shoots" % scene.gun.weapon_names()[weapon])
	_fire(false)
	scene.choose(scene.gun.weapon_names().find("Flame Jet"))
	for tower: Node in scene.towers:
		tower.enabled = true
	_key(KEY_T, true)
	var hits := [0]
	for tower: Node in scene.towers:
		var lasers: LaserSpawner2D = tower.get_node("Gun").lasers
		lasers.laser_hit.connect(func(_t: Object, _l: LaserVolley2D, _b: int, _p: Vector2) -> void: hits[0] += 1)
	for i in 600:
		await idle(1)
		if hits[0] > 10:
			break
	assert_gt(hits[0], 10, "the towers burn drones")
	_key(KEY_T, false)


## M switches the sound off and on, comma and period change the volume: once
## per scene (two of these nodes would undo each other).
func test_the_sound_keys_mute_and_change_the_volume() -> void:
	var db_before := AudioServer.get_bus_volume_db(0)
	var mute_before := AudioServer.is_bus_mute(0)
	AudioServer.set_bus_volume_db(0, 0.0)
	AudioServer.set_bus_mute(0, false)
	for path: String in ["res://examples/01_ring_turret.tscn", "res://stress/stress_test.tscn", "res://test_lab/test_lab.tscn", "res://main.tscn"]:
		var scene := await _play(path)
		assert_eq(scene.find_children("SoundKeys", "", true, false).size(), 1, "%s has the sound keys once" % path)
	_key(KEY_M, true)
	_key(KEY_M, false)
	assert_true(AudioServer.is_bus_mute(0), "M: silence")
	_key(KEY_M, true)
	_key(KEY_M, false)
	assert_false(AudioServer.is_bus_mute(0), "M again: sound")
	_key(KEY_COMMA, true)
	_key(KEY_COMMA, false)
	_key(KEY_COMMA, true)
	_key(KEY_COMMA, false)
	assert_almost_eq(db_to_linear(AudioServer.get_bus_volume_db(0)), 0.8, 0.001, "comma: quieter")
	_key(KEY_PERIOD, true)
	_key(KEY_PERIOD, false)
	assert_almost_eq(db_to_linear(AudioServer.get_bus_volume_db(0)), 0.9, 0.001, "period: louder")
	for i in 12:
		_key(KEY_PERIOD, true)
		_key(KEY_PERIOD, false)
	assert_almost_eq(AudioServer.get_bus_volume_db(0), 0.0, 0.001, "never above full")
	AudioServer.set_bus_volume_db(0, db_before)
	AudioServer.set_bus_mute(0, mute_before)


## Started alone (F6) or from the launcher: smooth above 60 pictures per second, and the
## project's own setting comes back.
func test_every_scene_is_interpolated_however_it_is_started() -> void:
	var scenes := _example_scenes()
	for file: String in ["00_first_game/00_first_game", "games/neon_bastion/neon_bastion", "games/starfall/starfall", "games/void_runner/void_runner"]:
		scenes.append(EXAMPLES_DIR.path_join(file + ".tscn"))
	scenes.append_array(["res://main.tscn", "res://stress/stress_test.tscn", "res://test_lab/test_lab.tscn"])
	for path: String in scenes:
		assert_false(get_tree().physics_interpolation, "off before %s" % path)
		var scene := await _play(path)
		await idle(2)
		assert_true(get_tree().physics_interpolation, "%s: the nodes" % path)
		for f: BulletFactory2D in scene.find_children("*", "BulletFactory2D", true, false):
			assert_true(f.is_physics_interpolation_active(), "%s: the bullets" % path)
		scene.queue_free()
		await idle(2)
		assert_false(get_tree().physics_interpolation, "%s puts it back" % path)


## The README's table, the launcher and the folder tell of the same examples.
func test_the_readme_and_the_launcher_know_every_example() -> void:
	var readme := FileAccess.get_file_as_string(ProjectSettings.globalize_path("res://").path_join("../README.md"))
	var menu := FileAccess.get_file_as_string("res://main.tscn")
	var rows := []
	for found in RegEx.create_from_string("(?m)^\\| `(\\d\\d_\\w+)` \\|").search_all(readme):
		rows.append(found.get_string(1))
	var names := ["00_first_game"]
	for path: String in _example_scenes():
		names.append(path.get_file().get_basename())
	assert_eq(rows, names, "one row each, in order")
	for example: String in names:
		assert_string_contains(menu, "/%s.tscn\"" % example)
	assert_eq(menu.count("scene = \"res://examples/"), names.size() + 3, "a card for each, and three games")


## The hint and the README: Shift is slow and shows the hitbox. Without it no dot lies on the tank.
func test_focusing_shows_the_hitbox() -> void:
	var scene := await _play("res://examples/01_ring_turret.tscn")
	var dot: Sprite2D = scene.player.get_node("HitboxDot")
	await idle(30)
	assert_eq(dot.modulate.a, 0.0, "hidden")
	_key(KEY_SHIFT, true)
	await idle(30)
	assert_eq(dot.modulate.a, 1.0, "shown while focusing")
	_key(KEY_SHIFT, false)
	await idle(30)
	assert_eq(dot.modulate.a, 0.0, "hidden again")
	scene.queue_free()
	await idle(2)


## The first status and the number keys should have no new shader to draw.
func test_status_lab_prepares_the_scripted_effects_before_play() -> void:
	var scene := await _play("res://examples/24_status_lab.tscn")
	var lab: BulletFactory2D = scene.factory
	await idle(10)
	for status: BulletStatus2D in scene.statuses:
		lab.warm_up(status)
	for explosion: BulletExplosion2D in scene.explosions:
		lab.warm_up(explosion)
	assert_eq(lab.debug_get_warm_up_draws(), 0, "no new shader for a status or a number key")
