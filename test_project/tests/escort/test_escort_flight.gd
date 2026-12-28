extends BlastTest
## BulletEscort2D, how escorts fly: exactly in their places around a leader
## that has moved already in the same tick (turning, tilted, breathing, facing
## as set), on their way to it, along with a leader that is teleported, and
## what they do once it ends.

const DT := 1.0 / 60.0


func _settings() -> BulletEscort2D:
	var e := BulletEscort2D.new()
	e.turn_with_leader = false
	return e


func _leader(speed := 200.0, n := 1) -> BulletVolley2D:
	return quick_volley(n, speed, 60.0)


## Where bullet i of `v` is, seen from its leader.
func _from_leader(v: BulletVolley2D, i: int) -> Vector2:
	return v.get_bullet_transform(i).origin - v.get_escorted_volley().get_bullet_transform(v.bullet_get_leader(i)).origin


func test_escorts_stay_exactly_in_their_places() -> void:
	var lead := _leader()
	var e := _settings()
	e.spin_speed_degrees = 333.0
	var v := escort_ring(lead, 5, 40.0, null, e)
	var worst := 0.0
	for tick in 600:
		lead.set_bullet_direction(0, Vector2.from_angle(tick * 0.02))
		step_factory()
		for i in 5:
			var expected := Vector2(40, 0).rotated(TAU * i / 5.0 + deg_to_rad(333.0) * DT * (tick + 1))
			worst = maxf(worst, _from_leader(v, i).distance_to(expected))
	assert_lt(worst, 0.01, "ten seconds of a turning flight add no error")
	for i in 5:
		assert_eq(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_RIDING)


func test_escorts_fired_before_their_leader_never_lag_behind_it() -> void:
	# The older volley comes first in the factory's list; it must move second.
	var v := quick_volley(3, 100.0, 60.0)
	var lead := _leader(600.0)
	v.escort_bullets(lead, _settings(), PackedInt32Array(), PackedVector2Array([Vector2(30, 0), Vector2(0, 30), Vector2(-30, 0)]))
	step_factory(60)
	for tick in 30:
		step_factory()
		for i in 3:
			assert_almost_eq(_from_leader(v, i).length(), 30.0, 0.01, "tick %d" % tick)


func test_escorts_of_escorts_of_escorts_are_exact_in_the_same_tick() -> void:
	var lead := _leader(500.0)
	var e := _settings()
	var moons := escort_ring(lead, 2, 60.0, null, e)
	var small := escort_ring(moons, 2, 20.0, null, e)
	var dust := escort_ring(small, 2, 6.0, null, e)
	step_factory(90)
	for tick in 20:
		step_factory()
		for i in 8:
			assert_almost_eq(_from_leader(dust, i).length(), 6.0, 0.01)
		for i in 4:
			assert_almost_eq(_from_leader(small, i).length(), 20.0, 0.01)
	assert_eq(lead.get_escort_volleys(), [moons] as Array[BulletVolley2D])
	assert_eq(moons.get_escort_volleys(), [small] as Array[BulletVolley2D])


func test_places_turn_with_the_leader_at_turn_speed() -> void:
	var lead := _leader()
	var e := BulletEscort2D.new()
	e.spin_speed_degrees = 0.0
	e.turn_speed_degrees = 180.0
	var v := quick_volley(1, 100.0, 60.0)
	v.escort_bullets(lead, e, PackedInt32Array(), PackedVector2Array([Vector2(50, 0)]))
	step_factory(60)
	assert_almost_eq(_from_leader(v, 0), Vector2(50, 0), Vector2(0.01, 0.01), "ahead of it")
	lead.set_bullet_direction(0, Vector2.DOWN)
	step_factory(15)
	assert_almost_eq(rad_to_deg(_from_leader(v, 0).angle()), 45.0, 0.1, "a quarter of a second at 180 degrees per second")
	step_factory(30)
	assert_almost_eq(_from_leader(v, 0), Vector2(0, 50), Vector2(0.01, 0.01), "and no farther")
	e.turn_speed_degrees = 0.0
	lead.set_bullet_direction(0, Vector2.LEFT)
	step_factory()
	assert_almost_eq(_from_leader(v, 0), Vector2(-50, 0), Vector2(0.01, 0.01), "0 = at once")


