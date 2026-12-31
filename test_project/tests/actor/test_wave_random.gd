extends BlastTest
## BulletWave2D.sends = At Random: whoever comes next is rolled by the weights
## of the children, so that a wave with max_alive is a horde that refills.


var _waves: Array[BulletWave2D] = []


## Children that were never rolled wait outside of the tree until their wave goes.
func _free_waves() -> void:
	for wave in _waves:
		wave.free()
	_waves.clear()


## One child per name; the health tells the copies apart (Godot renames them).
func _horde(alive: int, weights: Dictionary, kinds := ["Slime", "Bat"]) -> BulletWave2D:
	var wave := BulletWave2D.new()
	for i in kinds.size():
		var foe := BulletActor2D.new()
		foe.name = kinds[i]
		foe.max_health = i + 1
		wave.add_child(foe)
	wave.sends = BulletWave2D.SENDS_AT_RANDOM
	wave.weights = weights
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	wave.seed = 5
	wave.max_alive = alive
	wave.max_per_frame = 0
	wave.repeat = 0
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 0.0
	add_child(wave)
	_waves.append(wave)
	return wave


func _kinds(wave: BulletWave2D) -> Array:
	return wave.get_children().filter(func(foe: Node) -> bool: return not foe.is_queued_for_deletion()).map(func(foe: BulletActor2D) -> int: return int(foe.max_health))


func _kill_all(wave: BulletWave2D) -> void:
	for foe: BulletActor2D in wave.get_children():
		foe.kill()


func test_the_weights_decide_who_comes() -> void:
	var wave := _horde(400, { "Slime": 3, "Bat": 1 })
	await idle(3)
	assert_eq(wave.get_alive_count(), 400)
	assert_between(_kinds(wave).count(1), 270, 330, "three of four")
	_kill_all(wave)
	await idle(3)
	assert_eq(wave.get_alive_count(), 400, "refilled")
	_free_waves()


func test_equal_weights_roll_the_same_series_at_extreme_scales() -> void:
	var normal := _horde(64, { "Slime": 1.0, "Bat": 1.0 })
	var huge := _horde(64, { "Slime": 1e308, "Bat": 1e308 }) # their sum overflows
	var smallest := pow(2.0, -1074) # the least positive double
	var tiny := _horde(64, { "Slime": smallest, "Bat": smallest })
	await idle(3)
	assert_eq(_kinds(huge), _kinds(normal), "huge")
	assert_eq(_kinds(tiny), _kinds(normal), "tiny")
	_free_waves()


func test_every_child_is_the_default_and_rolls_nothing() -> void:
	assert_eq(ClassDB.class_get_property_default_value(&"BulletWave2D", &"sends"), BulletWave2D.SENDS_EVERY_CHILD)
	var wave := _horde(10, { "Slime": 0 })
	wave.sends = BulletWave2D.SENDS_EVERY_CHILD
	await idle(3)
	assert_eq(_kinds(wave), [1, 2, 1, 2, 1, 2, 1, 2, 1, 2])
	_free_waves()


func test_a_missing_weight_is_one_and_zero_never_comes() -> void:
	var wave := _horde(100, { "Bat": 0.0 }, ["Slime", "Bat", "Ghost"])
	await idle(3)
	var kinds := _kinds(wave)
	assert_eq(kinds.count(2), 0)
	assert_between(kinds.count(3), 35, 65)
	_free_waves()


func test_weights_and_max_alive_change_while_it_runs() -> void:
	var wave := _horde(20, { "Slime": 0, "Bat": 0 })
	await idle(3)
	assert_eq(wave.get_alive_count(), 0, "all 0: nobody comes")
	wave.weights["Bat"] = 1
	assert_eq(wave.weights, { &"Slime": 0.0, &"Bat": 1.0 } as Dictionary[StringName, float])
	await idle(3)
	assert_eq(_kinds(wave).count(2), 20)
	wave.weights["Bat"] = -INF # counts as 0
	wave.weights["Slime"] = 1.0
	wave.max_alive = 50
	await idle(3)
	assert_eq(_kinds(wave).count(2), 20)
	assert_eq(_kinds(wave).count(1), 30)
	wave.max_alive = 5
	_kill_all(wave)
	await idle(3)
	assert_eq(_kinds(wave), [1, 1, 1, 1, 1])
	_free_waves()


func test_a_round_has_as_many_as_there_are_children() -> void:
	var wave := _horde(0, { "Slime": 1, "Bat": 0 }, ["Slime", "Bat", "Ghost"])
	wave.repeat = 2
	wave.repeat_delay_sec = 0.05
	await idle(10)
	assert_eq(_kinds(wave).size(), 6)
	_free_waves()


func test_the_same_seed_sends_the_same() -> void:
	var one := _horde(60, {})
	var two := _horde(60, {})
	await idle(3)
	var first := _kinds(one)
	assert_eq(_kinds(two), first)
	one.restart()
	await idle(3)
	assert_eq(_kinds(one), first, "from the beginning again")
	_free_waves()


func test_announced_ones_are_rolled_too() -> void:
	var wave := _horde(50, { "Slime": 0 })
	wave.spawn_warning_sec = 0.05
	await idle(12)
	assert_eq(_kinds(wave).count(2), 50)
	_free_waves()


func test_bad_weights_keep_the_old_ones() -> void:
	var wave := _horde(1, { "Bat": 2 })
	for bad: Dictionary in [{ "Bat": -1 }, { "Bat": INF }, { "Bat": NAN }, { "Bat": "much" }, { 3: 1 }]:
		wave.weights = bad
		expect_error("BulletWave2D: weights must give names of children finite numbers >= 0, keeping the old value.")
		assert_eq(wave.weights, { &"Bat": 2.0 } as Dictionary[StringName, float])
	_free_waves()


func test_a_name_nobody_has_is_a_warning() -> void:
	var wave: BulletWave2D = BulletWave2D.new()
	var foe := BulletActor2D.new()
	foe.name = "Slime"
	_waves.append(wave)
	wave.add_child(foe)
	wave.sends = BulletWave2D.SENDS_AT_RANDOM
	wave.weights = { "Slime": 1, "Slmie": 2 }
	assert_eq(Array(wave.get_setup_warnings()), ["weights names \"Slmie\", but no child is called that."])
	_free_waves()
