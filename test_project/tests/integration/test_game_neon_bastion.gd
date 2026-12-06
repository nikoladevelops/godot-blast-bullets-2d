extends BlastTest
## The tower defense game (examples/games/neon_bastion) plays: every tower
## type damages creeps through its own plugin feature (aimed bullets, homing
## missiles that split, a tracking laser, shells that burst, orbiting orbs),
## the economy holds (build, upgrade, sell, refusals), waves run to victory
## and to defeat, and a sold tower takes its bullets and beams along.

const SCENE := "res://examples/games/neon_bastion/neon_bastion.tscn"


func _play() -> Node:
	H.audio_used = true
	var game: Node = (load(SCENE) as PackedScene).instantiate()
	add_in_own_world(game)
	(game.get_viewport() as SubViewport).size = Vector2i(1152, 648)
	await idle(2)
	game.save_name = "" # a test never writes the player's best score
	game.begin()
	game._next_wave_in = 1.0e9 # waves start when the test says so
	await idle(1)
	return game


func _end(game: Node) -> void:
	game.queue_free()
	await idle(3)


## A creep parked on the road next to `pad`, with plenty of health.
func _dummy(game: Node, pad: int) -> Node:
	var creep: Node = game._spawn_creep("brute")
	creep.max_health = 100000
	creep.health = 100000
	creep.speed = 0.0
	var at: Vector2 = game._pads[pad].position
	creep.progress = game.path.curve.get_closest_offset(at)
	return creep


func test_every_tower_type_hurts_creeps(kind: String = use_parameters(["gatling", "missile", "tesla", "mortar", "halo"])) -> void:
	var game := await _play()
	game.gold = 1000
	assert_true(game.build(2, kind), "%s is built" % kind) # pad 3 sits 90 px under the road
	var creep := _dummy(game, 2)
	var tower: Node2D = game.towers[2]
	assert_lt(tower.position.distance_to(creep.global_position), tower.range_px, "the dummy stands in range")
	for i in 600:
		await physics(1)
		if creep.health < creep.max_health:
			break
	assert_lt(creep.health, creep.max_health, "the %s tower damaged the creep" % kind)
	assert_eq((creep.max_health - creep.health) % tower.damage[0], 0, "in steps of its tier-1 damage")
	expect_no_errors()
	await _end(game)


func test_build_upgrade_and_sell_move_the_gold() -> void:
	var game := await _play()
	game.gold = 300
	assert_true(game.build(0, "gatling"), "built")
	assert_eq(game.gold, 220, "the gatling costs 80")
	assert_false(game.build(0, "missile"), "a pad holds one tower")
	assert_eq(game.gold, 220, "a refused build costs nothing")
	var tower: Node2D = game.towers[0]
	var interval: float = tower.weapon.shoot_interval_sec
	assert_true(game.upgrade(0), "upgraded")
	assert_eq(tower.tier, 2, "tier 2")
	assert_eq(game.gold, 160, "the upgrade costs 60")
	assert_lt(tower.weapon.shoot_interval_sec, interval, "tier 2 fires faster")
	assert_eq(tower.weapon.helper_bullets_amount, 2, "and two bolts per shot")
	game.gold = 10
	assert_false(game.upgrade(0), "no gold, no upgrade")
	assert_false(game.build(1, "tesla"), "no gold, no tower")
	assert_true(game.sell(0), "sold")
	assert_eq(game.gold, 10 + 84, "selling returns 60 % of what was spent (140)")
	assert_false(game.towers.has(0), "the pad is free again")
	await _end(game)


func test_selling_a_tower_takes_its_shots_along() -> void:
	var game := await _play()
	var game_factory: BulletFactory2D = game.get_node("BulletFactory2D")
	game.gold = 2000
	game.build(0, "halo")
	game.build(1, "tesla")
	_dummy(game, 1)
	for i in 240:
		await physics(1)
		if game_factory.get_active_bullet_count() > 0 and game_factory.get_active_laser_count() > 0:
			break
	assert_gt(game_factory.get_active_bullet_count(), 0, "the halo's orbs fly")
	assert_gt(game_factory.get_active_laser_count(), 0, "the tesla's beam is out")
	game.sell(0)
	game.sell(1)
	await physics(40) # the beam fades out (orphaned_lasers), the orbs are cleared (orphaned_volleys)
	assert_eq(game_factory.get_active_bullet_count(), 0, "no orb outlives its tower")
	assert_eq(game_factory.get_active_laser_count(), 0, "no beam either")
	expect_no_errors()
	await _end(game)


