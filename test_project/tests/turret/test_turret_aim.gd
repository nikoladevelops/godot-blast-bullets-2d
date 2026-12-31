extends BlastTest
## BulletTurret2D's eyes and neck: whom it picks (every Pick, range, arc, walls,
## focus, who left or died), how it turns (speed, arc, any parent) and how it
## leads a moving target.
## own process: changes the tick rate, and Godot's frame timing keeps a remainder of it


func _angle_error(turret: BulletTurret2D, at: Vector2) -> float:
	return absf(angle_difference(turret.global_rotation, (at - turret.global_position).angle()))


# ---- Whom it picks ---------------------------------------------------------


func test_it_picks_by_distance_turn_or_value(pick: int = use_parameters([0, 1, 2, 3, 4])) -> void:
	var foes: Array[Node2D] = [make_foe(Vector2(0, 100)), make_foe(Vector2(-300, 0)), make_foe(Vector2(250, 20))]
	for i in 3:
		foes[i].z_index = [2, 7, -4][i]
	var turret := make_turret()
	turret.pick_property = "z_index"
	turret.pick = pick as BulletTurret2D.Pick
	await idle(2)
	assert_eq(turret.get_target(), foes[{0: 0, 1: 1, 2: 2, 3: 1, 4: 2}[pick]])


func test_random_picks_everybody_sooner_or_later() -> void:
	seed(7)
	for i in 4:
		make_foe(Vector2(100 + i, 0))
	var turret := make_turret()
	turret.pick = BulletTurret2D.PICK_RANDOM
	turret.keep_target = false
	turret.search_interval_sec = 0.0
	var seen := {}
	for i in 60:
		await idle()
		seen[turret.get_target()] = true
	assert_eq(seen.size(), 4)


func test_a_value_may_sit_deep_in_a_property_or_be_missing() -> void:
	make_foe(Vector2(10, 0)).set_meta(&"x", 1)
	var far := make_foe(Vector2(0, 90))
	var turret := make_turret()
	turret.pick = BulletTurret2D.PICK_HIGHEST_VALUE
	turret.pick_property = "position:y"
	await idle(2)
	assert_eq(turret.get_target(), far)
	turret.pick_property = "nothing_like_that"
	turret.keep_target = false
	await idle(2)
	assert_not_null(turret.get_target(), "it still shoots at somebody")
	expect_warning_sequence(['BulletTurret2D: pick_property "nothing_like_that" is not a finite number on every target, those are taken last.'])


func test_it_keeps_its_target_until_it_may_not() -> void:
	var first := make_foe(Vector2(100, 0))
	var turret := make_turret(Vector2.ZERO, 200.0)
	await idle(2)
	var nearer := make_foe(Vector2(20, 0))
	await idle(12)
	assert_eq(turret.get_target(), first)
	first.position.x = 201.0
	await idle()
	assert_eq(turret.get_target(), nearer, "out of range: the next one in the same frame")
	turret.keep_target = false
	first.position.x = 10.0
	await idle(8)
	assert_eq(turret.get_target(), first)


func test_who_dies_or_leaves_the_group_is_a_target_no_more(how: String = use_parameters(["free", "queue_free", "group", "tree"])) -> void:
	var first := make_foe(Vector2(50, 0))
	var second := make_foe(Vector2(90, 0))
	var turret := make_turret()
	watch_signals(turret)
	await idle(2)
	assert_eq(turret.get_target(), first)
	match how:
		"free": first.free()
		"queue_free": first.queue_free()
		"group": first.remove_from_group(&"foes")
		"tree": first.get_parent().remove_child(first)
	await idle()
	assert_eq(turret.get_target(), second)
	second.queue_free()
	await idle()
	assert_null(turret.get_target())
	assert_eq([turret.has_target(), turret.is_on_target()], [false, false])
	assert_signal_emit_count(turret, "target_changed", 3)
	if how == "tree":
		first.free()


