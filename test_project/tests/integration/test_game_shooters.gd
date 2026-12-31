extends BlastTest
## The two shooters (examples/games/starfall, void_runner) play: the level
## scene brings the enemy scenes, one factory handler deals every hit, a dying
## enemy's bullets and a bomb's bullets become gems that are collected, near
## misses graze, every boss runs all its phases and every attack of them
## without an error or a warning (emitter bullets, flocks and lasers
## included), lives run out to a game over, the last boss wins, power-ups
## upgrade the weapon spawners, and a restart starts clean.
## own process: long

const STARFALL := "res://examples/games/starfall/starfall.tscn"
const RUNNER := "res://examples/games/void_runner/void_runner.tscn"
const FIGHTER := preload("res://examples/games/common/shooter/enemies/fighter.tscn")
const STARFALL_BOSSES := ["warden", "hive", "sovereign"]
const RUNNER_BOSSES := ["gatekeeper", "dreadnought"]


func _play(path: String) -> Node:
	H.audio_used = true
	var game: Node = (load(path) as PackedScene).instantiate()
	add_in_own_world(game)
	(game.get_viewport() as SubViewport).size = Vector2i(1152, 648)
	await idle(2)
	if "save_name" in game:
		game.save_name = "" # a test never writes the player's best score
	return game


func _end(game: Node) -> void:
	Input.action_release(&"player_shoot")
	game.queue_free()
	await idle(3)


func _texts(root: Node) -> String:
	var texts := []
	for n in root.find_children("*", "Label", true, false):
		texts.append((n as Label).text)
	return " | ".join(texts)


func test_the_title_card_waits_then_the_level_brings_enemies(path: String = use_parameters([STARFALL, RUNNER])) -> void:
	var game := await _play(path)
	await physics(120)
	assert_false(game.playing, "nothing starts before the player does")
	assert_eq(game.enemies.get_child_count(), 0, "no enemies behind the title card")
	assert_false(game.player.can_fire, "no shooting either")
	game.begin()
	for i in 600:
		await physics(1)
		if game.enemies.get_child_count() > 0:
			break
	assert_gt(game.enemies.get_child_count(), 0, "the level spawns the first enemies")
	await _end(game)


func test_shooting_an_enemy_scores_and_turns_its_bullets_into_gems() -> void:
	var game := await _play(STARFALL)
	var game_factory: BulletFactory2D = game.get_node("BulletFactory2D")
	game.begin()
	game.level.stop() # this test brings its own enemy
	var enemy: Node2D = game.spawn_enemy(FIGHTER, Vector2(576, -60), Vector2(576, 200), 30.0)
	for i in 240: # it arrives and opens fire
		game.player.make_invulnerable(1.0)
		await physics(1)
		if game_factory.count_bullets_in_circle(Vector2.ZERO, 1.0e6, game.PLAYER_LAYER) >= 24:
			break
	assert_gt(game_factory.count_bullets_in_circle(Vector2.ZERO, 1.0e6, game.PLAYER_LAYER), 0, "the enemy fires")
	game.player.global_position = Vector2(576, 540)
	Input.action_press(&"player_shoot")
	for i in 600:
		game.player.make_invulnerable(1.0)
		await physics(1)
		if not is_instance_valid(enemy):
			break
	Input.action_release(&"player_shoot")
	assert_false(is_instance_valid(enemy), "the player's shots destroyed it (one handler, custom-data damage)")
	assert_gte(game.score, 250, "the kill scored")
	for i in 300:
		game.player.make_invulnerable(1.0)
		await physics(1)
		if game.gems > 0:
			break
	assert_gt(game.gems, 0, "its bullets became gems and flew to the player")
	expect_no_errors()
	await _end(game)


func test_grazing_scores_and_a_hit_costs_a_life() -> void:
	var game := await _play(STARFALL)
	game.begin()
	game.level.stop()
	game.spawn_enemy(FIGHTER, Vector2(576, -60), Vector2(576, 200), 60.0)
	game.player.global_position = Vector2(576, 330)
	var lives: int = game.lives
	for i in 900:
		await physics(1)
		if game.grazes > 0 and game.lives < lives:
			break
	assert_gt(game.grazes, 0, "near misses graze")
	assert_lt(game.lives, lives, "a hit costs a life")
	assert_true(game.player.is_invulnerable(), "and a moment of invulnerability")
	await _end(game)