func test_flat_tilted_and_breathing_places_follow_their_formula() -> void:
	var lead := _leader()
	var e := _settings()
	e.spin_speed_degrees = 200.0
	e.flatness = 0.7
	e.tilt_degrees = 20.0
	e.tilt_step_degrees = 60.0
	e.pulse_amount = 0.25
	e.pulse_sec = 0.8
	e.pulse_spread = 0.3
	var v := escort_ring(lead, 3, 50.0, null, e)
	step_factory(60) # into the ellipse
	var worst := 0.0
	for tick in range(60, 200):
		step_factory()
		var t := (tick + 1) * DT
		for i in 3:
			var at := Vector2(50, 0).rotated(TAU * i / 3.0 + deg_to_rad(200.0) * t)
			at *= 1.0 + 0.25 * sin(TAU * (t / 0.8 + i * 0.3))
			var tilt := deg_to_rad(20.0 + 60.0 * i)
			at = (at.rotated(-tilt) * Vector2(1.0, 0.3)).rotated(tilt)
			worst = maxf(worst, _from_leader(v, i).distance_to(at))
	assert_lt(worst, 0.02)


func test_the_way_to_a_place_is_smooth_and_ends_in_it() -> void:
	var lead := _leader(100.0)
	var e := _settings()
	e.travel_speed = 300.0
	e.smooth_sec = 0.2
	e.spin_speed_degrees = 0.0
	var data := H.make_volley_data(1, 100.0, 60.0)
	data.transforms = [Transform2D(0.0, Vector2(-400, 0))]
	var v: BulletVolley2D = factory.spawn_volley(data)
	v.escort_bullets(lead, e, PackedInt32Array(), PackedVector2Array([Vector2(0, -30)]))
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_JOINING)
	var last := v.get_bullet_transform(0).origin
	var speed := 100.0
	var ticks := 0
	while v.bullet_get_escort_phase(0) == BulletEscort2D.PHASE_JOINING and ticks < 300:
		step_factory()
		ticks += 1
		var now := v.get_bullet_transform(0).origin
		var flown := now.distance_to(last) / DT
		last = now
		if v.bullet_get_escort_phase(0) == BulletEscort2D.PHASE_JOINING:
			assert_lt(absf(flown - speed), 40.0, "no jerk at tick %d" % ticks)
			speed = flown
	assert_almost_eq(speed, 400.0, 1.0, "travel_speed on top of the leader's motion")
	assert_between(ticks, 60, 120)
	assert_almost_eq(_from_leader(v, 0), Vector2(0, -30), Vector2(0.01, 0.01))


func test_even_shares_explicit_leaders_and_wrapping_places() -> void:
	var lead := _leader(0.0, 3)
	var v := quick_volley(7, 100.0, 60.0)
	assert_eq(v.escort_bullets(lead), 7, "without settings: the defaults")
	var of: Array = range(7).map(func(i: int) -> int: return v.bullet_get_leader(i))
	assert_eq(of, [0, 0, 0, 1, 1, 2, 2], "even shares in order")
	assert_not_null(v.get_escort())
	assert_eq(v.escort_bullets(lead, _settings(), PackedInt32Array([2, -1, 2, 0, -1, 2, 0]), PackedVector2Array([Vector2(10, 0), Vector2(0, 20)])), 5)
	assert_eq(range(7).map(func(i: int) -> int: return v.bullet_get_leader(i)), [2, -1, 2, 0, -1, 2, 0])
	assert_eq(v.bullet_get_escort_phase(1), BulletEscort2D.PHASE_NONE, "-1 flies on its own")
	v.get_escort().spin_speed_degrees = 0.0
	step_factory(120)
	assert_almost_eq(_from_leader(v, 0), Vector2(10, 0), Vector2(0.01, 0.01))
	assert_almost_eq(_from_leader(v, 2), Vector2(0, 20), Vector2(0.01, 0.01))
	assert_almost_eq(_from_leader(v, 5), Vector2(10, 0), Vector2(0.01, 0.01), "the third one takes the first place again")
	lead.disable_bullet(0)
	var w := quick_volley(4, 100.0, 60.0)
	w.escort_bullets(lead)
	assert_eq(range(4).map(func(i: int) -> int: return w.bullet_get_leader(i)), [1, 1, 2, 2], "only bullets that fly lead")