func test_range_and_arc_are_limits_for_everybody() -> void:
	var turret := make_turret(Vector2(10, 10), 100.0)
	turret.min_range = 40.0
	turret.arc_degrees = 90.0
	var foe := make_foe(Vector2.ZERO)
	var inside := {}
	for spot: Vector2 in [Vector2(99, 0), Vector2(101, 0), Vector2(39, 0), Vector2(41, 0), Vector2(60, 59), Vector2(59, 60), Vector2(60, -59), Vector2(-60, 0)]:
		foe.position = Vector2(10, 10) + spot
		await idle(8)
		inside[spot] = turret.has_target()
	assert_eq(inside.values(), [true, false, false, true, true, false, true, false], str(inside))


func test_a_wall_hides_a_target_and_a_target_is_no_wall() -> void:
	var foe := make_foe(Vector2(200, 0))
	var body := StaticBody2D.new()
	body.collision_layer = 2
	var shape := CollisionShape2D.new()
	shape.shape = CircleShape2D.new()
	body.add_child(shape)
	foe.add_child(body)
	var turret := make_turret()
	turret.wall_mask = 2
	await idle(3)
	assert_eq(turret.get_target(), foe, "its own body is in the way of nothing")
	var wall := make_wall(Vector2(100, 0))
	wall.collision_layer = 2
	var beside := make_foe(Vector2(0, 300))
	await idle(10)
	assert_eq(turret.get_target(), beside)
	wall.queue_free()
	turret.keep_target = false
	await idle(10)
	assert_eq(turret.get_target(), foe)


func test_focus_goes_first_while_it_can_be_reached() -> void:
	make_foe(Vector2(50, 0))
	var chosen := Node2D.new() # in no group: chosen by hand
	chosen.position = Vector2(0, 150)
	add(chosen)
	var turret := make_turret(Vector2.ZERO, 200.0)
	turret.focus(chosen)
	await idle(2)
	assert_eq([turret.get_target(), turret.get_focus()], [chosen, chosen])
	chosen.position.y = 300.0
	await idle(2)
	assert_ne(turret.get_target(), chosen)
	assert_true(turret.has_target())
	chosen.position.y = 100.0
	await idle(10)
	assert_eq(turret.get_target(), chosen, "back in reach")
	turret.focus(Vector2(-60, 0))
	await idle(2)
	assert_null(turret.get_target(), "a place is no node")
	assert_eq([turret.has_target(), turret.get_focus(), turret.get_aim_position()], [true, Vector2(-60, 0), Vector2(-60, 0)])
	turret.focus(null)
	await idle(2)
	assert_not_null(turret.get_target())
	turret.focus(Vector2(NAN, 0))
	turret.focus(3)
	expect_error_sequence([
		"BulletTurret2D.focus: target must be finite, nothing changed.",
		"BulletTurret2D.focus: target must be a Node2D, a Vector2 or null (a freed object is neither), nothing changed.",
	])
	assert_null(turret.get_focus())


func test_it_never_aims_at_itself_its_owner_or_its_parts() -> void:
	var tank := make_foe(Vector2.ZERO)
	var turret := BulletTurret2D.new()
	turret.target_group = &"foes"
	turret.add_to_group(&"foes")
	tank.add_child(turret)
	var part := Node2D.new()
	part.add_to_group(&"foes")
	part.position = Vector2(5, 0)
	turret.add_child(part)
	await idle(3)
	assert_false(turret.has_target())
	var other := make_foe(Vector2(500, 0))
	await idle(8)
	assert_eq(turret.get_target(), other)


