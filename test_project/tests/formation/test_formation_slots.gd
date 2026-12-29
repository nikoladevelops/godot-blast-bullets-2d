extends BlastTest
## BulletFormation2D, who holds which slot: every layout's spots, joining
## (first free or nearest slot, what happens to the bullets that find none),
## and the slot table that follows the live bullets whatever takes them out,
## freezes, wakes or replaces them.


## Slot positions relative to the formation, in whole px.
func _spots(f: BulletFormation2D) -> Array:
	return Array(f.get_slot_positions()).map(func(p: Vector2) -> Vector2: return (p - f.global_position).round() + Vector2.ZERO)


func _slots(v: BulletVolley2D) -> Array:
	return range(v.get_amount_bullets()).map(func(i: int) -> int: return v.bullet_get_formation_slot(i))


## Bullets standing at `at`.
func _still(at: Array) -> BulletVolley2D:
	var d := H.make_volley_data(at.size(), 0.0, 30.0)
	d.transforms = at.map(func(p: Vector2) -> Transform2D: return Transform2D(0.0, p))
	return factory.spawn_volley(d)


# ---- Layouts ---------------------------------------------------------------


func test_ring_spreads_its_slots_evenly_starting_ahead() -> void:
	var f := make_formation(4)
	f.radius = 50.0
	assert_eq(_spots(f), [Vector2(50, 0), Vector2(0, 50), Vector2(-50, 0), Vector2(0, -50)], "a full ring starts at the node's x axis")
	f.arc_degrees = 180.0
	f.slot_count = 3
	assert_eq(_spots(f), [Vector2(0, -50), Vector2(50, 0), Vector2(0, 50)], "an arc is centered on ahead and uses both ends")
	f.slot_count = 1
	assert_eq(_spots(f), [Vector2(50, 0)], "one slot of an arc stands ahead")


func test_rings_fill_from_the_inside_and_the_outer_ones_take_the_rest() -> void:
	var f := make_formation(7)
	f.radius = 40.0
	f.ring_count = 3
	f.ring_spacing = 20.0
	var lengths := _spots(f).map(func(p: Vector2) -> int: return roundi(p.length()))
	assert_eq(lengths, [40, 40, 60, 60, 80, 80, 80], "2 + 2 + 3 slots")
	f.ring_count = 50
	assert_eq(_spots(f).size(), 7, "never more rings than slots")


func test_line_wings_grid_and_custom_spots() -> void:
	var f := make_formation(3)
	f.spacing = 10.0
	f.layout = BulletFormation2D.LAYOUT_LINE
	assert_eq(_spots(f), [Vector2(0, -10), Vector2(0, 0), Vector2(0, 10)], "a line stands across the heading, centered")
	f.layout = BulletFormation2D.LAYOUT_WINGS
	f.wing_angle_degrees = 90.0
	assert_eq(_spots(f), [Vector2(0, -10), Vector2(0, 10), Vector2(0, -20)], "wings alternate sides outward")
	f.wing_angle_degrees = 0.0
	assert_eq(_spots(f), [Vector2(-10, 0), Vector2(-10, 0), Vector2(-20, 0)], "0 degrees trails straight behind")
	f.layout = BulletFormation2D.LAYOUT_GRID
	f.columns = 2
	assert_eq(_spots(f), [Vector2(5, -5), Vector2(5, 5), Vector2(-5, 0)], "front row first, the short last row centered")
	for columns: int in [3, 4, 2147483646, 2147483647]:
		f.columns = columns
		assert_eq(_spots(f), [Vector2(0, -10), Vector2(0, 0), Vector2(0, 10)], "%d columns for three slots: one row in the middle" % columns)
	f.layout = BulletFormation2D.LAYOUT_CUSTOM
	assert_eq(f.get_capacity(), 0, "custom slots are the array's")
	f.custom_slots = PackedVector2Array([Vector2(1, 2), Vector2(-3, 4)])
	assert_eq(_spots(f), [Vector2(1, 2), Vector2(-3, 4)], "exactly the given spots")
	f.slots_offset = Vector2(100, 0)
	assert_eq(_spots(f), [Vector2(101, 2), Vector2(97, 4)], "slots_offset moves them all")


