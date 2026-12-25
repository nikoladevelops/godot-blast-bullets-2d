extends BlastTest
## Aiming by group (`helper_aimed_target_group`): without an assigned target an
## aimed pattern (bullets and lasers, the corridor wall, the preview) aims at
## the group member nearest to where the shot leaves, found again at every
## shot. Nobody in the group skips the shot ("no_aimed_target") without an
## error and names the group once.


func _target(pos: Vector2, group: String) -> Node2D:
	var node := Node2D.new()
	node.position = pos
	node.add_to_group(group)
	add(node)
	return node


func _aimed(group: String) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 1)
	sp.helper_aimed_target_group = group
	return sp


func _heading(sp: PatternSpawner2D) -> Vector2:
	var pts: Array = sp.collect_spawn_transforms()
	return Vector2.INF if pts.is_empty() else (pts[0] as Transform2D).x.normalized()


func test_a_shot_aims_at_the_nearest_member_every_time() -> void:
	var far := _target(Vector2(0, 400), "ag_nearest")
	var near := _target(Vector2(200, 0), "ag_nearest")
	var sp := _aimed("ag_nearest")
	assert_eq(sp.resolve_aimed_target(), near, "the nearest member")
	assert_almost_eq(_heading(sp), Vector2.RIGHT, Vector2.ONE * 0.001, "aims at it")
	far.position = Vector2(0, 100)
	assert_eq(sp.resolve_aimed_target(), far, "found again: the other one came closer")
	assert_almost_eq(_heading(sp), Vector2.DOWN, Vector2.ONE * 0.001, "aims at it now")
	far.free()
	assert_eq(sp.resolve_aimed_target(), near, "a freed member is gone at once")
	near.queue_free()
	assert_null(sp.resolve_aimed_target(), "a member queued for deletion is gone like a freed one")


func test_an_assigned_target_wins_and_the_group_takes_over_when_it_is_gone() -> void:
	var member := _target(Vector2(50, 0), "ag_assigned")
	var assigned := _target(Vector2(0, 300), "ag_somewhere_else")
	var sp := _aimed("ag_assigned")
	sp.set_helper_aimed_target(assigned)
	assert_eq(sp.resolve_aimed_target(), assigned, "the assigned node first")
	assert_eq(sp.get_helper_aimed_target(), assigned, "the getter reads the assigned node")
	assigned.free()
	assert_eq(sp.resolve_aimed_target(), member, "gone: the group")
	assert_null(sp.get_helper_aimed_target(), "never a group member")


func test_the_spawner_and_whoever_carries_it_are_never_targets() -> void:
	var enemy := _target(Vector2.ZERO, "ag_carrier")
	var sp := BulletSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.add_to_group("ag_carrier")
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
	sp.helper_aimed_target_group = "ag_carrier"
	enemy.add_child(sp)
	factory.add_to_group("ag_carrier")
	assert_null(sp.resolve_aimed_target(), "not itself, not its enemy, not the factory")
	var other := _target(Vector2(900, 0), "ag_carrier")
	assert_eq(sp.resolve_aimed_target(), other, "another enemy of the group is one")
	var elsewhere := Node2D.new()
	elsewhere.add_to_group("ag_carrier")
	elsewhere.position = Vector2(5, 0)
	add_in_own_world(elsewhere)
	assert_eq(sp.resolve_aimed_target(), other, "a node of another world never is")


func test_nobody_there_skips_the_shot_and_names_the_group_once() -> void:
	var sp := _aimed("ag_nobody")
	watch_signals(sp)
	assert_false(sp.shoot_once(), "nothing to aim at")
	expect_warning_sequence(["BulletSpawner2D: nobody to aim at in group \"ag_nobody\" (helper_aimed_target_group), aimed shots are skipped until a Node2D joins it (reported once per group)."])
	assert_signal_emitted_with_parameters(sp, "volley_skipped", [&"no_aimed_target"])
	assert_false(sp.shoot_once(), "still nobody")
	assert_eq(sp.collect_spawn_transforms().size(), 0, "no bullets")
	expect_warning_sequence([], "said once")
	expect_no_errors()
	assert_signal_emit_count(sp, "volley_skipped", 2, "every skipped shot reports")
	var target := _target(Vector2(100, 0), "ag_nobody")
	assert_true(sp.shoot_once(), "somebody joined")
	target.free()
	assert_false(sp.shoot_once(), "the player died: skipped again")
	expect_warning_sequence([], "without a word")
	expect_no_errors()


