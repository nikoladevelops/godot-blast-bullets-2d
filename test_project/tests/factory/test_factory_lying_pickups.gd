extends BlastTest
## Pickups that lie around (nobody pulls them yet): counted, listed in a circle,
## and over a limit the farthest become one that is worth as much as they were.
## Whatever is refused changes nothing, and no value is ever lost or doubled.

const FN := "BulletFactory2D.merge_lying_pickups"
const FAR := Vector2(-5000, 0)

var collected: Array = []


func before_each() -> void:
	await super()
	collected.clear()
	factory.pickup_collected.connect(func(_target: Variant, _at: Vector2, _volley: BulletVolley2D, _index: int, value: Variant) -> void:
		collected.append(value))


func after_each() -> void:
	AttachmentHookProbe2D.clear_hook()
	await super()


## Lies until somebody comes within 100 px.
func _gem(value: Variant = 1, group := &"gems") -> BulletPickupData2D:
	var gem := PickupTestHelpers.coin(value)
	gem.magnet_radius = 100.0
	gem.merge_group = group
	return gem


func _drop(gem: BulletPickupData2D, xs: Array, target: Variant = FAR) -> BulletVolley2D:
	var at: Array[Transform2D] = []
	for x: float in xs:
		at.append(Transform2D(0.0, Vector2(x, 0)))
	return factory.spawn_pickups(gem, at, target)[0]


## Everything that lies, as [x, value], sorted.
func _lying(group := &"") -> Array:
	var out: Array = []
	for entry in factory.get_lying_pickups_in_circle(Vector2.ZERO, 100000.0, group):
		for at: Vector2 in entry.positions:
			out.append([at.x, entry.volley.get_pickup_data().value])
	out.sort()
	return out


func _until(done: Callable, ticks: int) -> void:
	while ticks > 0 and not done.call():
		ticks -= 1
		await idle(1)


func test_counted_and_listed_by_group() -> void:
	assert_eq(factory.get_lying_pickup_count(), 0)
	var gems := _drop(_gem(), [0, 100, 200])
	_drop(_gem(1, &"hearts"), [50])
	PickupTestHelpers.still(factory, [Vector2.ZERO]) # a bullet is no pickup
	assert_eq(factory.get_lying_pickup_count(), 4, "every group")
	assert_eq(factory.get_lying_pickup_count(&"gems"), 3)
	assert_eq(factory.get_lying_pickup_count(&"hearts"), 1)
	assert_eq(factory.get_lying_pickup_count(&"coins"), 0)
	var near := factory.get_lying_pickups_in_circle(Vector2(100, 0), 100.0, &"gems")
	assert_eq(near.size(), 1, "one entry per volley, the form of get_bullets_in_circle")
	assert_eq(near[0], { "volley": gems, "bullet_indexes": PackedInt32Array([0, 1, 2]), "positions": PackedVector2Array([Vector2(0, 0), Vector2(100, 0), Vector2(200, 0)]) })
	assert_eq(factory.get_lying_pickups_in_circle(Vector2(50, 0), 10.0).size(), 1, "every group")
	gems.disable_bullet(1)
	assert_eq(factory.get_lying_pickup_count(&"gems"), 2)
	assert_eq(factory.get_lying_pickups_in_circle(Vector2(100, 0), 10.0), [], "nobody there")


func test_a_bad_circle_is_refused() -> void:
	assert_eq(factory.get_lying_pickups_in_circle(Vector2(NAN, 0), 10.0), [])
	expect_error("get_lying_pickups_in_circle: center must be finite and radius a finite number >= 0.")


func test_whoever_is_pulled_does_not_lie() -> void:
	_drop(_gem(), [0, 50, 3000], Vector2.ZERO)
	await idle(12) # the magnet waits 0.1 s
	assert_eq(factory.get_lying_pickup_count(), 1, "two are on their way")
	assert_eq(factory.get_lying_pickups_in_circle(Vector2.ZERO, 200.0), [])
	var from_anywhere := _gem()
	from_anywhere.magnet_radius = 0.0
	_drop(from_anywhere, [3000], Vector2.ZERO)
	assert_eq(factory.get_lying_pickup_count(), 2, "until its magnet starts")
	await idle(12)
	assert_eq(factory.get_lying_pickup_count(), 1)