func test_the_bomb_turns_bullets_into_gems_until_none_are_left() -> void:
	var game := await _play(STARFALL)
	var game_factory: BulletFactory2D = game.get_node("BulletFactory2D")
	game.begin()
	game.level.stop()
	game.spawn_enemy(FIGHTER, Vector2(576, -60), Vector2(576, 160), 60.0)
	for i in 300:
		game.player.make_invulnerable(1.0)
		await physics(1)
		if game_factory.count_bullets_in_circle(Vector2.ZERO, 1.0e6, game.PLAYER_LAYER) >= 24:
			break
	var bombs: int = game.bombs
	assert_gt(game.bomb(), 0, "the bomb made gems")
	assert_eq(game.bombs, bombs - 1, "one bomb spent")
	assert_eq(game_factory.get_nearest_bullet(Vector2.ZERO, 1.0e6, game.PLAYER_LAYER), {}, "nothing dangerous is left")
	while game.bombs > 0:
		game.bomb()
	assert_eq(game.bomb(), 0, "no bombs left: nothing happens")
	assert_eq(game.bombs, 0, "never below zero")
	await physics(120)
	assert_gt(game.gems, 0, "the gems were collected")
	await _end(game)


## Every phase and every attack of a boss runs for a while without an error
## or a warning; the boss dies when its health is gone.
func _fight(game: Node, boss_scene: String) -> void:
	game.begin()
	game.level.stop()
	var boss: Node2D = game.spawn_enemy(load(boss_scene), Vector2(576, -170), Vector2(576, 150), 0.0)
	var name: String = boss.boss_name
	var seen := []
	boss.phase_started.connect(func(phase: Node) -> void: seen.append(phase))
	for i in 200:
		await physics(1)
		if boss.phase != null:
			break
	assert_eq(boss.phase, boss.phases[0], "%s arrives and opens with its first phase" % name)
	for phase: Node in boss.phases:
		if phase != boss.phases[0]:
			boss.health.take_damage(boss.health.health - int(boss.health.max_health * phase.starts_below) + 1)
		assert_eq(boss.phase, phase, "%s is in phase %s" % [name, phase.name])
		for attack in phase.get_child_count():
			phase.play_attack(attack)
			for i in 200:
				game.player.make_invulnerable(1.0)
				await physics(1)
			assert_gt((game.get_node("BulletFactory2D") as BulletFactory2D).get_active_bullet_count(), 0, "%s %s attack %s fires" % [name, phase.name, phase.get_child(attack).name])
	assert_eq(seen, boss.phases, "%s announced every phase once, in order" % name)
	expect_no_errors()
	expect_warning_sequence([])
	var score: int = game.score
	boss.health.take_damage(1000000)
	assert_gte(game.score - score, boss.score, "%s is defeated and scores" % name)
	for i in 120:
		game.player.make_invulnerable(1.0)
		await physics(1)
	assert_false(is_instance_valid(boss), "and gone")
	assert_null(game.boss, "the game let it go")
	assert_eq((game.get_node("BulletFactory2D") as BulletFactory2D).get_nearest_bullet(Vector2.ZERO, 1.0e6, game.PLAYER_LAYER), {}, "its bullets became gems")
	assert_eq((game.get_node("BulletFactory2D") as BulletFactory2D).get_active_laser_count(), 0, "its beams ended")


func test_every_starfall_boss_runs_all_its_attacks(which: String = use_parameters(STARFALL_BOSSES)) -> void:
	var game := await _play(STARFALL)
	await _fight(game, "res://examples/games/starfall/bosses/%s.tscn" % which)
	await _end(game)


func test_every_void_runner_boss_runs_all_its_attacks(which: String = use_parameters(RUNNER_BOSSES)) -> void:
	var game := await _play(RUNNER)
	await _fight(game, "res://examples/games/void_runner/bosses/%s.tscn" % which)
	await _end(game)