func test_a_telegraph_never_warns_of_a_shot_at_nobody() -> void:
	var seen := _target(Vector2(100, 0), "ag_telegraph")
	var sp := _aimed("ag_telegraph")
	sp.telegraph_enabled = true
	sp.telegraph_sec = 0.1
	sp.shoot_interval_sec = 0.05
	watch_signals(sp)
	sp.set_shooting_enabled(true)
	for i in 60: # one interval and one warning, with room
		await idle(1)
		if get_signal_emit_count(sp, "volley_fired") > 0:
			break
	assert_signal_emit_count(sp, "volley_fired", 1, "warned, then fired")
	seen.free()
	await idle(12) # a warning already running ends in a skipped shot
	var warnings: int = get_signal_emit_count(sp, "volley_telegraphed")
	await idle(20)
	assert_eq(get_signal_emit_count(sp, "volley_telegraphed"), warnings, "nobody there: no warning")
	assert_signal_emitted_with_parameters(sp, "volley_skipped", [&"no_aimed_target"])
	expect_warning_sequence([], "a group that had a member is no typo")
	sp.helper_aimed_target_group = "ag_telegraph_typo"
	await idle(12)
	expect_warning_sequence(["nobody to aim at in group \"ag_telegraph_typo\""])


func test_shoot_from_aims_at_the_member_nearest_to_the_pose() -> void:
	var left := _target(Vector2(-500, 0), "ag_pose")
	_target(Vector2(100, 0), "ag_pose")
	var sp := _aimed("ag_pose")
	watch_signals(sp)
	assert_true(sp.shoot_from(Transform2D(0.0, Vector2(-500, 200))), "fires from the pose")
	var volley: BulletVolley2D = get_signal_parameters(sp, "volley_fired")[0]
	assert_almost_eq(volley.get_bullet_direction(0), Vector2.UP, Vector2.ONE * 0.001, "at the one near the pose (%s)" % left.position)


func test_the_lead_uses_the_velocity_of_the_member_it_aims_at() -> void:
	var runner := CharacterBody2D.new()
	runner.position = Vector2(100, 0)
	runner.velocity = Vector2(0, 100)
	runner.add_to_group("ag_lead")
	add(runner)
	var sp := _aimed("ag_lead")
	sp.helper_aimed_prediction = 1.0
	sp.helper_aimed_prediction_time = 1.0
	assert_almost_eq(_heading(sp), Vector2(1, 1).normalized(), Vector2.ONE * 0.001, "where it will be in a second")


func test_the_corridor_aims_at_the_group_and_falls_back_to_its_own_direction() -> void:
	var sp := make_spawner(H.make_volley_data(8, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_CORRIDOR, 8)
	sp.helper_corridor_aim_direction = Vector2.DOWN
	var plain: Array = sp.collect_spawn_transforms()
	sp.helper_aimed_target_group = "ag_corridor"
	assert_eq(sp.collect_spawn_transforms(), plain, "nobody there: the static direction")
	_target(Vector2(0, -300), "ag_corridor")
	assert_ne(sp.collect_spawn_transforms(), plain, "aims at the member")
	expect_no_errors()
	expect_warning_sequence([])


func test_lasers_aim_by_group_too() -> void:
	_target(Vector2(0, 250), "ag_laser")
	var sp := LaserSpawner2D.new()
	sp.set_shooting_enabled(false)
	sp.set_bullet_factory(factory)
	sp.laser_data = LaserData2D.new()
	sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_AIMED
	sp.helper_bullets_amount = 1
	sp.helper_aimed_target_group = "ag_laser"
	add(sp)
	watch_signals(sp)
	assert_true(sp.shoot_once(), "fires")
	var laser: LaserVolley2D = get_signal_parameters(sp, "laser_fired")[0]
	assert_almost_eq(angle_difference(laser.get_beam_angle(0), PI / 2.0), 0.0, 0.001, "down, at the member")


func test_the_preview_follows_the_nearest_member() -> void:
	var a := _target(Vector2(200, 0), "ag_preview")
	var sp := make_preview_spawner(BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 3)
	sp.helper_aimed_target_group = "ag_preview"
	await idle(6)
	var before: int = sp.debug_get_preview_stats()["rebuilds"]
	a.position = Vector2(0, 200)
	await idle(6)
	assert_gt(int(sp.debug_get_preview_stats()["rebuilds"]), before, "the target moved: redrawn")
	var farthest := Vector2.ZERO
	for p in sp.debug_get_preview_track_points():
		if p.is_finite() and p.length() > farthest.length():
			farthest = p
	assert_gt(farthest.y, 1.0, "the cone points at where it is now (%s)" % farthest)


func test_setup_warnings_and_the_scene_round_trip() -> void:
	var sp := _aimed("")
	assert_true(Array(sp.get_setup_warnings()).any(func(w: String) -> bool: return w.begins_with("Aimed pattern needs helper_aimed_target")), "nothing to aim at yet")
	sp.helper_aimed_target_group = "ag_saved"
	assert_false(Array(sp.get_setup_warnings()).any(func(w: String) -> bool: return w.begins_with("Aimed pattern needs")), "a group is enough")
	var packed := PackedScene.new()
	packed.pack(sp)
	var copy: BulletSpawner2D = packed.instantiate()
	add(copy)
	assert_eq(copy.helper_aimed_target_group, &"ag_saved", "saved with the scene")