func test_refused_arguments_change_nothing() -> void:
	var lead := _leader()
	var v := escort_ring(lead, 2)
	var small := escort_ring(v, 1, 9.0)
	var before := v.get_escort()
	assert_eq(v.escort_bullets(null), 0)
	expect_error_sequence(["escort_bullets: leaders must be a live BulletVolley2D, nothing changed."])
	assert_eq(v.escort_bullets(v), 0)
	expect_error_sequence(["escort_bullets: the bullets would escort themselves (leaders is this volley, or escorts it), nothing changed."])
	assert_eq(lead.escort_bullets(small), 0)
	expect_error_sequence(["escort_bullets: the bullets would escort themselves (leaders is this volley, or escorts it), nothing changed."])
	assert_eq(v.escort_bullets(lead, null, PackedInt32Array([0])), 0)
	expect_error_sequence(["escort_bullets: leader_bullets needs one entry per bullet of this volley (2), or none, nothing changed."])
	assert_eq(v.escort_bullets(lead, null, PackedInt32Array([0, 1])), 0)
	expect_error_sequence(["escort_bullets: leader_bullets[1] is no bullet of leaders (-1 = no leader), nothing changed."])
	assert_eq(v.escort_bullets(lead, null, PackedInt32Array(), PackedVector2Array([Vector2(INF, 0)])), 0)
	expect_error_sequence(["escort_bullets: places[0] must be finite, nothing changed."])
	var other: BulletFactory2D = add(BulletFactory2D.new())
	var foreign: BulletVolley2D = other.spawn_volley(H.make_volley_data(1))
	assert_eq(v.escort_bullets(foreign), 0)
	expect_error_sequence(["escort_bullets: both volleys must belong to the same BulletFactory2D, nothing changed."])
	assert_false(v.bullet_break_off(0, "there"))
	expect_error_sequence(["bullet_break_off: at must be a Node2D in the scene tree, a finite Vector2 or null (outward), nothing changed."])
	assert_eq(v.get_escort(), before)
	assert_eq(v.bullet_get_leader(1), 0)
	lead.disable_bullet(0)
	step_factory()
	assert_eq(v.escort_bullets(lead), 0)
	expect_errors_containing("leaders", 1)


func test_a_teleported_leader_takes_its_escorts_along_without_a_way() -> void:
	var lead := _leader(0.0, 2)
	var data := H.make_volley_data(4, 100.0, 60.0)
	data.monitorable = true
	data.collision_mask = 4
	data.continuous_collision = true # a way through the wall would hit it
	var v := escort_ring(lead, 2, 30.0, data)
	step_factory(5)
	var hits: Array = []
	factory.body_entered.connect(func(_body: Object, _v: BulletVolley2D, i: int, _data: Resource, _at: Transform2D) -> void: hits.append(i))
	make_wall(Vector2(1000, 0))
	await idle(2)
	var stays := v.get_bullet_transform(2).origin
	lead.teleport_bullet(0, Vector2(2000, 0))
	await idle(3)
	for i in 2:
		assert_almost_eq(_from_leader(v, i).length(), 30.0, 0.01, "with it")
		assert_eq(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_RIDING, "no way back to fly")
	assert_lt(v.get_bullet_transform(2).origin.distance_to(stays), 10.0, "the other leader's escort stayed")
	assert_eq(hits, [], "nobody flew through the wall")
	lead.teleport_shift_all_bullets(Vector2(0, 700))
	step_factory()
	for i in 4:
		assert_almost_eq(_from_leader(v, i).length(), 30.0, 0.01)
	var t := lead.get_bullet_transform(1)
	t.origin += Vector2(500, 0)
	lead.set_bullet_transform(1, t)
	step_factory()
	assert_almost_eq(_from_leader(v, 3).length(), 30.0, 0.01, "set_bullet_transform too")


func test_what_escorts_do_when_their_leader_ends() -> void:
	for rule in [BulletEscort2D.LEADER_END_FLY_ON, BulletEscort2D.LEADER_END_SCATTER, BulletEscort2D.LEADER_END_STAY, BulletEscort2D.LEADER_END_WITH_IT]:
		var lead := _leader(120.0)
		var e := _settings()
		e.when_leader_ends = rule
		var v := escort_ring(lead, 4, 40.0, H.make_volley_data(4, 250.0, 30.0), e)
		var lost: Array = []
		var note := func(_v: BulletVolley2D, i: int) -> void: lost.append(i)
		factory.escort_leader_lost.connect(note)
		step_factory(20)
		var middle := lead.get_bullet_transform(0).origin
		var flown: Array = range(4).map(func(i: int) -> Vector2: return v.get_bullet_velocity(i))
		var spots := origins(v)
		lead.disable_bullet(0)
		step_factory()
		lost.sort()
		assert_eq(lost, [0, 1, 2, 3], "each once (rule %d)" % rule)
		step_factory(3)
		assert_eq(lost.size(), 4)
		factory.escort_leader_lost.disconnect(note)
		match rule:
			BulletEscort2D.LEADER_END_FLY_ON:
				for i in 4:
					assert_almost_eq(v.get_bullet_velocity(i), (flown[i] as Vector2).normalized() * 250.0, Vector2(0.1, 0.1), "the way it flew, at its own speed")
				assert_null(v.get_escort())
			BulletEscort2D.LEADER_END_SCATTER:
				for i in 4:
					assert_almost_eq(v.get_bullet_velocity(i), ((spots[i] as Vector2) - middle).normalized() * 250.0, Vector2(0.1, 0.1), "outward")
			BulletEscort2D.LEADER_END_STAY:
				step_factory(100)
				for i in 4:
					assert_eq(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_STAYING)
					assert_almost_eq(v.get_bullet_transform(i).origin.distance_to(middle), 40.0, 0.01, "around the spot")
					assert_eq(v.bullet_get_leader(i), -1)
			BulletEscort2D.LEADER_END_WITH_IT:
				assert_eq(v.get_active_bullet_count(), 0, "gone with it")