func test_the_farthest_become_one_of_their_sum() -> void:
	_drop(_gem(1), [0, 100, 900])
	_drop(_gem(5), [200, 800, 700])
	var into := _gem(0)
	var one := factory.merge_lying_pickups(&"gems", 4, into, Vector2.ZERO)
	assert_eq(_lying(), [[0.0, 1], [100.0, 1], [200.0, 5], [700.0, 11]], "at the nearest of the merged ones")
	assert_eq(typeof(one.get_pickup_data().value), TYPE_INT, "whole numbers stay whole")
	assert_eq(into.value, 0, "the resource of the game stays as it is")
	assert_eq(factory.get_lying_pickup_count(&"gems"), 4)
	assert_null(factory.merge_lying_pickups(&"gems", 4, into, Vector2.ZERO), "not more than 4: nothing to do")
	one = factory.merge_lying_pickups(&"gems", 2, into, Vector2.ZERO)
	assert_eq(_lying(), [[0.0, 1], [100.0, 17]], "a merged one merges again")
	assert_eq(one.get_pickup_data().merge_group, &"gems")


func test_room_is_left_for_the_next_ones() -> void:
	_drop(_gem(1), range(0, 1000, 100))
	factory.merge_lying_pickups(&"gems", 9, _gem(), Vector2.ZERO, 5)
	assert_eq(_lying(), [[0.0, 1], [100.0, 1], [200.0, 1], [300.0, 7]], "9 - 5")


func test_other_groups_and_the_pulled_stay_out_of_it() -> void:
	_drop(_gem(1, &"hearts"), [4000, 4100])
	_drop(_gem(1, &""), [4200])
	_drop(_gem(), [0, 1000, 2000, 3000], Vector2(3000, 0))
	await idle(12)
	factory.merge_lying_pickups(&"gems", 2, _gem(), Vector2.ZERO)
	assert_eq(_lying(&"gems"), [[0.0, 1], [1000.0, 2]])
	assert_eq(_lying().size(), 5)
	await _until(func() -> bool: return collected.size() == 1, 120)
	assert_eq(collected, [1], "the pulled one arrives with its own value")


func test_fractions_and_huge_numbers_are_added() -> void:
	_drop(_gem(1), [0, 100])
	_drop(_gem(0.5), [200])
	assert_eq(factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO).get_pickup_data().value, 2.5)
	factory.clear_active_bullets()
	_drop(_gem(9223372036854775807), [0, 100])
	assert_eq(factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO).get_pickup_data().value, 18446744073709551616.0, "never wraps around")


func test_without_a_callable_only_numbers_are_added() -> void:
	_drop(_gem({ "xp": 5 }), [900, 1000])
	_drop(_gem(null), [1100])
	_drop(_gem(2), [0, 100, 200])
	factory.merge_lying_pickups(&"gems", 2, _gem(), Vector2.ZERO)
	assert_eq(_lying(), [[0.0, 2], [100.0, 4], [900.0, { "xp": 5 }], [1000.0, { "xp": 5 }], [1100.0, null]], "others stay apart")
	factory.clear_active_bullets()
	_drop(_gem("a"), [0, 100, 200])
	assert_null(factory.merge_lying_pickups(&"gems", 2, _gem(), Vector2.ZERO))
	expect_error(FN + ": no value in group \"gems\" is a number. Pass combine, a function (a, b) that returns both as one value, nothing merged.")
	assert_eq(_lying().size(), 3)


func test_the_game_adds_its_own_values() -> void:
	_drop(_gem({ "xp": 5 }), [0, 100, 300])
	_drop(_gem({ "xp": 1 }), [200])
	var calls: Array = []
	var one := factory.merge_lying_pickups(&"gems", 2, _gem(), Vector2.ZERO, 0, func(a: Dictionary, b: Dictionary) -> Dictionary:
		calls.append([a.xp, b.xp])
		return { "xp": a.xp + b.xp })
	assert_eq(calls, [[5, 1], [6, 5]], "from the farthest to the nearest")
	assert_eq(one.get_pickup_data().value, { "xp": 11 })
	assert_eq(_lying(), [[0.0, { "xp": 5 }], [100.0, { "xp": 11 }]])