func test_the_filter_group_a_path_and_the_mouse() -> void:
	make_foe(Vector2(50, 0))
	var flying := make_foe(Vector2(0, 80))
	flying.add_to_group(&"flying")
	var turret := make_turret()
	turret.filter_group = &"flying"
	await idle(2)
	assert_eq(turret.get_target(), flying)
	turret.target_source = BulletTurret2D.SOURCE_NODE_PATH
	var named := Node2D.new()
	named.name = "Named"
	named.position = Vector2(-70, 0)
	add(named)
	turret.target_path = turret.get_path_to(named)
	await idle(2)
	assert_eq(turret.get_target(), named)
	turret.target_source = BulletTurret2D.SOURCE_MOUSE
	mouse_to(Vector2(30, 40))
	await idle(2)
	assert_almost_eq(turret.get_aim_position(), factory.get_global_mouse_position(), Vector2(0.1, 0.1))
	assert_true(turret.has_target())


func test_an_empty_setting_is_reported_once() -> void:
	var turret := make_turret()
	turret.target_group = &""
	await idle(3)
	expect_warning_sequence(["BulletTurret2D: target_group is empty, the turret finds nobody."])
	turret.target_source = BulletTurret2D.SOURCE_NODE_PATH
	await idle(3)
	expect_warning_sequence(["BulletTurret2D: target_path is empty, the turret finds nobody."])
	turret.target_source = BulletTurret2D.SOURCE_NODE_GROUP
	turret.target_group = &"foes"
	turret.pick = BulletTurret2D.PICK_LOWEST_VALUE
	await idle(3)
	expect_warning_sequence(["BulletTurret2D: pick_property is empty, the first target in range is taken."])


# ---- How it turns ----------------------------------------------------------


func test_it_turns_at_its_speed_and_reports_the_lock() -> void:
	var foe := make_foe(Vector2(0, 100))
	var turret := make_turret()
	turret.turn_speed_degrees = 90.0
	turret.fire_angle_degrees = 0.5
	watch_signals(turret)
	await idle(31)
	assert_almost_eq(turret.rotation_degrees, 45.0, 1.6)
	assert_signal_emit_count(turret, "locked_on", 0)
	await idle(33)
	assert_almost_eq(turret.rotation_degrees, 90.0, 0.01)
	assert_signal_emit_count(turret, "locked_on", 1)
	assert_eq(get_signal_parameters(turret, "locked_on"), [foe])
	turret.turn_speed_degrees = 0.0
	foe.position = Vector2(-100, -100)
	await idle()
	assert_almost_eq(turret.rotation_degrees, -135.0, 0.01, "at once")


func test_it_points_right_under_any_parent() -> void:
	var foe := make_foe(Vector2(130, 70))
	for frame: Transform2D in [
			Transform2D(1.0, Vector2(20, -30)), Transform2D(0.4, Vector2(2, 0.5), 0.0, Vector2(-10, 5)),
			Transform2D(0.0, Vector2(-1, 1), 0.0, Vector2.ZERO), Transform2D(2.0, Vector2(1, -3), 0.3, Vector2(9, 9))]:
		for own: Vector2 in [Vector2.ONE, Vector2(-1, 1), Vector2(1, -1), Vector2(0.2, 4)]:
			var parent := Node2D.new()
			parent.transform = frame
			add(parent)
			var turret := BulletTurret2D.new()
			turret.target_group = &"foes"
			turret.turn_speed_degrees = 0.0
			turret.scale = own
			parent.add_child(turret)
			await idle(2)
			var nose := turret.global_transform * Vector2(10, 0) - turret.global_position
			assert_almost_eq(absf(nose.angle_to(foe.position - turret.global_position)), 0.0, 0.001, "%s, %s" % [frame, own])
			turret.free()


func test_it_never_turns_through_the_part_its_arc_leaves_out() -> void:
	var foe := make_foe(Vector2.from_angle(deg_to_rad(110)) * 100.0)
	var turret := make_turret()
	turret.arc_degrees = 240.0
	turret.turn_speed_degrees = 600.0
	await idle(20)
	assert_almost_eq(turret.rotation_degrees, 110.0, 0.1)
	foe.position = Vector2.from_angle(deg_to_rad(-110)) * 100.0
	for i in 30:
		await idle()
		assert_lt(absf(turret.rotation_degrees), 120.1)
	assert_almost_eq(turret.rotation_degrees, -110.0, 0.1, "the long way round")