func test_every_layout_has_exactly_its_slots_and_none_stack() -> void:
	for layout: int in [BulletFormation2D.LAYOUT_RING, BulletFormation2D.LAYOUT_LINE, BulletFormation2D.LAYOUT_WINGS, BulletFormation2D.LAYOUT_GRID, BulletFormation2D.LAYOUT_TRAIL]:
		for count: int in [1, 2, 7, 64]:
			var f := make_formation(count)
			f.layout = layout
			f.radius = 200.0
			var spots := _spots(f)
			assert_eq(spots.size(), count, "layout %d has %d slots" % [layout, count])
			if count > 1:
				assert_gt(min_pair_distance(spots), 5.0, "layout %d keeps %d slots apart" % [layout, count])


func test_the_node_rotation_turns_the_slots() -> void:
	var f := make_formation(2)
	f.layout = BulletFormation2D.LAYOUT_CUSTOM
	f.custom_slots = PackedVector2Array([Vector2(10, 0)])
	f.rotation = PI / 2
	assert_eq(_spots(f), [Vector2(0, 10)], "slots turn with the node")
	f.scale = Vector2(3, 3)
	assert_eq(_spots(f), [Vector2(0, 10)], "its scale is no part of the formation")
	f.follow_rotation = false
	assert_eq(_spots(f), [Vector2(10, 0)], "follow_rotation off: the slots keep their way")


# ---- Joining ---------------------------------------------------------------


func test_bullets_take_the_first_free_slots_and_the_rest_fly_on() -> void:
	var f := make_formation(3)
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(5, 200.0, 30.0))
	assert_eq(f.join(v), 3, "three slots, three bullets")
	assert_eq(_slots(v), [0, 1, 2, -1, -1], "in order")
	assert_eq([f.get_member_count(), f.get_free_slot_count(), f.is_full()], [3, 0, true])
	assert_eq(f.join(v), 0, "nobody joins a full formation")
	step_factory(10)
	assert_almost_eq(v.get_bullet_transform(4).origin.x, 96.0 + 200.0 * 10 / 60.0, 0.01, "an extra bullet flies as before")
	assert_eq(v.bullet_get_formation_phase(4), BulletFormation2D.PHASE_NONE, "and is no member")
	assert_eq(v.get_formation(), f, "the volley names its formation")


func test_one_bullet_joins_by_index() -> void:
	var f := make_formation(2)
	var v := quick_volley(3)
	assert_eq(f.join(v, 2), 1)
	assert_eq(_slots(v), [-1, -1, 0], "only the named bullet")
	assert_eq(f.join(v, 2), 0, "a member does not join twice")


func test_nearest_gives_each_bullet_the_closest_free_slot() -> void:
	var f := make_formation(4, Vector2.ZERO)
	f.radius = 100.0
	f.slot_choice = BulletFormation2D.SLOT_NEAREST
	var v := _still([Vector2(-90, 5), Vector2(0, -95), Vector2(-90, 6)])
	assert_eq(f.join(v), 3)
	assert_eq(_slots(v).slice(0, 2), [2, 3], "each took the slot beside it")
	assert_eq(v.bullet_get_formation_slot(2), 1, "taken: the next closest one")


func test_nearest_matches_a_brute_force_search() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for round in 6:
		var count := rng.randi_range(5, 80)
		var spots: Array = range(count).map(func(_k: int) -> Vector2: return Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)))
		var at: Array = range(count + 3).map(func(_k: int) -> Vector2: return Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400)))
		var f := make_formation(1, Vector2.ZERO)
		f.layout = BulletFormation2D.LAYOUT_CUSTOM
		f.custom_slots = PackedVector2Array(spots)
		f.slot_choice = BulletFormation2D.SLOT_NEAREST
		var v := _still(at)
		assert_eq(f.join(v), count)
		var free := range(count)
		var expected := []
		for i in at.size():
			if free.is_empty():
				expected.append(-1)
				continue
			var best: int = free[0]
			for k: int in free:
				if at[i].distance_squared_to(spots[k]) < at[i].distance_squared_to(spots[best]):
					best = k
			free.erase(best)
			expected.append(best)
		assert_eq(_slots(v), expected, "round %d (%d slots)" % [round, count])


