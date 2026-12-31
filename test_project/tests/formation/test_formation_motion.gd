extends BlastTest
## BulletFormation2D, how held bullets move: exactly in their slot once seated
## (over any time, any node motion, frozen ticks), never slower than their own
## way in, facing where the setting says, and with every readout (velocity,
## hitbox, lifetime) telling the truth.

const DT := 1.0 / 60.0


## The largest distance between a seated bullet and its slot.
func _off_slot(f: BulletFormation2D, v: BulletVolley2D) -> float:
	var worst := 0.0
	var spots := f.get_slot_positions()
	for i in v.get_amount_bullets():
		if v.bullet_get_formation_phase(i) == BulletFormation2D.PHASE_SEATED:
			worst = maxf(worst, v.get_bullet_transform(i).origin.distance_to(spots[v.bullet_get_formation_slot(i)]))
	return worst


func test_seated_bullets_stay_exactly_in_their_slots() -> void:
	var f := make_formation(6)
	f.orbit_speed_degrees = 333.0
	f.pulse_amount = 0.4
	f.pulse_period_sec = 0.7
	var v := seat_volley(f, 6)
	assert_eq(f.get_seated_count(), 6)
	var worst := 0.0
	for i in 600:
		f.position += Vector2(sin(i * 0.1) * 9.0, 4.0)
		f.rotation += 0.05
		step_factory()
		worst = maxf(worst, _off_slot(f, v))
	assert_lt(worst, 0.001, "ten seconds of turning, breathing and flying add no error")
	assert_eq(f.get_seated_count(), 6, "nobody fell out")


func test_a_node_that_teleports_takes_its_seated_bullets_along() -> void:
	var f := make_formation(3)
	var v := seat_volley(f, 3)
	f.position = Vector2(-5000, 9000)
	step_factory()
	assert_lt(_off_slot(f, v), 0.01, "in one tick")
	assert_eq(f.get_seated_count(), 3)


func test_the_orbit_turns_at_its_speed_and_rings_can_alternate() -> void:
	var f := make_formation(4, Vector2.ZERO)
	f.ring_count = 2
	f.orbit_speed_degrees = 90.0
	f.alternate_rings = true
	f.join(quick_volley(1))
	var before := f.get_slot_positions()
	step_factory(60)
	var after := f.get_slot_positions()
	assert_almost_eq(rad_to_deg(before[0].angle_to(after[0])), 90.0, 0.01, "the inner ring")
	assert_almost_eq(rad_to_deg(before[2].angle_to(after[2])), -90.0, 0.01, "the outer one the other way")


func test_bullets_fly_in_at_travel_speed_and_never_overshoot() -> void:
	var f := make_formation(1, Vector2(600, 0))
	f.radius = 0.0
	f.orbit_speed_degrees = 0.0
	f.travel_speed = 300.0
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 50.0, 30.0))
	watch_signals(f)
	f.join(v)
	var last := 0.0
	for i in 119:
		step_factory()
		var x: float = origins(v)[0].x
		assert_almost_eq(x - last, 5.0, 0.01, "tick %d moves by travel_speed" % i)
		last = x
	assert_eq(v.bullet_get_formation_phase(0), BulletFormation2D.PHASE_FLYING_IN)
	step_factory(2)
	assert_almost_eq(origins(v)[0], Vector2(600, 0), Vector2(0.001, 0.001))
	assert_eq(v.bullet_get_formation_phase(0), BulletFormation2D.PHASE_SEATED)
	assert_signal_emit_count(f, "bullet_seated", 1)


func test_a_slow_bullet_still_reaches_a_fast_formation() -> void:
	var f := make_formation(4, Vector2.ZERO)
	f.travel_speed = 60.0
	f.orbit_speed_degrees = 720.0
	f.radius = 150.0
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(4, 0.0, 30.0))
	f.join(v)
	for i in 400:
		f.position.x += 10.0 # 600 px/s, ten times travel_speed
		step_factory()
	assert_eq(f.get_seated_count(), 4, "the formation's own motion carries whoever is on the way")


func test_velocity_is_what_the_bullet_really_moved() -> void:
	var f := make_formation(3)
	f.orbit_speed_degrees = 200.0
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(3, 200.0, 30.0))
	f.join(v)
	for i in 120:
		var before := origins(v)
		f.position += Vector2(3, -2)
		step_factory()
		for b in 3:
			var moved: Vector2 = origins(v)[b] - before[b]
			assert_almost_eq(v.get_bullet_velocity(b) * DT, moved, Vector2(0.001, 0.001), "tick %d bullet %d" % [i, b])


