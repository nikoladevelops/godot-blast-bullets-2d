extends BlastTest
## BulletFactory2D.set_time_scale_for_mask: slow motion for everything that
## can hit some layers and nothing else: bullets and lasers of any owner, new
## ones from their first tick, and the clocks of the spawners that fire them,
## each exactly once on top of every other time scale.

const DT := 1.0 / 60.0
const PLAYER := 1
const ENEMY := 4


func _bullets(mask: int, speed := 120.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(2, speed, 30.0)
	d.collision_mask = mask
	return d


func _gun(mask: int, interval := 0.1) -> BulletSpawner2D:
	var sp := make_spawner(_bullets(mask), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.process_callback = BulletSpawner2D.PROCESS_PHYSICS
	sp.shoot_interval_sec = interval
	return sp


## How far bullet 0 flies in `ticks` ticks.
func _flown(v: BulletVolley2D, ticks := 10) -> float:
	var from: Vector2 = v.get_bullet_transform(0).origin
	step_factory(ticks, DT)
	return v.get_bullet_transform(0).origin.distance_to(from)


func test_only_what_can_hit_the_mask_slows_down() -> void:
	var at_player: BulletVolley2D = factory.spawn_volley(_bullets(PLAYER))
	var at_both: BulletVolley2D = factory.spawn_volley(_bullets(PLAYER | ENEMY))
	var at_enemy: BulletVolley2D = factory.spawn_volley(_bullets(ENEMY))
	var full := 120.0 * 10 * DT
	assert_almost_eq(_flown(at_player), full, 0.01, "full speed before")
	factory.set_time_scale_for_mask(PLAYER, 0.25)
	assert_eq(factory.get_time_scale_for_mask(PLAYER), 0.25, "reads back")
	assert_almost_eq(_flown(at_player), full * 0.25, 0.01, "slowed")
	assert_almost_eq(_flown(at_both), full * 0.25, 0.01, "one shared layer is enough")
	assert_almost_eq(_flown(at_enemy), full, 0.01, "the mage's own bullets fly on")
	var newcomer: BulletVolley2D = factory.spawn_volley(_bullets(PLAYER))
	assert_almost_eq(_flown(newcomer, 1), 120.0 * DT * 0.25, 0.001, "a new one is slow from its first tick")
	newcomer.set_collision_mask(ENEMY)
	assert_almost_eq(_flown(newcomer), full, 0.01, "a bullet that changes sides (parried) leaves the slow motion")
	factory.set_time_scale_for_mask(PLAYER, 0.0)
	assert_eq(_flown(at_player), 0.0, "0 stops them")
	factory.set_time_scale_for_mask(PLAYER, 1.0)
	assert_eq(factory.get_time_scale_for_mask(PLAYER), 1.0, "over")
	assert_almost_eq(_flown(at_player), full, 0.01, "full speed again")


## Every time scale counts once, whatever order they are set in.
func test_it_multiplies_with_every_other_time_scale() -> void:
	var sp := _gun(PLAYER)
	assert_true(sp.shoot_once(), "fires")
	var v: BulletVolley2D = factory.get_volleys_owned_by(sp)[0]
	step_factory(1, DT)
	factory.set_time_scale_for_mask(PLAYER, 0.5)
	factory.time_scale = 0.5
	sp.time_scale = 0.8
	v.set_time_scale(0.5)
	assert_almost_eq(_flown(v), 120.0 * 10 * DT * 0.5 * 0.5 * 0.8 * 0.5, 0.01, "factory x spawner x volley x mask")
	assert_almost_eq(sp.get_process_time_scale(), 0.5 * 0.5 * 0.8, 0.0001, "the spawner's clock: factory x own x mask")
	factory.set_time_scale_for_mask(PLAYER | ENEMY, 0.5)
	assert_almost_eq(sp.get_process_time_scale(), 0.5 * 0.5 * 0.5 * 0.8, 0.0001, "another entry that matches counts too")
	factory.clear_time_scales_for_masks()
	assert_almost_eq(sp.get_process_time_scale(), 0.5 * 0.8, 0.0001, "all of them dropped")


## A slowed gun fires slower and its bullets fly slower: the pattern on the
## screen stays the same, only slower.
func test_guns_slow_down_with_their_bullets() -> void:
	var enemy := _gun(PLAYER)
	var mage := _gun(ENEMY)
	watch_signals(enemy)
	watch_signals(mage)
	factory.set_time_scale_for_mask(PLAYER, 0.25)
	enemy.set_shooting_enabled(true)
	mage.set_shooting_enabled(true)
	for i in 120:
		await physics()
	enemy.set_shooting_enabled(false)
	mage.set_shooting_enabled(false)
	var slow: int = get_signal_emit_count(enemy, "volley_fired")
	var fast: int = get_signal_emit_count(mage, "volley_fired")
	assert_between(fast, 19, 21, "two seconds of ten shots a second")
	assert_between(slow, 5, 6, "a quarter of them")
	await idle(2)
	var places: Array = []
	for v: BulletVolley2D in factory.get_volleys_owned_by(enemy):
		places.append(v.get_bullet_transform(0).origin.x)
	places.sort()
	for i in range(1, places.size()):
		assert_almost_eq(places[i] - places[i - 1], 12.0, 0.05, "still 120 px/s x 0.1 s apart")
	factory.set_time_scale_for_mask(PLAYER, 0.0)
	var before: int = get_signal_emit_count(enemy, "volley_fired")
	enemy.set_shooting_enabled(true)
	for i in 60:
		await physics()
	assert_eq(get_signal_emit_count(enemy, "volley_fired"), before, "a stopped gun fires nothing")


func test_lasers_and_their_guns_slow_down_too() -> void:
	var at_player := H.make_laser(0.5, 0.0, 10.0, 0.0)
	at_player.collision_mask = PLAYER
	var at_enemy := H.make_laser(0.5, 0.0, 10.0, 0.0)
	at_enemy.collision_mask = ENEMY
	var t: Array[Transform2D] = [Transform2D.IDENTITY]
	var slow := factory.spawn_laser(at_player, t)
	var fast := factory.spawn_laser(at_enemy, t)
	factory.set_time_scale_for_mask(PLAYER, 0.5)
	step_factory(40, DT)
	assert_eq(fast.get_phase(), LaserVolley2D.PHASE_ACTIVE, "charged in half a second")
	assert_eq(slow.get_phase(), LaserVolley2D.PHASE_CHARGING, "still charging")
	step_factory(24, DT)
	assert_eq(slow.get_phase(), LaserVolley2D.PHASE_ACTIVE, "charged in one second")
	var gun := LaserSpawner2D.new()
	gun.shooting_enabled = false
	gun.laser_data = at_player
	add(gun)
	assert_eq(gun.get_process_time_scale(), 0.5, "its gun's clock")
	gun.laser_data = null
	assert_eq(gun.get_process_time_scale(), 1.0, "a gun without a laser hits nobody")


## Coins fly to the player: they are collected, never dodged.
func test_pickups_keep_their_speed() -> void:
	var player: Node2D = add(Node2D.new())
	player.position = Vector2(4000, 0)
	var coin := BulletPickupData2D.new()
	coin.collect_on_collision = true
	coin.collision_mask = PLAYER
	var volleys: Array = factory.spawn_pickups(coin, [Transform2D.IDENTITY] as Array[Transform2D], player, Vector2(100, 0))
	var v: BulletVolley2D = volleys[0]
	assert_eq(v.get_collision_mask() & PLAYER, PLAYER, "it touches the player")
	factory.set_time_scale_for_mask(PLAYER, 0.0)
	assert_gt(_flown(v), 1.0, "it flies on")
	v.disable_bullet(0)


func test_broken_values_are_refused() -> void:
	for bad: int in [0, -1, 1 << 32]:
		factory.set_time_scale_for_mask(bad, 0.5)
		expect_error_sequence(["set_time_scale_for_mask: can_hit_mask must be between 1 and 4294967295 (time_scale slows everything), nothing changed."])
	factory.set_time_scale_for_mask(PLAYER, 0.5)
	for bad: float in [NAN, INF, -0.5]:
		factory.set_time_scale_for_mask(PLAYER, bad)
		expect_error_sequence(["set_time_scale_for_mask: time_scale must be a finite number >= 0, keeping the old value."])
	assert_eq(factory.get_time_scale_for_mask(PLAYER), 0.5, "kept")
	factory.reset()
	assert_eq(factory.get_time_scale_for_mask(PLAYER), 0.5, "a reset keeps it, like time_scale")
	factory.set_time_scale_for_mask(1 << 31, 0.5)
	assert_eq(factory.get_time_scale_for_mask(1 << 31), 0.5, "layer 32 works")