func test_ending_with_the_leader_is_a_lifetime_end() -> void:
	var lead := _leader()
	var e := _settings()
	e.when_leader_ends = BulletEscort2D.LEADER_END_WITH_IT
	var data := H.make_volley_data(3, 0.0, 5.0)
	data.is_life_time_infinite = true
	data.is_life_time_over_signal_enabled = true
	escort_ring(lead, 3, 20.0, data, e)
	var over: Array = []
	factory.life_time_over.connect(func(_v: BulletVolley2D, list: Array) -> void: over.append_array(list))
	step_factory(10)
	lead.clear_bullet(0)
	step_factory()
	over.sort()
	assert_eq(over, [0, 1, 2], "life_time_over, so splits and effects on it work too")


func test_escorts_without_a_speed_keep_the_one_they_flew_with() -> void:
	var lead := _leader(300.0)
	var e := _settings()
	e.spin_speed_degrees = 0.0
	var v := escort_ring(lead, 2, 20.0, H.make_volley_data(2, 0.0, 30.0), e)
	step_factory(5)
	v.leave_escort(0)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_NONE)
	assert_eq(v.bullet_get_escort_phase(1), BulletEscort2D.PHASE_RIDING)
	assert_almost_eq(v.get_bullet_velocity(0), Vector2(300, 0), Vector2(0.1, 0.1))
	v.leave_escort()
	assert_null(v.get_escort(), "nobody rides any more")
	step_factory(60)
	assert_almost_eq(v.get_bullet_transform(1).origin.x, lead.get_bullet_transform(0).origin.x - 20.0, 0.1)


func test_launches_one_after_another_outward() -> void:
	var lead := _leader(0.0)
	var e := _settings()
	e.spin_speed_degrees = 0.0
	e.launch_after_sec = 0.5
	e.launch_step_sec = 0.2
	var v := escort_ring(lead, 3, 30.0, H.make_volley_data(3, 400.0, 30.0), e)
	var left: Array = []
	var tick := [0]
	factory.escort_broke_away.connect(func(_v: BulletVolley2D, i: int, target: Node2D) -> void: left.append([i, tick[0], target == null]))
	for k in 90:
		tick[0] += 1
		step_factory()
	assert_eq(left, [[0, 30, true], [1, 42, true], [2, 54, true]])
	for i in 3:
		assert_almost_eq(v.get_bullet_velocity(i).angle_to(Vector2.from_angle(TAU * i / 3.0)), 0.0, 0.001, "outward")


func test_the_lifetime_stands_still_with_the_leader_only_when_asked() -> void:
	for hold in [true, false]:
		var lead := _leader()
		var e := _settings()
		e.hold_life_time = hold
		var v := escort_ring(lead, 2, 20.0, H.make_volley_data(2, 100.0, 1.0), e)
		step_factory(90)
		assert_eq(v.get_active_bullet_count(), 2 if hold else 0)
		if hold:
			v.leave_escort()
			step_factory(55)
			assert_eq(v.get_active_bullet_count(), 2, "its second starts now")
			step_factory(10)
			assert_eq(v.get_active_bullet_count(), 0)


func test_frozen_escorts_wake_and_catch_up() -> void:
	var lead := _leader(100.0, 2)
	var v := escort_ring(lead, 1, 30.0)
	step_factory(10)
	v.disable_bullet(0)
	step_factory(60)
	v.enable_bullet(0)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_JOINING)
	step_factory(60)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_RIDING)
	assert_almost_eq(_from_leader(v, 0).length(), 30.0, 0.01)
	lead.disable_bullet(0)
	lead.enable_bullet(0)
	step_factory()
	assert_eq(v.bullet_get_leader(0), -1, "a frozen leader is no leader any more, woken or not")