func test_facing_in_every_mode() -> void:
	var f := make_formation(4)
	f.orbit_speed_degrees = 90.0
	f.facing_turn_speed_degrees = 0.0
	f.rotation = 0.3
	var v := seat_volley(f, 4)
	for facing: int in [BulletFormation2D.FACE_OUTWARD, BulletFormation2D.FACE_INWARD, BulletFormation2D.FACE_TRAVEL, BulletFormation2D.FACE_FORWARD]:
		f.facing = facing
		step_factory(2)
		for i in 4:
			var out: Vector2 = (origins(v)[i] - f.position).normalized()
			var expected: Vector2 = {
				BulletFormation2D.FACE_OUTWARD: out,
				BulletFormation2D.FACE_INWARD: -out,
				BulletFormation2D.FACE_TRAVEL: out.rotated(PI / 2),
				BulletFormation2D.FACE_FORWARD: Vector2.from_angle(0.3),
			}[facing]
			assert_lt(absf(Vector2.from_angle(v.get_bullet_transform(i).get_rotation()).angle_to(expected)), 0.02, "facing %d, bullet %d" % [facing, i])
			assert_lt(absf(v.get_bullet_direction(i).angle_to(expected)), 0.02, "its heading says the same")
	f.facing = BulletFormation2D.FACE_KEEP
	step_factory()
	var kept := v.get_bullet_transform(0).get_rotation()
	step_factory(30)
	assert_almost_eq(v.get_bullet_transform(0).get_rotation(), kept, 0.0001, "Keep turns nothing")


func test_the_facing_turns_no_faster_than_allowed() -> void:
	var f := make_formation(1)
	f.orbit_speed_degrees = 0.0
	f.facing = BulletFormation2D.FACE_FORWARD
	f.facing_turn_speed_degrees = 60.0
	var v := seat_volley(f, 1)
	step_factory(240)
	f.rotation = PI / 2
	step_factory(30)
	assert_almost_eq(rad_to_deg(v.get_bullet_transform(0).get_rotation()), 30.0, 0.5, "half a second at 60 degrees per second")


func test_a_trail_follows_the_path_of_its_node() -> void:
	var f := make_formation(5, Vector2.ZERO)
	f.layout = BulletFormation2D.LAYOUT_TRAIL
	f.spacing = 20.0
	assert_almost_eq(f.get_slot_positions()[4], Vector2(-100, 0), Vector2(0.01, 0.01), "before it moved: straight behind")
	var v := seat_volley(f, 5)
	for i in 60:
		f.position.x += 5.0
		step_factory()
	for i in 10:
		f.position.y += 5.0
		step_factory()
	assert_almost_eq(origins(v)[0], Vector2(300, 30), Vector2(0.5, 0.5), "20 px back along the path")
	assert_almost_eq(origins(v)[3], Vector2(270, 0), Vector2(1, 1), "80 px back: around the corner")
	assert_lt(_off_slot(f, v), 0.01)
	step_factory(30)
	assert_almost_eq(origins(v)[3], Vector2(270, 0), Vector2(1, 1), "a node at rest holds its trail")


func test_a_trail_keeps_its_shape_over_a_long_flight() -> void:
	var f := make_formation(8, Vector2.ZERO)
	f.layout = BulletFormation2D.LAYOUT_TRAIL
	f.spacing = 24.0
	var v := seat_volley(f, 8)
	var worst := 0.0
	for i in 3000:
		f.position += Vector2.from_angle(i * 0.01) * 6.0
		step_factory()
		if i > 100:
			for k in 7:
				worst = maxf(worst, absf(origins(v)[k].distance_to(origins(v)[k + 1]) - 24.0))
	assert_lt(worst, 0.6, "neighbours stay one spacing apart along the curve")


func test_close_ranks_leaves_no_gaps() -> void:
	var f := make_formation(6, Vector2.ZERO)
	f.close_ranks = true
	f.orbit_speed_degrees = 0.0
	f.radius = 100.0
	var v := seat_volley(f, 6)
	v.clear_bullet(1)
	v.clear_bullet(2)
	v.clear_bullet(4)
	step_factory(60)
	var left := [0, 3, 5].map(func(i: int) -> Vector2: return origins(v)[i])
	assert_almost_eq(min_pair_distance(left), 100.0 * sqrt(3.0), 0.05, "the three left form an even triangle")
	assert_eq(f.get_seated_count(), 3, "sliding is not leaving")