func test_what_is_refused_changes_nothing() -> void:
	_drop(_gem(), [0, 100, 200])
	var freed := Node2D.new()
	var gone := Callable(freed, &"get_index")
	freed.free()
	var ask := func(group: StringName, most: int, into: BulletPickupData2D, target: Variant, room := 0, combine := Callable()) -> void:
		assert_null(factory.merge_lying_pickups(group, most, into, target, room, combine))
	ask.call(&"", 1, _gem(), Vector2.ZERO)
	expect_error(FN + ": merge_group must not be empty, nothing merged.")
	ask.call(&"gems", 0, _gem(), Vector2.ZERO)
	expect_error(FN + ": most must be >= 1, nothing merged.")
	ask.call(&"gems", 2, null, Vector2.ZERO)
	expect_error(FN + ": into must be a BulletPickupData2D, nothing merged.")
	for room in [-1, 2]:
		ask.call(&"gems", 2, _gem(), Vector2.ZERO, room)
		expect_error(FN + ": room must be between 0 and most - 1, nothing merged.")
	ask.call(&"gems", 2, _gem(), Vector2.INF)
	expect_error(FN + ": target position must be finite, nothing merged.")
	ask.call(&"gems", 2, _gem(), Vector2.ZERO, 0, gone)
	expect_error(FN + ": combine is not a function that can be called (its object is gone?), nothing merged.")
	ask.call(&"gems", 1, _gem(), Vector2.ZERO, 0, func(_a: int, _b: int) -> Variant: return null)
	expect_error(FN + ": combine must return the two values as one, not null, nothing merged.")
	assert_eq(_lying(), [[0.0, 1], [100.0, 1], [200.0, 1]])


func test_a_combine_that_acts_costs_no_value() -> void:
	var gems := _drop(_gem(), [0, 100, 200])
	assert_null(factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO, 0, func(a: int, b: int) -> int:
		if gems.is_bullet_status_enabled(2):
			assert_null(factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO), "not in itself")
			gems.disable_bullet(2)
		return a + b))
	expect_error(FN + ": a conversion is already running (started from user code inside it), nothing merged.")
	expect_error(FN + ": pickups left while combine ran, nothing merged.")
	assert_eq(_lying(), [[0.0, 1], [100.0, 1]])
	assert_not_null(factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO), "and it goes on")


func test_a_combine_that_frees_the_factory_is_survived() -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(2)
	f.spawn_pickups(_gem(), [Transform2D(), Transform2D(0.0, Vector2(9, 0))] as Array[Transform2D], FAR)
	assert_null(f.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO, 0, func(a: int, b: int) -> int:
		BulletFactory2D.debug_free_like_release(f)
		return a + b))
	assert_true(freed_or_going(f))
	await idle(2)


## Collected before a magnet pulled it: its value is on its way to the player,
## it must not go into the big one as well.
func test_from_the_handler_of_a_collection() -> void:
	_drop(_gem(), [0, 100])
	factory.pickup_collected.connect(func(_t: Variant, _at: Vector2, _v: BulletVolley2D, _i: int, _value: Variant) -> void:
		factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO))
	_drop(_gem(7), [600], Vector2(600, 0))
	await _until(func() -> bool: return not collected.is_empty(), 60)
	assert_eq(collected, [7])
	assert_eq(_lying(), [[0.0, 2]])


## Bullets that are being taken out keep the factory busy.
func test_refused_while_bullets_leave() -> void:
	var gems := _drop(_gem(), [0, 100, 200])
	var got: Array = []
	AttachmentHookProbe2D.hook = func() -> void:
		got.append(factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO))
	AttachmentHookProbe2D.hook_on = ["disable"]
	AttachmentHookProbe2D.hook_repeat = true
	var node := AttachmentHookProbe2D.new()
	var scene := PackedScene.new()
	scene.pack(node)
	node.free()
	gems.bullet_set_attachment(2, scene, Vector2.ZERO, true)
	factory.merge_lying_pickups(&"gems", 1, _gem(), Vector2.ZERO)
	assert_eq(got.size(), 1)
	assert_null(got[0])
	expect_error(FN + ": BulletFactory2D is busy (a sweep is running). Merge after it, e.g. from the next frame, nothing merged.")
	assert_eq(_lying(), [[0.0, 3]])


func test_the_big_one_is_collected_like_any_other() -> void:
	var player := Node2D.new()
	add(player)
	_drop(_gem(2), [500, 600, 700], player)
	var got: Array = []
	var into := _gem(0)
	into.collect_callback = func(_target: Variant, _at: Vector2, _volley: BulletVolley2D, _index: int, value: Variant) -> void: got.append(value)
	factory.merge_lying_pickups(&"gems", 1, into, player)
	await idle(20)
	assert_eq(collected, [], "nobody near")
	player.position = Vector2(450, 0)
	await _until(func() -> bool: return not collected.is_empty(), 120)
	assert_eq(collected, [6])
	assert_eq(got, [6], "its callback too, which a copy of a resource does not take along by itself")
	assert_eq(factory.get_lying_pickup_count(), 0)