func test_every_facing() -> void:
	for facing in 5:
		var lead := _leader(200.0)
		lead.set_bullet_direction(0, Vector2.DOWN)
		var e := _settings()
		e.facing = facing
		var v := escort_ring(lead, 3, 30.0, null, e)
		step_factory(20)
		for i in 3:
			var out := _from_leader(v, i).normalized()
			var expected: Vector2 = [v.get_bullet_velocity(i).normalized(), out, -out, Vector2.DOWN, Vector2.RIGHT][facing]
			assert_almost_eq(v.get_bullet_direction(i), expected, Vector2(0.01, 0.01), "facing %d" % facing)
			assert_almost_eq(v.get_bullet_transform(i).x.normalized(), expected, Vector2(0.01, 0.01), "the sprite too")


func test_slow_motion_and_a_frozen_world() -> void:
	var lead := _leader(200.0)
	var v := escort_ring(lead, 2, 30.0)
	step_factory(10)
	v.time_scale = 0.0
	var before := _from_leader(v, 0)
	step_factory(30)
	assert_almost_eq(_from_leader(v, 0), before, Vector2(0.01, 0.01), "its own clock stands: no spin, still with its leader")
	v.time_scale = 1.0
	lead.time_scale = 0.0
	var spot := lead.get_bullet_transform(0).origin
	step_factory(30)
	assert_eq(lead.get_bullet_transform(0).origin, spot)
	assert_almost_eq(before.angle_to(_from_leader(v, 0)), deg_to_rad(60.0), 0.001, "half a second at 120 degrees per second")


func test_the_last_one_that_takes_a_bullet_has_it() -> void:
	var lead := _leader(0.0)
	var f := make_formation(4, Vector2(500, 500))
	var v := seat_volley(f, 2)
	v.escort_bullets(lead)
	assert_eq(v.bullet_get_formation_phase(0), BulletFormation2D.PHASE_NONE)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_RIDING, "its place is where it was")
	step_factory(5)
	f.join(v, 0)
	assert_eq(v.bullet_get_escort_phase(0), BulletEscort2D.PHASE_NONE)
	assert_eq(v.bullet_get_escort_phase(1), BulletEscort2D.PHASE_RIDING)
	step_factory(120)
	assert_eq(v.bullet_get_formation_phase(0), BulletFormation2D.PHASE_SEATED)


func test_despawn_bounds_leave_riding_escorts_alone() -> void:
	factory.despawn_bounds_enabled = true
	factory.despawn_bounds_rect = Rect2(-1000, -100, 2000, 200)
	var lead := _leader(0.0)
	var e := _settings()
	e.when_leader_ends = BulletEscort2D.LEADER_END_STAY
	var v := escort_ring(lead, 4, 150.0, null, e)
	step_factory(120)
	assert_eq(v.get_active_bullet_count(), 4, "outside, but with their leader")
	lead.disable_bullet(0)
	step_factory(120)
	assert_lt(v.get_active_bullet_count(), 4, "on their own they despawn like every bullet")


func test_a_leader_volley_in_its_next_life_leads_nobody() -> void:
	var lead := _leader(0.0)
	var v := escort_ring(lead, 2, 30.0)
	lead.disable_bullet(0)
	var again := _leader(0.0)
	assert_eq(again, lead, "the pool's")
	step_factory()
	assert_null(v.get_escort())
	assert_eq(again.get_escort_volleys(), [] as Array[BulletVolley2D])


func test_extreme_settings_stay_finite() -> void:
	var lead := _leader(200.0)
	var e := _settings()
	var v := escort_ring(lead, 4, 30.0, null, e)
	for p in e.get_property_list():
		if (p.usage & PROPERTY_USAGE_STORAGE) == 0 or p.type != TYPE_FLOAT:
			continue
		var old: float = e.get(p.name)
		for value in [0.0, 0.01, 1.0, 1e6, 1e30, -1e30, 3e38]:
			e.set(p.name, value)
			step_factory(2)
		_claim_refusals(p.name)
		e.set(p.name, old)
		assert_true(origins(v).all(func(at: Vector2) -> bool: return at.is_finite()), p.name)
		assert_eq(broken_bullets(v), [], p.name)


## Values a property refuses report themselves: that is the setter contract's
## business (data/test_data_setter_contract), here only the flight counts.
func _claim_refusals(property: String) -> void:
	for err in get_errors():
		if not err.handled and err.contains_text("BulletEscort2D: %s " % property):
			err.handled = true
