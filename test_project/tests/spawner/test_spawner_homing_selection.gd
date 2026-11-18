extends BlastTest
## Homing target resolution: every selection mode does what its name says
## (nearest order, seeded random, tree order, round robin across shots,
## distribute deal), max_targets bounds, detection range and filter group,
## node-name match modes and case sensitivity, recursive children.

var foes: Array = []


func before_each() -> void:
	await super()
	foes.clear()
	for i in 4:
		var foe := Node2D.new()
		foe.name = "Foe%d" % i
		foe.position = Vector2(100.0 * (i + 1), 0)
		add(foe)
		foe.add_to_group("foes")
		foes.append(foe)


func _spawner(selection: int, max_targets: int = 2) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(4, 50.0, 30.0))
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_GROUP)
	sp.set_homing_node_group(&"foes")
	sp.set_homing_target_selection(selection)
	sp.set_homing_max_targets(max_targets)
	return sp


func test_nearest_returns_closest_first() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_NEAREST)
	foes[0].position = Vector2(350, 0) # now third-closest
	assert_eq(sp.resolve_homing_targets(true, false), [foes[1], foes[2]], "two nearest, nearest first")


func test_first_returns_tree_order() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_FIRST, 3)
	assert_eq(sp.resolve_homing_targets(true, false), [foes[0], foes[1], foes[2]], "tree order")


func test_random_is_seeded_and_never_repeats_within_a_pick() -> void:
	var a := _spawner(BulletSpawner2D.HOMING_SELECT_RANDOM, 3)
	var b := _spawner(BulletSpawner2D.HOMING_SELECT_RANDOM, 3)
	a.set_homing_random_seed(7)
	b.set_homing_random_seed(7)
	for i in 4:
		var pick_a: Array = a.resolve_homing_targets(true)
		var pick_b: Array = b.resolve_homing_targets(true)
		assert_eq(pick_a, pick_b, "same seed, same picks (round %d)" % i)
		var unique := {}
		for t in pick_a:
			unique[t] = true
		assert_eq(unique.size(), 3, "no target twice in one pick")


func test_round_robin_rotates_across_shots_and_peeks_without_consuming() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_ROUND_ROBIN, 1)
	assert_eq(sp.resolve_homing_targets(true, false), [foes[0]], "peek")
	assert_eq(sp.resolve_homing_targets(true, false), [foes[0]], "peeking does not rotate")
	var chased: Array = []
	for i in 5:
		assert_true(sp.shoot_once(), "shot %d" % i)
		var v: BulletVolley2D = sp.get_live_volleys()[i]
		chased.append(v.shared_homing_deque_get_current_homing_target())
	assert_eq(chased, [foes[0], foes[1], foes[2], foes[3], foes[0]], "one new target per shot, wrapping")


func test_distribute_deals_the_pool_across_bullets() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_DISTRIBUTE, 2)
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	var chased: Array = []
	for i in v.get_amount_bullets():
		chased.append(v.bullet_get_current_homing_target(i))
	assert_eq(chased, [foes[0], foes[1], foes[0], foes[1]], "bullet i chases pool[i % pool]")


func test_max_targets_must_be_at_least_one_and_has_no_upper_cap() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_NEAREST)
	sp.set_homing_max_targets(0)
	expect_error_sequence(["BulletSpawner2D: homing_max_targets must be >= 1, keeping the old value."])
	assert_eq(sp.get_homing_max_targets(), 2, "old value kept")
	sp.set_homing_max_targets(1000000)
	assert_eq(sp.get_homing_max_targets(), 1000000, "the developer decides how many: no upper cap")


func test_detection_range_and_filter_group_narrow_the_pool() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_FIRST, 4)
	sp.set_homing_max_detection_range(250.0)
	assert_eq(sp.resolve_homing_targets(true, false), [foes[0], foes[1]], "only foes within 250 px")
	sp.set_homing_max_detection_range(0.0)
	foes[2].add_to_group("elite")
	sp.set_homing_filter_group(&"elite")
	assert_eq(sp.resolve_homing_targets(true, false), [foes[2]], "the filter group keeps members only")


func test_node_name_match_modes_and_case() -> void:
	var names := ["Player", "Player2", "EnemyPlayer", "player"]
	for n in names:
		var node := Node2D.new()
		node.name = n
		add(node)
	var sp := make_spawner()
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_NAME)
	sp.set_homing_node_name("Player")
	sp.set_homing_max_targets(10)
	sp.set_homing_target_selection(BulletSpawner2D.HOMING_SELECT_FIRST)
	sp.set_homing_node_name_case_sensitive(true)
	var expected := {
		BulletSpawner2D.HOMING_NAME_MATCH_EXACT: ["Player"],
		BulletSpawner2D.HOMING_NAME_MATCH_CONTAINS: ["Player", "Player2", "EnemyPlayer"],
		BulletSpawner2D.HOMING_NAME_MATCH_STARTS_WITH: ["Player", "Player2"],
		BulletSpawner2D.HOMING_NAME_MATCH_ENDS_WITH: ["Player", "EnemyPlayer"],
	}
	for mode in expected:
		sp.set_homing_node_name_match_mode(mode)
		var got: Array = sp.resolve_homing_targets(true, false).map(func(n): return str(n.name))
		got.sort()
		var want: Array = expected[mode].duplicate()
		want.sort()
		assert_eq(got, want, "match mode %d" % mode)
	sp.set_homing_node_name_match_mode(BulletSpawner2D.HOMING_NAME_MATCH_EXACT)
	sp.set_homing_node_name_case_sensitive(false)
	var loose: Array = sp.resolve_homing_targets(true, false).map(func(n): return str(n.name))
	loose.sort()
	assert_eq(loose, ["Player", "player"], "case-insensitive exact match")