func test_launch_oldest_makes_room_for_new_bullets() -> void:
	var f := make_formation(3)
	f.when_full = BulletFormation2D.FULL_LAUNCH_OLDEST
	var first := seat_volley(f, 2)
	step_factory(5)
	var second := seat_volley(f, 1)
	watch_signals(f)
	var third := quick_volley(2)
	assert_eq(f.join(third), 2, "both got a slot")
	assert_eq(_slots(first), [-1, -1], "the two seated longest left")
	assert_eq(_slots(second), [2], "the younger one stayed")
	var taken := _slots(third)
	taken.sort()
	assert_eq(taken, [0, 1], "into the freed slots")
	step_factory()
	assert_signal_emit_count(f, "bullet_launched", 2, "each announced once")
	var many := quick_volley(7)
	assert_eq(f.join(many), 7, "each new bullet pushes the oldest out, its own volley's too")
	assert_eq(f.get_member_count(), 3 + first_launched_members(many), "slots never hold more than their count")
	assert_eq(f.get_free_slot_count(), 0)


## Launched bullets of `v` stay members (they can be recalled).
func first_launched_members(_v: BulletVolley2D) -> int:
	return 2 + 1 + 2 + 4 # first's two, second's one, third's two, four of the seven


# ---- The table follows the bullets -----------------------------------------


func test_a_bullet_that_dies_frees_its_slot_at_once() -> void:
	var f := make_formation(3)
	var v := seat_volley(f, 3)
	v.clear_bullet(1)
	assert_eq(f.get_free_slot_count(), 1, "free the moment it left")
	assert_eq(f.get_slot_bullet(1), {}, "nobody in it")
	var w := quick_volley(1)
	assert_eq(f.join(w), 1)
	assert_eq(w.bullet_get_formation_slot(0), 1, "the next one gets it")


func test_a_woken_bullet_never_shares_a_slot() -> void:
	var f := make_formation(2)
	var v := seat_volley(f, 2)
	v.disable_bullet(0)
	assert_eq(f.get_free_slot_count(), 1, "a frozen bullet holds no slot")
	var w := quick_volley(1)
	assert_eq(f.join(w), 1)
	assert_eq(w.bullet_get_formation_slot(0), 0)
	v.enable_bullet(0)
	step_factory()
	assert_eq(w.bullet_get_formation_slot(0), 0, "who holds the slot keeps it")
	assert_eq(v.bullet_get_formation_phase(0), BulletFormation2D.PHASE_NONE, "the woken one found none and flies on")
	v.disable_bullet(1)
	v.enable_bullet(1)
	step_factory()
	assert_eq(v.bullet_get_formation_slot(1), 1, "woken with its slot still free: back in it")


func test_fewer_slots_push_out_the_bullets_without_one() -> void:
	var f := make_formation(4)
	var v := seat_volley(f, 4)
	f.slot_count = 2
	step_factory()
	assert_eq(_slots(v), [0, 1, -1, -1])
	assert_eq(f.get_member_count(), 2)
	f.slot_count = 4
	step_factory()
	assert_eq(f.get_free_slot_count(), 2, "more slots are simply free")


func test_joining_another_formation_leaves_the_first() -> void:
	var a := make_formation(3)
	var b := make_formation(3, Vector2(-200, 0))
	var v := seat_volley(a, 2)
	assert_eq(b.join(v), 2)
	assert_eq([a.get_member_count(), b.get_member_count()], [0, 2])
	assert_eq(v.get_formation(), b)
	assert_eq(a.join(v, 0), 0)
	expect_error_sequence(["BulletFormation2D.join: other bullets of this volley belong to another formation (a volley has one). Call leave_formation() on it first, or join the whole volley."])
	assert_eq(b.get_member_count(), 2, "nothing changed")


func test_leaving_and_releasing_let_bullets_fly_on() -> void:
	var f := make_formation(3)
	var v := seat_volley(f, 3)
	v.leave_formation(1)
	assert_eq(_slots(v), [0, -1, 2])
	assert_almost_eq(v.get_bullet_velocity(1).length(), 200.0, 0.01, "at its own speed again")
	assert_eq(f.release_all(), 2)
	assert_null(v.get_formation(), "no member left")
	var before := origins(v)
	step_factory(6)
	for i in 3:
		assert_almost_eq((origins(v)[i] - before[i]).length(), 20.0, 0.01, "bullet %d flies straight on" % i)