func test_smoothing_lags_behind_and_catches_up() -> void:
	var f := make_formation(1, Vector2.ZERO)
	f.radius = 0.0
	f.orbit_speed_degrees = 0.0
	f.follow_smoothing_sec = 0.2
	var v := seat_volley(f, 1)
	f.position.x += 100.0
	step_factory(12)
	assert_almost_eq(origins(v)[0].x, 100.0 * (1.0 - exp(-1.0)), 0.5, "0.2 s: one time constant")
	step_factory(180)
	assert_almost_eq(origins(v)[0].x, 100.0, 0.01)


func test_a_frozen_world_holds_the_formation_but_rides_the_node() -> void:
	var f := make_formation(3)
	var v := seat_volley(f, 3)
	factory.time_scale = 0.0
	var before := origins(v)
	step_factory(20)
	assert_eq(origins(v), before, "no turn while time stands")
	f.position += Vector2(40, 0)
	step_factory()
	assert_almost_eq(origins(v)[0], before[0] + Vector2(40, 0), Vector2(0.001, 0.001), "but it stays around its node")
	factory.time_scale = 1.0


## Wings, lines and grids are not carousels: only who asks for it gets a turn.
func test_a_formation_stands_still_until_told_to_turn(layout: BulletFormation2D.Layout = use_parameters([BulletFormation2D.LAYOUT_RING, BulletFormation2D.LAYOUT_LINE, BulletFormation2D.LAYOUT_WINGS, BulletFormation2D.LAYOUT_GRID])) -> void:
	var f := BulletFormation2D.new()
	f.layout = layout
	f.slot_count = 4
	add(f)
	var before := f.get_slot_positions()
	var v := seat_volley(f, 4)
	step_factory(60)
	assert_eq(f.get_slot_positions(), before)
	assert_almost_eq(origins(v)[0], f.get_slot_transform(v.bullet_get_formation_slot(0)).origin, Vector2.ONE * 0.001)


func test_the_formation_runs_on_its_bullets_clock() -> void:
	var f := make_formation(2, Vector2.ZERO)
	var v := seat_volley(f, 2)
	v.set_time_scale(0.5)
	var before: Vector2 = origins(v)[0]
	step_factory(60)
	assert_almost_eq(rad_to_deg(before.angle_to(origins(v)[0])), 45.0, 0.05, "90 degrees per second at half speed")
	v.set_time_scale(1.0)


func test_held_bullets_keep_their_lifetime_for_later() -> void:
	var f := make_formation(2)
	var data := H.make_volley_data(3, 100.0, 1.0)
	var v := seat_volley(f, 2, data)
	var left := v.get_bullet_life_time_left(0)
	watch_signals(factory)
	handle_events(factory)
	step_factory(300)
	assert_almost_eq(v.get_bullet_life_time_left(0), left, 0.0001, "it stands still in the slot")
	assert_eq(v.get_active_bullet_count(), 2, "the third bullet, outside, ended on time")
	f.launch()
	step_factory(int(left * 60.0) - 2)
	assert_eq(v.get_active_bullet_count(), 2, "launched: it goes on where it stood")
	step_factory(4)
	assert_eq(v.get_active_bullet_count(), 0)


func test_hold_life_time_off_lets_them_expire_in_the_slot() -> void:
	var f := make_formation(2)
	f.hold_life_time = false
	handle_events(factory)
	seat_volley(f, 2, H.make_volley_data(2, 100.0, 2.0))
	step_factory(121)
	assert_eq(f.get_member_count(), 0)


func test_despawn_bounds_spare_held_bullets() -> void:
	var f := make_formation(2)
	factory.despawn_bounds_enabled = true
	factory.despawn_bounds_rect = Rect2(-1000, -1000, 2000, 2000)
	var v := seat_volley(f, 2)
	f.position = Vector2(3000, 0)
	step_factory(10)
	assert_eq(v.get_active_bullet_count(), 2, "their formation decides where they are")
	f.launch_aim = BulletFormation2D.LAUNCH_FORWARD # away: bullets heading back in are spared
	f.launch()
	step_factory(10)
	assert_eq(v.get_active_bullet_count(), 0, "launched out there: gone like any other")


func test_a_node_out_of_the_tree_leaves_the_slots_where_they_are() -> void:
	var f := make_formation(2)
	f.orbit_speed_degrees = 0.0
	var v := seat_volley(f, 2)
	var before := origins(v)
	remove_child(f)
	step_factory(10)
	assert_eq(origins(v), before)
	f.position += Vector2(0, 50)
	add_child(f)
	step_factory()
	assert_almost_eq(origins(v)[0], before[0] + Vector2(0, 50), Vector2(0.001, 0.001), "back in: around it again")