func test_children_source_recursive_switch() -> void:
	var parent := Node2D.new()
	add(parent)
	var child := Node2D.new()
	child.name = "Child"
	parent.add_child(child)
	var grandchild := Node2D.new()
	grandchild.name = "Grandchild"
	child.add_child(grandchild)
	var sp := make_spawner()
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_CHILDREN)
	sp.set_homing_children_parent_path(sp.get_path_to(parent))
	sp.set_homing_max_targets(10)
	sp.set_homing_target_selection(BulletSpawner2D.HOMING_SELECT_FIRST)
	sp.set_homing_children_recursive(false)
	assert_eq(sp.resolve_homing_targets(true, false), [child], "direct children only")
	sp.set_homing_children_recursive(true)
	assert_eq(sp.resolve_homing_targets(true, false).size(), 2, "recursive includes the grandchild")


func test_mouse_source_resolves_no_nodes() -> void:
	var sp := make_spawner()
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_MOUSE)
	assert_eq(sp.resolve_homing_targets(true, false), [], "the mouse is not a node target")


## Setting homing_random_seed restarts its picks (the same seed replays them)
## and 0 is non-deterministic again even after a seeded run: two spawners
## with the same seeded history then pick independently.
func test_reseeding_replays_and_seed_zero_randomizes_again() -> void:
	var a := _spawner(BulletSpawner2D.HOMING_SELECT_RANDOM, 1)
	var b := _spawner(BulletSpawner2D.HOMING_SELECT_RANDOM, 1)
	a.set_homing_random_seed(7)
	b.set_homing_random_seed(7)
	var first: Array = []
	for i in 12:
		first.append(a.resolve_homing_targets(true)[0])
		b.resolve_homing_targets(true)
	a.set_homing_random_seed(7)
	var again: Array = []
	for i in 12:
		again.append(a.resolve_homing_targets(true)[0])
	assert_eq(again, first, "setting the seed again replays its picks")
	for i in 12:
		b.resolve_homing_targets(true) # same history as a
	a.set_homing_random_seed(0)
	b.set_homing_random_seed(0)
	var ra: Array = []
	var rb: Array = []
	for i in 24:
		ra.append(a.resolve_homing_targets(true)[0])
		rb.append(b.resolve_homing_targets(true)[0])
	assert_ne(ra, rb, "seed 0 is non-deterministic: no shared stream continues")


## debug_explain_features() is a readout: it never draws from the seeded
## random selection nor moves the round-robin cursor, so explaining a spawner
## never changes the targets its next shots pick.
func test_explaining_never_changes_the_next_picks(selection: int = use_parameters([BulletSpawner2D.HOMING_SELECT_RANDOM, BulletSpawner2D.HOMING_SELECT_ROUND_ROBIN])) -> void:
	var a := _spawner(selection, 2)
	var b := _spawner(selection, 2)
	a.set_homing_random_seed(9)
	b.set_homing_random_seed(9)
	a.resolve_homing_targets(true, true)
	b.resolve_homing_targets(true, true)
	a.debug_explain_features()
	var picks_a: Array = []
	var picks_b: Array = []
	for i in 5:
		picks_a.append(a.resolve_homing_targets(true, true))
		picks_b.append(b.resolve_homing_targets(true, true))
	assert_eq(picks_a, picks_b, "the same picks as a spawner never explained")


## A movement pattern path steers the heading, so the explain must not claim
## homing "cannot steer" when such a path is present.
func test_explain_does_not_deny_steering_when_a_movement_pattern_steers() -> void:
	var d := H.make_volley_data(4)
	d.set_shared_movement_pattern_path(NodePath("Path2D"))
	var s := make_spawner(d, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	s.homing_enabled = true
	s.homing_take_control_of_texture_rotation = false
	s.homing_target_source = BulletSpawner2D.HOMING_SOURCE_GLOBAL_POSITION
	s.homing_global_position = Vector2(100, 0)
	await idle(1)
	var explain := "\n".join(s.debug_explain_features())
	assert_false(explain.contains("cannot steer"), "a movement pattern steers, so the deny line must not appear")


## Round Robin spreads across volleys, and a retarget pass keeps the spread:
## each flying volley keeps its target while it is still a candidate (the
## pass re-aimed every volley onto the cursor's one target), and a volley
## whose target is gone takes the next one in the rotation.
func test_a_retarget_pass_keeps_the_round_robin_spread() -> void:
	var sp := _spawner(BulletSpawner2D.HOMING_SELECT_ROUND_ROBIN, 1)
	for i in 3:
		assert_true(sp.shoot_once(), "shot %d" % i)
	var fronts := func() -> Array:
		var out: Array = []
		for v in sp.get_live_volleys():
			out.append(v.shared_homing_deque_get_current_homing_target())
		return out
	assert_eq(fronts.call(), [foes[0], foes[1], foes[2]], "one target per shot")
	sp.retarget_live_volleys()
	sp.retarget_live_volleys()
	assert_eq(fronts.call(), [foes[0], foes[1], foes[2]], "the passes keep the spread")
	foes[1].remove_from_group(&"foes")
	sp.retarget_live_volleys()
	var after: Array = fronts.call()
	assert_eq([after[0], after[2]], [foes[0], foes[2]], "the others keep theirs")
	assert_true(after[1] != foes[1] and after[1] in foes, "the orphaned volley took another candidate")