func test_a_group_is_as_far_as_its_nearest_member() -> void:
	for x in [0, 1000]:
		var player := Node2D.new()
		player.position.x = x
		player.add_to_group(&"players")
		add(player)
	_drop(_gem(), [110, 500, 600, 880])
	factory.merge_lying_pickups(&"gems", 3, _gem(), &"players")
	assert_eq(_lying(), [[110.0, 1], [600.0, 2], [880.0, 1]])


func test_no_value_is_lost_in_a_long_fight() -> void:
	seed(7)
	var player := Node2D.new()
	add(player)
	var dropped := 0
	var gems: Array[BulletPickupData2D] = [_gem(1), _gem(5), _gem(20)]
	for gem in gems:
		gem.lifetime_sec = 0.0
	for i in 200:
		var gem := gems[randi() % 3]
		var xs: Array = range(1 + randi() % 4).map(func(_i: int) -> float: return randf_range(-1500, 1500))
		dropped += int(gem.value) * xs.size()
		_drop(gem, xs, player)
		player.position.x = 1200.0 * sin(i * 0.1)
		factory.merge_lying_pickups(&"gems", 30, gems[2], player, 10)
		assert_between(factory.get_lying_pickup_count(&"gems"), 0, 30)
		await idle(1)
	factory.merge_lying_pickups(&"gems", 1, gems[2], player)
	for volley in factory.get_active_volleys():
		volley.homing_lose_range_px = 0.0 # come all
	await _until(func() -> bool: return factory.get_active_volleys().is_empty(), 600)
	assert_eq(collected.reduce(func(sum: int, value: int) -> int: return sum + value, 0), dropped)


func test_circle_and_merge_distances_keep_distinct_finite_points_apart() -> void:
	# The coordinates fit a Vector2, their squares do not fit a float.
	var points := [2e-25, 1e-25, 3e-25]
	for grouped in [false, true]:
		var target: Variant = Vector2.ZERO
		if grouped:
			var player := Node2D.new()
			player.add_to_group(&"players")
			add(player)
			target = &"players"
		var gems := _drop(_gem(), points)
		assert_eq(factory.get_lying_pickups_in_circle(Vector2.ZERO, 0.0), [], "none at the origin")
		assert_eq(factory.get_lying_pickups_in_circle(Vector2(3e20, 0), 2e20), [], "all outside")
		var one := factory.merge_lying_pickups(&"gems", 2, _gem(), target)
		assert_true(gems.is_bullet_status_enabled(1), "the nearest stays")
		assert_false(gems.is_bullet_status_enabled(2), "the farthest goes")
		assert_eq(one.get_bullet_transform(0).origin, Vector2(points[0], 0))
		factory.clear_active_bullets()


func test_a_dropped_pickup_chooses_the_nearer_of_two_close_targets() -> void:
	var players := []
	for x in [2e-25, 1e-25]:
		var player := Node2D.new()
		player.position.x = x
		player.add_to_group(&"players")
		add(player)
		players.append(player)
	var gems := _drop(_gem(), [0], &"players")
	assert_same(gems.bullet_get_current_homing_target(0), players[1])


func test_editing_a_drop_changes_the_next_group_and_magnet_only() -> void:
	var coin := _gem()
	var first := _drop(coin, [80], Vector2.ZERO)
	coin.merge_group = &"hearts"
	coin.magnet_delay_sec = 10.0
	_drop(coin, [80], Vector2.ZERO)
	assert_eq(factory.get_lying_pickup_count(&"gems"), 1)
	assert_eq(factory.get_lying_pickup_count(&"hearts"), 1)
	await idle(10)
	assert_gt(first.get_bullet_velocity(0).length(), 0.0, "the first magnet started on time")
	assert_eq(factory.get_lying_pickup_count(&"hearts"), 1, "the second waits")


func test_the_waiting_pickup_keeps_its_motion_when_the_magnet_starts() -> void:
	for edit in [&"motion_mode", &"magnet_acceleration", &"magnet_max_speed"]:
		var coin := _gem()
		var v := _drop(coin, [80], Vector2.ZERO)
		coin.set(edit, BulletPickupData2D.MOTION_CUSTOM if edit == &"motion_mode" else 1)
		await idle(10)
		assert_gt(v.get_bullet_velocity(0).length(), 10.0, "the original acceleration and top speed after changing %s" % edit)
		factory.clear_active_bullets()