func test_the_arc_is_around_its_rest_direction() -> void:
	var turret := BulletTurret2D.new()
	turret.rotation = PI
	turret.target_group = &"foes"
	turret.arc_degrees = 60.0
	turret.return_to_rest = true
	turret.turn_speed_degrees = 0.0
	add(turret)
	var foe := make_foe(Vector2(100, 0))
	await idle(2)
	assert_false(turret.has_target())
	foe.position = Vector2(-100, 30)
	await idle(8)
	assert_almost_eq(_angle_error(turret, foe.position), 0.0, 0.001)
	foe.queue_free()
	await idle(3)
	assert_almost_eq(absf(turret.rotation), PI, 0.001, "back to rest")
	turret.rotation = 0.0
	turret.rest_here()
	foe = make_foe(Vector2(100, 0))
	await idle(8)
	assert_eq(turret.get_target(), foe)


func test_broken_places_break_nothing() -> void:
	var foe := make_foe(Vector2(NAN, 0))
	var turret := make_turret()
	await idle(3)
	assert_false(turret.has_target())
	foe.position = Vector2.ZERO # on top of it
	await idle(8)
	assert_true(turret.is_on_target())
	assert_eq(turret.rotation, 0.0)
	turret.scale = Vector2.ZERO
	await idle(3)
	turret.scale = Vector2.ONE
	turret.position = Vector2(1e30, -1e30)
	await idle(8)
	assert_true(is_finite(turret.rotation))
	turret.position = Vector2(INF, 0)
	await idle(8)
	assert_true(is_finite(turret.rotation))


# ---- Leading ---------------------------------------------------------------


## The bullet of a turret that leads meets a target that flies on, wherever it
## goes, with a barrel and without; without lead it passes behind.
func test_led_shots_meet_a_moving_target() -> void:
	for barrel: float in [0.0, 40.0]:
		for velocity: Vector2 in [Vector2(0, 220), Vector2(-150, 90), Vector2(180, -60)]:
			assert_lt(await _closest_pass(true, barrel, velocity), 1.5, "barrel %s, target %s" % [barrel, velocity])
	assert_gt(await _closest_pass(false, 40.0, Vector2(0, 220)), 40.0)


## How near the bullet comes to the target, also between two ticks.
func _closest_pass(leads: bool, barrel: float, velocity: Vector2) -> float:
	var foe := make_foe(Vector2(260, -120))
	var turret := make_turret()
	turret.turn_speed_degrees = 0.0
	turret.lead_target = leads
	var gun := BulletSpawner2D.new()
	gun.spawn_data = H.make_volley_data(1, 500.0, 5.0)
	gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_CUSTOM
	gun.helper_custom_transforms = [Transform2D.IDENTITY] as Array[Transform2D]
	gun.shoot_interval_sec = 100.0
	gun.position.x = barrel
	gun.max_volleys = 1
	turret.add_child(gun)
	var best := INF
	var way := []
	for i in 150:
		foe.position += velocity / 60.0
		await physics(1)
		for v: BulletVolley2D in gun.get_live_volleys():
			way.append(origins(v)[0] - foe.position)
			best = minf(best, Geometry2D.get_closest_point_to_segment(Vector2.ZERO, way[maxi(way.size() - 2, 0)], way[-1]).length())
	turret.free()
	foe.free()
	factory.clear_active_bullets()
	return best


func test_picking_the_same_target_again_changes_nothing() -> void:
	var foe := make_foe(Vector2(200, 0))
	var turret := make_turret()
	turret.keep_target = false
	turret.search_interval_sec = 0.0
	turret.lead_target = true
	turret.lead_speed = 500.0
	watch_signals(turret)
	var locked := 0
	for i in 60:
		foe.position.y += 2.0
		await idle()
		locked += int(turret.is_on_target())
	assert_gte(locked, 58, "on it all the time")
	assert_signal_emit_count(turret, "target_changed", 1)
	assert_signal_emit_count(turret, "locked_on", 1)