func test_extreme_settings_never_break_a_bullet() -> void:
	for value: float in [1e30, 3e38, 1e9, 1e-30]:
		var f := make_formation(5)
		f.radius = value
		f.ring_spacing = value
		f.ring_count = 3
		f.travel_speed = value
		f.orbit_speed_degrees = value
		f.follow_smoothing_sec = value
		f.pulse_amount = 1.0
		f.pulse_period_sec = value
		f.slots_offset = Vector2(value, -value)
		var v := quick_volley(5)
		f.join(v)
		for layout: int in [BulletFormation2D.LAYOUT_RING, BulletFormation2D.LAYOUT_LINE, BulletFormation2D.LAYOUT_WINGS, BulletFormation2D.LAYOUT_GRID, BulletFormation2D.LAYOUT_TRAIL]:
			f.layout = layout
			f.spacing = value
			f.position += Vector2(5, 5)
			step_factory(5)
			assert_eq(broken_bullets(v, false), [], "value %s, layout %d" % [value, layout])
		f.launch()
		step_factory(3)
		assert_eq(broken_bullets(v, false), [], "launched at %s" % value)
		v.clear_all_bullets()


func test_a_bullet_swings_into_a_fast_ring_instead_of_being_dragged_along() -> void:
	var f := make_formation(1, Vector2.ZERO)
	f.radius = 100.0
	f.orbit_speed_degrees = 360.0 # its slot moves ~10.5 px a tick
	f.travel_speed = 60.0 # 1 px a tick
	f.swing_in_sec = 1.0
	var v := quick_volley(1)
	v.teleport_bullet(0, Vector2(-300, 0))
	f.join(v)
	var steps := []
	for i in 60:
		var from: Vector2 = origins(v)[0]
		step_factory()
		steps.append(from.distance_to(origins(v)[0]))
	assert_lt(float(steps[0]), 1.0 + 10.5 / 60.0 + 0.01, "a sixtieth of the slot's motion in the first tick")
	assert_between(float(steps[29]), 3.0, 7.0, "half of it after half a second")
	f.swing_in_sec = 0.0
	v.leave_formation()
	v.teleport_bullet(0, Vector2(-300, 0))
	f.join(v)
	var before: Vector2 = origins(v)[0]
	step_factory()
	assert_gt(before.distance_to(origins(v)[0]), 9.0, "0: carried along at once")


func test_a_held_bullet_no_longer_falls() -> void:
	var data := H.make_volley_data(1, 200.0, 30.0)
	data.gravity = Vector2(0, 600)
	var v: BulletVolley2D = factory.spawn_volley(data)
	step_factory(30)
	assert_gt(v.get_bullet_velocity(0).y, 250.0, "it fell for half a second")
	var f := make_formation(1)
	f.launch_aim = BulletFormation2D.LAUNCH_FORWARD
	f.join(v)
	step_factory(120)
	assert_eq(f.get_seated_count(), 1)
	f.launch()
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(200, 0), Vector2(0.05, 0.05), "it leaves without the old fall speed")
	step_factory(6)
	assert_almost_eq(v.get_bullet_velocity(0).y, 60.0, 0.5, "and falls again from there")


## A player that comes back at its start calls reset_physics_interpolation(): Godot draws no way
## between the places, and the blades around it showed up in the middle of the screen.
func test_a_node_that_jumps_draws_its_seated_bullets_at_the_new_place(smoothing: float = use_parameters([0.0, 0.5])) -> void:
	get_tree().physics_interpolation = true
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	var carrier := Node2D.new()
	add(carrier)
	var f := make_formation(4)
	f.reparent(carrier)
	f.follow_smoothing_sec = smoothing
	f.orbit_speed_degrees = 0.0
	var v := seat_volley(f, 4)
	step_factory(2)
	for jumps: bool in [false, true]:
		var from := v.get_bullet_transform(0).origin
		carrier.position += Vector2(800, 0)
		if jumps:
			carrier.reset_physics_interpolation()
		step_factory()
		var drawn := v.get_bullet_drawn_transform(0).origin
		if jumps:
			assert_almost_eq(drawn, f.get_slot_positions()[0], Vector2.ONE * 0.01, "no way between")
			assert_gt(from.distance_to(drawn), 700.0)
		elif smoothing == 0.0:
			assert_almost_eq(drawn, from + Vector2(800, 0) * Engine.get_physics_interpolation_fraction(), Vector2.ONE * 0.01, "a move is drawn on its way")
	carrier.position += Vector2(10, 0)
	var last := v.get_bullet_transform(0).origin
	step_factory()
	assert_lt(last.distance_to(v.get_bullet_transform(0).origin), 10.01, "and then it follows as before")
	assert_eq(f.get_seated_count(), 4, "nobody fell out")
	get_tree().physics_interpolation = false