func test_a_freed_formation_lets_its_bullets_fly_on() -> void:
	var f := make_formation(2)
	var v := seat_volley(f, 2)
	f.free()
	assert_null(v.get_formation())
	assert_eq(_slots(v), [-1, -1], "at once")
	step_factory(5)
	assert_eq(broken_bullets(v), [])
	assert_almost_eq(v.get_bullet_velocity(0).length(), 200.0, 0.01)


func test_one_formation_holds_bullets_of_one_factory() -> void:
	var f := make_formation(4)
	var v := seat_volley(f, 1)
	var other := BulletFactory2D.new()
	add(other)
	await idle(1)
	var w: BulletVolley2D = other.spawn_volley(H.make_volley_data(1, 100.0, 30.0))
	assert_eq(f.join(w), 0)
	expect_error_sequence(["BulletFormation2D.join: this formation still holds bullets of another BulletFactory2D, nothing joined."])
	v.leave_formation()
	assert_eq(f.join(w), 1, "an empty formation goes to whoever fills it")
	assert_eq(f.get_member_count(), 1)


func test_pooled_volleys_carry_no_formation_into_the_next_life() -> void:
	var f := make_formation(3)
	var v := seat_volley(f, 3)
	v.clear_all_bullets()
	assert_eq(f.get_member_count(), 0)
	step_factory()
	var again := quick_volley(3, 200.0, 30.0)
	assert_eq(again, v, "the pool handed the same volley out")
	assert_null(again.get_formation())
	assert_eq(_slots(again), [-1, -1, -1])


func test_bad_arguments_are_refused_and_change_nothing() -> void:
	var f := make_formation(3)
	var v := quick_volley(2)
	assert_eq(f.join(null), 0)
	assert_eq(f.join(f), 0)
	assert_eq(f.join(v, 5), 0)
	assert_eq(f.get_slot_transform(3), Transform2D())
	assert_eq(f.get_slot_bullet(-1), {})
	assert_false(f.launch_slot(9))
	assert_eq(f.launch(-1), 0)
	assert_eq(f.launch(0, "there"), 0)
	assert_eq(f.launch(0, Vector2(NAN, 0)), 0)
	var stray := BulletFormation2D.new()
	assert_eq(stray.join(v), 0)
	stray.free()
	expect_error_sequence([
		"BulletFormation2D.join: volley must be a live BulletVolley2D, nothing joined.",
		"BulletFormation2D.join: volley must be a live BulletVolley2D, nothing joined.",
		"BulletFormation2D.join",
		"BulletFormation2D.get_slot_transform: slot 3 is out of range (the formation has 3 slots).",
		"BulletFormation2D.get_slot_bullet: slot -1 is out of range (the formation has 3 slots).",
		"BulletFormation2D.launch_slot: slot 9 is out of range (the formation has 3 slots).",
		"BulletFormation2D.launch: count must be at least 0 (0 = every seated bullet), nothing launched.",
		"BulletFormation2D.launch: at must be a finite Vector2, a live Node2D or null (launch_aim), nothing launched.",
		"BulletFormation2D.launch: at must be a finite Vector2, a live Node2D or null (launch_aim), nothing launched.",
		"BulletFormation2D.join: the formation is not in the scene tree, nothing joined.",
	])
	assert_eq(f.get_member_count(), 0)


func test_a_seated_bullet_whose_slot_is_gone_flies_to_its_next_one() -> void:
	var f := make_formation(4)
	f.reserve_slots = false
	var v := seat_volley(f, 4)
	f.launch(2) # slots 0 and 1 are free
	watch_signals(f)
	f.slot_count = 2
	step_factory()
	assert_eq([v.bullet_get_formation_slot(2), v.bullet_get_formation_slot(3)], [0, 1])
	assert_eq([v.bullet_get_formation_phase(2), v.bullet_get_formation_phase(3)], [BulletFormation2D.PHASE_FLYING_IN, BulletFormation2D.PHASE_FLYING_IN], "on their way, not seated")
	step_factory(60)
	assert_eq(f.get_seated_count(), 2)
	assert_signal_emit_count(f, "bullet_seated", 2, "announced in the new slots")