func test_a_wave_pays_and_the_last_one_wins() -> void:
	var game := await _play()
	game.gold = 5000
	for pad in game._pads.size():
		game.build(pad, ["gatling", "missile", "tesla", "mortar", "halo"][pad % 5])
		game.upgrade(pad)
		game.upgrade(pad)
	var gold_before: int = game.gold
	game.start_wave()
	assert_eq(game.wave, 1, "wave 1 runs")
	for i in 3000:
		await physics(1)
		if not game._wave_running:
			break
	assert_false(game._wave_running, "the towers cleared wave 1")
	assert_gt(game.gold, gold_before, "kills and the wave bonus pay")
	assert_eq(game.lives, 20, "nothing got through")
	game.wave = game.WAVES.size() - 1 # jump to the final wave
	game.start_wave()
	for creep: Node in game.path.get_children(): # the test is about the ending, not the balance
		creep.health = 1
	for i in 6000:
		await physics(1)
		for creep: Node in game.path.get_children():
			creep.health = mini(creep.health, 1)
		if game.over:
			break
	assert_true(game.over, "the last wave ends the game")
	assert_string_contains(_texts(game), "VICTORY", "with the victory card")
	await physics(30)
	await _end(game)


func test_creeps_that_get_through_cost_lives_until_defeat() -> void:
	var game := await _play()
	game.lives = 2
	for i in 2:
		var creep: Node = game._spawn_creep("scout")
		creep.progress_ratio = 0.99
	for i in 240:
		await physics(1)
		if game.over:
			break
	assert_eq(game.lives, 0, "each escaped creep cost a life")
	assert_true(game.over, "no lives left ends the game")
	assert_string_contains(_texts(game), "GAME OVER", "with the defeat card")
	await physics(30)
	await _end(game)


func test_pausing_freezes_bullets_and_creeps() -> void:
	var game := await _play()
	game.gold = 1000
	game.build(0, "gatling")
	var creep := _dummy(game, 0)
	creep.speed = 40.0
	await physics(60)
	game.pause_menu.set_paused(true)
	var progress: float = creep.progress
	var health: int = creep.health
	await physics(30)
	assert_eq(creep.progress, progress, "a paused creep stands still")
	assert_eq(creep.health, health, "and takes no damage")
	game.pause_menu.set_paused(false)
	await physics(30)
	assert_gt(creep.progress, progress, "resumed: it walks on")
	assert_false(game.get_tree().paused, "the tree runs again")
	await _end(game)


func _texts(root: Node) -> String:
	var texts := []
	for n in root.find_children("*", "Label", true, false):
		texts.append((n as Label).text)
	return " | ".join(texts)


## A tower placed rotated aims in world space: the head points at the creep
## and the weapon fires.
func test_a_rotated_tower_aims_at_the_creep() -> void:
	var game := await _play()
	game.gold = 1000
	assert_true(game.build(2, "gatling"), "built")
	var tower: Node2D = game.towers[2]
	tower.rotation = 1.2
	var creep := _dummy(game, 2)
	for i in 120:
		await physics(1)
	var wanted: float = (creep.global_position - tower.global_position).angle()
	assert_lt(absf(angle_difference(tower.head.global_rotation, wanted)), 0.05, "the head points at the creep")
	assert_true(tower.weapon.shooting_enabled, "and the weapon fires")
	await _end(game)


## A kill while the build menu is open keeps its buttons (a rebuild would
## swallow a click half way through); affordability still updates.
func test_a_kill_keeps_the_build_menu_buttons() -> void:
	var game := await _play()
	game.gold = 10
	game.select(1)
	var before: Array = game._menu_row.get_children()
	assert_gt(before.size(), 0, "the build buttons")
	assert_true(before[0].disabled, "too poor at first")
	game.gold = 1000
	var creep := _dummy(game, 2)
	game._on_creep_died(creep)
	await idle(1)
	assert_eq(game._menu_row.get_children(), before, "the same buttons")
	assert_false(before[0].disabled, "now affordable")
	await _end(game)


## The Halo fires one shield per tier change: two upgrades in one frame (a
## buy-max loop) leave ONE ring at the new tier (each change cleared now and
## shot later, stacking a ring per change), and a Halo upgraded and sold in
## one frame fires nothing for the tower that is going.
func test_a_halo_keeps_one_shield_however_fast_it_changes() -> void:
	var game := await _play()
	var game_factory: BulletFactory2D = game.get_node("BulletFactory2D")
	game.gold = 100000
	game.build(0, "halo")
	await idle(8)
	assert_true(game.upgrade(0) and game.upgrade(0), "two upgrades in one frame")
	await idle(8)
	assert_eq(game.towers[0].tier, 3, "tier 3")
	assert_eq(game_factory.debug_get_active_volleys_amount(), 1, "one shield")
	assert_eq(game_factory.get_active_bullet_count(), 8, "of the tier-3 size")
	game.build(3, "halo")
	await idle(8)
	game.upgrade(3)
	game.sell(3)
	await idle(8)
	expect_warning_sequence([])
	assert_eq(game_factory.debug_get_active_volleys_amount(), 1, "the sold Halo left no shield behind")
	expect_no_errors()
	await _end(game)