## Every spawn of a level names an enemy scene, stages hold waves, and the
## level brings every boss of its game.
func test_the_levels_are_complete(path: String = use_parameters([STARFALL, RUNNER])) -> void:
	var game := await _play(path)
	var bosses := []
	assert_gt(game.level.get_child_count(), 0, "stages")
	for stage: Node in game.level.get_children():
		assert_gt(stage.get_child_count(), 0, "%s has waves" % stage.name)
		for wave: Node in stage.get_children():
			assert_gt(wave.get_child_count(), 0, "%s/%s brings enemies" % [stage.name, wave.name])
			for spawn: Node in wave.get_children():
				assert_not_null(spawn.enemy, "%s names its enemy scene" % spawn.name)
				if spawn.enemy != null and spawn.enemy.resource_path.contains("/bosses/"):
					bosses.append(spawn.enemy.resource_path.get_file().get_basename())
					assert_false(spawn.scale_with_stage, "a boss keeps its health")
	assert_eq(bosses, STARFALL_BOSSES if path == STARFALL else RUNNER_BOSSES, "every boss, in order")
	await _end(game)


func test_the_last_step_wins_and_losing_every_life_ends_the_game() -> void:
	var game := await _play(STARFALL)
	game.begin()
	game.level.stop()
	game.level.finished.emit()
	for i in 120:
		await physics(1)
		if game.over:
			break
	assert_true(game.over, "the end of the level ends the game")
	assert_string_contains(_texts(game), "VICTORY", "with the victory card")
	assert_gte(game.score, game.lives * 5000, "lives and bombs left pay a bonus")
	await _end(game)
	game = await _play(STARFALL)
	game.begin()
	game.level.stop()
	game.lives = 1
	game.player_hit()
	assert_true(game.over, "the last life ends the game")
	assert_false(game.player.visible, "the ship is gone")
	assert_string_contains(_texts(game), "GAME OVER", "with the game over card")
	assert_eq(game.bomb(), 0, "no bombs after the end")
	await physics(30)
	await _end(game)


func test_formations_follow_their_path_and_carriers_drop_power_ups() -> void:
	var game := await _play(RUNNER)
	game.begin()
	game.level.stop()
	var formation: Path2D = game.level.find_children("*", "Path2D", true, false)[0]
	formation.count = 4
	var ships: Array[Node2D] = formation.spawn(game.enemies)
	for ship in ships:
		game.add_enemy(ship)
	assert_eq(ships.size(), 4, "four ships")
	assert_true(ships[3].carrier, "the last one carries the power-up")
	var curve: Curve2D = formation.curve
	for i in 90:
		game.player.make_invulnerable(1.0)
		await physics(1)
	for ship: Node2D in ships:
		var at := formation.to_local(ship.global_position)
		assert_lt(at.distance_to(curve.sample_baked(curve.get_closest_offset(at))), 1.0, "every ship is on the path")
	assert_gt(curve.get_closest_offset(formation.to_local(ships[0].global_position)), curve.get_closest_offset(formation.to_local(ships[3].global_position)), "in file, the leader ahead")
	var carrier: Node2D = ships[3]
	game.player.global_position = carrier.global_position + Vector2(0, 30) # right under it: the drop falls onto the ship
	carrier.health.take_damage(1000)
	assert_eq(game.power, 1, "power 1 before the pickup")
	for i in 120:
		game.player.make_invulnerable(1.0)
		await physics(1)
		if game.power > 1:
			break
	assert_eq(game.power, 2, "flying into the power-up levels the guns up")
	await _end(game)


func test_power_levels_change_the_weapon_spawners() -> void:
	var game := await _play(RUNNER)
	game.begin()
	game.level.stop()
	var rapid: BulletSpawner2D = game.player.weapons[0]
	assert_eq(rapid.helper_bullets_amount, 2, "level 1: two bolts")
	for i in 4:
		game.power_up()
	assert_eq(game.power, 5, "level 5 is the top")
	assert_eq(rapid.helper_bullets_amount, 5, "five bolts")
	assert_eq(game.player.extra_weapons, [2, 1] as Array[int], "homing missiles and the spread fire along")
	var bombs: int = game.bombs
	game.power_up()
	assert_eq(game.power, 5, "no level 6")
	assert_eq(game.bombs, bombs + 1, "a bomb instead")
	Input.action_press(&"player_shoot")
	await physics(40)
	Input.action_release(&"player_shoot")
	for index: int in [0, 1, 2]:
		assert_gt(game.player.weapons[index].get_volleys_fired(), 0, "weapon %d fires" % index)
	assert_eq(game.player.weapons[3].get_volleys_fired(), 0, "the nova stays silent")
	expect_warning_sequence([]) # homing missiles with nobody to chase are quiet (homing_warn_when_no_target off)
	game.player_hit()
	assert_eq(game.power, 4, "a hit costs a level")
	await _end(game)