func test_a_target_that_outruns_the_bullets_is_aimed_at_where_it_is() -> void:
	var foe := make_foe(Vector2(100, 0))
	var turret := make_turret()
	turret.lead_target = true
	turret.lead_speed = 50.0
	turret.turn_speed_degrees = 0.0
	for i in 20:
		foe.position.x += 30.0
		await idle()
	assert_almost_eq(turret.rotation, 0.0, 0.001)
	assert_true(turret.get_aim_position().is_finite())


## A standalone turret follows the tree's interpolation setting. Use physics
## for all three and sample at physics_frame, before the next step starts.
func test_shared_search_deadlines(hz: int = use_parameters([30, 60, 120, 240])) -> void:
	var tree := get_tree()
	var interpolation := tree.physics_interpolation
	var original := Engine.physics_ticks_per_second
	tree.physics_interpolation = true
	Engine.physics_ticks_per_second = hz
	await idle(2)
	await physics()
	var actor := BulletActor2D.new()
	actor.add_child(ActorState2D.new())
	var player := BulletPlayer2D.new()
	player.aim = BulletPlayer2D.AIM_NEAREST_TARGET
	player.stays_on_screen = false
	var seekers := [actor, player, BulletTurret2D.new()]
	for seeker in seekers:
		seeker.target_group = &"foes"
		seeker.keep_target = false
		seeker.search_interval_sec = 0.1
		add_child(seeker)
	await physics() # first search, empty
	var far := make_foe(Vector2(100, 0))
	await physics(int(hz / 10.0) - 1)
	for seeker in seekers:
		assert_null(seeker.get_target(), seeker.get_class())
	await physics()
	for seeker in seekers:
		assert_eq(seeker.get_target(), far, seeker.get_class() + " at 0.1 s")
		seeker.search_interval_sec = 0.11
	await physics() # setting change starts a fresh search
	var near := make_foe(Vector2(20, 0))
	var elapsed := 0
	for n in range(1, 6):
		var due := ceili(n * 0.11 * hz - 1e-8)
		var want := near if n % 2 else far
		var previous := far if n % 2 else near
		await physics(due - elapsed - 1)
		for seeker in seekers:
			assert_eq(seeker.get_target(), previous, "%s before tick %d" % [seeker.get_class(), due])
		await physics()
		for seeker in seekers:
			assert_eq(seeker.get_target(), want, "%s at tick %d" % [seeker.get_class(), due])
		elapsed = due
		near.position.x = 200 if n % 2 else 20
	near.remove_from_group(&"foes")
	await physics()
	near.position.x = 20
	near.add_to_group(&"foes")
	await physics(ceili(0.11 * hz) - 1)
	for seeker in seekers:
		assert_eq(seeker.get_target(), far, "forced loss restarts the full wait")
	await physics()
	for seeker in seekers:
		assert_eq(seeker.get_target(), near)
		seeker.free()
	Engine.physics_ticks_per_second = original
	tree.physics_interpolation = interpolation


class CountSearches extends Node2D:
	var reads := 0
	var score: int:
		get:
			reads += 1
			return 1


func test_zero_and_sub_tick_search_read_each_candidate_once_per_tick() -> void:
	var foe := CountSearches.new()
	foe.position.x = 50
	foe.add_to_group(&"foes")
	add(foe)
	var turret := make_turret()
	turret.keep_target = false
	turret.pick = BulletTurret2D.PICK_HIGHEST_VALUE
	turret.pick_property = "score"
	for interval in [0.0, 0.001]:
		turret.search_interval_sec = interval
		foe.reads = 0
		await idle(6)
		assert_eq(foe.reads, 6, "interval %s" % interval)