func test_a_full_stage_start_runs_clean(path: String = use_parameters([STARFALL, RUNNER])) -> void:
	var game := await _play(path)
	game.begin()
	Input.action_press(&"player_shoot")
	for i in 1500: # 25 seconds of the real level, the ship sweeping under it
		game.player.make_invulnerable(1.0)
		game.player.global_position = Vector2(576 + 380 * sin(i * 0.02), 540)
		await physics(1)
	Input.action_release(&"player_shoot")
	assert_gt(game.score, 0, "enemies were shot down")
	expect_no_errors()
	expect_warning_sequence([])
	await _end(game)


func test_gems_earn_extra_lives() -> void:
	var game := await _play(STARFALL)
	game.begin()
	game.level.stop()
	var lives: int = game.lives
	game.gems = game.gems_per_extra_life - 1
	game._on_gem_collected(game.player, Vector2.ZERO, null, 0, 1)
	assert_eq(game.lives, lives + 1, "crossing the gem mark gives a life")
	game._on_gem_collected(game.player, Vector2.ZERO, null, 0, 1)
	assert_eq(game.lives, lives + 1, "once per mark")
	await _end(game)


## R restarts while playing (the pause menu must leave the key to the game)
## and Esc / P / R-while-paused are the pause menu's.
func test_the_pause_menu_takes_only_its_own_keys() -> void:
	var game := await _play(STARFALL)
	game.begin()
	var viewport := game.get_viewport()
	var key := InputEventKey.new()
	key.pressed = true
	key.physical_keycode = KEY_R
	game.pause_menu._unhandled_key_input(key)
	assert_false(viewport.is_input_handled(), "R while playing is left to the game (restart)")
	assert_false(game.get_tree().paused, "and nothing pauses")
	key.physical_keycode = KEY_P
	game.pause_menu._unhandled_key_input(key)
	assert_true(game.get_tree().paused, "P pauses")
	game.pause_menu._unhandled_key_input(key)
	assert_false(game.get_tree().paused, "P again resumes")
	await _end(game)


## Smooth on every monitor: the games run with Godot's physics interpolation
## on, the factory follows it, and leaving the scene puts the switch back.
func test_games_run_interpolated_and_restore_the_switch(path: String = use_parameters([STARFALL, RUNNER, "res://examples/games/neon_bastion/neon_bastion.tscn", "res://examples/01_ring_turret.tscn"])) -> void:
	assert_false(get_tree().physics_interpolation, "off outside the showcase scenes")
	var game := await _play(path)
	await physics(3)
	assert_true(get_tree().physics_interpolation, "the scene turned Godot's interpolation on")
	assert_true((game.get_node("BulletFactory2D") as BulletFactory2D).is_physics_interpolation_active(), "the factory follows it (Follow Project)")
	await _end(game)
	assert_false(get_tree().physics_interpolation, "restored on the way out")


## The ground scrolls with every drawn frame, and so do the craters and sandbags on it.
## Smoothed between physics ticks as well they lagged behind it, and the one that came
## back at the other end of the screen raced across the fight (two to five frames above 60 Hz).
func test_the_props_at_the_edge_move_with_the_ground(path: String = use_parameters([STARFALL, RUNNER])) -> void:
	var game := await _play(path)
	var props: Node = game.get_node("Battlefield/EdgeProps")
	assert_true(props.visible, "this game shows them")
	assert_gt(props.get_child_count(), 0, "craters and sandbags")
	for prop: Node in props.get_children():
		assert_false(prop.is_physics_interpolated(), "%s is moved in _process" % prop.name)
	await _end(game)


func test_the_title_card_names_the_bosses_that_come() -> void:
	var game := await _play(RUNNER)
	var card := _texts(game.get_node("HUD/TitleCard")).to_lower()
	for boss: String in RUNNER_BOSSES:
		assert_string_contains(card, boss)
	for boss: String in STARFALL_BOSSES:
		assert_false(card.contains(boss), "%s belongs to the other game" % boss)
	await _end(game)
