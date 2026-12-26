extends BlastTest
## Clashes of fast bullets: a pair that meets between two ticks clashes, once,
## where and in the order it met, however far the bullets fly per tick. The
## pose after a tick alone missed every pair that had already passed.

const TICK := 1.0 / 60.0

var events: Array = []


func before_each() -> void:
	await super()
	events.clear()
	factory.bullet_clashed.connect(func(v: BulletVolley2D, i: int, other: Object, other_index: int, at: Vector2) -> void:
		events.append({"volley": v, "bullet": i, "other": other, "other_index": other_index, "at": at}))


func _clash(response: int, durability := 1) -> BulletClash2D:
	var c := BulletClash2D.new()
	c.response = response
	c.durability = durability
	return c


## One bullet (radius 5) at `from`, flying at `velocity`.
func _shot(from: Vector2, velocity: Vector2, clash: BulletClash2D, radius := 5.0) -> BulletVolley2D:
	var d := H.make_volley_data(1, velocity.length(), 30.0)
	d.all_bullet_speed_data[0].max_speed = 0.0
	d.transforms = [Transform2D(velocity.angle() if velocity != Vector2.ZERO else 0.0, from)]
	d.collision_shape = H.make_circle_shape(radius)
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.clash_join(clash)
	return v


func _at(v: BulletVolley2D) -> Vector2:
	return v.get_bullet_transform(0).origin


func _alive(v: BulletVolley2D) -> bool:
	return v.is_bullet_status_enabled(0)


func test_bullets_that_pass_each_other_between_two_ticks_clash(speed: float = use_parameters([600.0, 1500.0, 6000.0, 90000.0])) -> void:
	var c := _clash(BulletClash2D.CLASH_REPORT)
	for k in 12: # wherever in the tick they meet
		events.clear()
		var a := _shot(Vector2(-300 + k * 3.7, 0), Vector2(speed, 0), c)
		var b := _shot(Vector2(300, 0), Vector2(-speed, 0), c)
		step_factory(int(300.0 / (speed * TICK)) + 2)
		assert_eq(events.size(), 2, "one clash, reported by both sides (%d)" % k)
		if events.size() == 2:
			assert_almost_eq(events[0].at.x, k * 1.85, 6.0, "reported where they met")
		a.clear_bullet(0)
		b.clear_bullet(0)


func test_fast_bullets_bounce_back_instead_of_passing_through(speed: float = use_parameters([300.0, 700.0, 1100.0, 2500.0, 40000.0])) -> void:
	var c := _clash(BulletClash2D.CLASH_BOUNCE)
	var ticks := int(400.0 / (speed * TICK)) + 3
	for k in 12:
		var a := _shot(Vector2(-300 + k * 2.3, 0), Vector2(speed, 0), c)
		var b := _shot(Vector2(300, 0), Vector2(-speed, 0), c)
		step_factory(ticks)
		assert_lt(_at(a).x, _at(b).x, "neither came out on the other side (%d)" % k)
		assert_almost_eq(a.get_bullet_direction(0).x, -1.0, 0.001)
		assert_almost_eq(b.get_bullet_direction(0).x, 1.0, 0.001)
		a.clear_bullet(0)
		b.clear_bullet(0)


func test_a_bounced_bullet_is_put_where_it_touched() -> void:
	var a := _shot(Vector2(0, 0), Vector2(6000, 0), _clash(BulletClash2D.CLASH_BOUNCE)) # 100 px a tick
	var still := BulletClash2D.new()
	still.clash_mask = 0
	_shot(Vector2(50, 0), Vector2.ZERO, still)
	step_factory(1)
	assert_almost_eq(_at(a), Vector2(39.5, 0), Vector2(0.1, 0.1), "touching the other one, with the usual half pixel of air")
	step_factory(1)
	assert_almost_eq(_at(a), Vector2(-60.5, 0), Vector2(0.1, 0.1), "and off again at its speed")


## What it would have met behind the first one is spared.
func test_a_fast_shot_is_used_up_in_the_order_it_flies(durability: int = use_parameters([1, 2, 3])) -> void:
	for turned in 2:
		var orbs := []
		var order := range(5)
		if turned == 1:
			order.reverse() # not in the order they were spawned
		for i: int in order:
			orbs.append([i, _shot(Vector2(30 + i * 30, 0), Vector2.ZERO, _clash(BulletClash2D.CLASH_DESTROY))])
		var shot := _shot(Vector2.ZERO, Vector2(12000, 0), _clash(BulletClash2D.CLASH_DESTROY, durability)) # 200 px a tick
		events.clear()
		step_factory(1)
		assert_false(_alive(shot))
		var gone := orbs.filter(func(o: Array) -> bool: return not _alive(o[1])).map(func(o: Array) -> int: return o[0])
		gone.sort()
		assert_eq(gone, range(durability))
		assert_eq(events.size(), durability * 2)
		for o: Array in orbs:
			if _alive(o[1]):
				o[1].clear_bullet(0)


func test_a_shot_dies_where_it_clashed() -> void:
	factory.debug_set_bullet_event_log_enabled(true)
	var wall := BulletClash2D.new()
	wall.clash_mask = 0
	_shot(Vector2(50, 0), Vector2.ZERO, wall)
	var seen := []
	factory.bullet_clashed.connect(func(v: BulletVolley2D, _i: int, _o: Object, _oi: int, _p: Vector2) -> void: seen.append(_at(v).x))
	_shot(Vector2.ZERO, Vector2(12000, 0), _clash(BulletClash2D.CLASH_DESTROY))
	step_factory(1)
	assert_eq(seen.size(), 1)
	assert_almost_eq(float(seen[0]), 40.0, 0.1, "effects and splits start there")


func test_a_bounced_bullet_never_reaches_what_was_behind() -> void:
	var a := _shot(Vector2.ZERO, Vector2(12000, 0), _clash(BulletClash2D.CLASH_BOUNCE))
	var still := BulletClash2D.new()
	still.clash_mask = 0
	_shot(Vector2(60, 0), Vector2.ZERO, still)
	var behind := _shot(Vector2(120, 0), Vector2.ZERO, _clash(BulletClash2D.CLASH_DESTROY))
	step_factory(1)
	assert_true(_alive(behind))
	assert_eq(events.size(), 1)
	assert_almost_eq(_at(a).x, 49.5, 0.1)


func test_a_shot_fired_on_top_of_a_bullet_clashes(speed: float = use_parameters([100.0, 3000.0, 60000.0])) -> void:
	var orb := _shot(Vector2.ZERO, Vector2.ZERO, _clash(BulletClash2D.CLASH_DESTROY))
	var shot := _shot(Vector2(3, 0), Vector2(speed, 0), _clash(BulletClash2D.CLASH_DESTROY))
	step_factory(1)
	assert_false(_alive(orb))
	assert_false(_alive(shot))
	assert_eq(events.size(), 2)


## Bullets fired together start on each other: that is no clash.
func test_what_one_spawner_fires_at_once_does_not_clash_at_the_muzzle() -> void:
	var c := _clash(BulletClash2D.CLASH_DESTROY)
	c.with_same_volley = true
	var d := H.make_volley_data(1, 6000.0, 30.0)
	d.collision_shape = H.make_circle_shape(5.0)
	var sp := make_spawner(d, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 12)
	sp.helper_ring_radius = 0.5
	sp.clash = c
	sp.clash_enabled = true
	sp.shoot_once()
	sp.shoot_once()
	var before := factory.get_active_bullet_count()
	step_factory(3)
	# The two rings fly on top of each other, pair by pair: they do clash.
	assert_eq(before, 24)
	assert_eq(events.size(), 24, "only with its twin of the other ring")


func test_a_teleport_is_no_way() -> void:
	var c := _clash(BulletClash2D.CLASH_REPORT)
	var a := _shot(Vector2(-100, 0), Vector2.ZERO, c)
	_shot(Vector2.ZERO, Vector2.ZERO, c)
	step_factory(2)
	a.teleport_bullet(0, Vector2(100, 0))
	step_factory(2)
	assert_eq(events, [])


func test_a_beam_cuts_and_turns_back_fast_bullets(speed: float = use_parameters([600.0, 2000.0, 20000.0])) -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 400.0)
	d.width = 6.0
	var body := BulletClash2D.new()
	body.clash_layer = 2
	var laser: LaserVolley2D = factory.spawn_laser(d, [Transform2D(PI / 2.0, Vector2(0, -200))])
	laser.clash_join(body)
	step_factory(2)
	var cut := _clash(BulletClash2D.CLASH_DESTROY)
	cut.clash_mask = 2
	var turned := _clash(BulletClash2D.CLASH_BOUNCE)
	turned.clash_mask = 2
	var ticks := int(300.0 / (speed * TICK)) + 2
	for k in 10:
		var a := _shot(Vector2(-150 - k * 3.1, -20), Vector2(speed, 0), cut)
		var b := _shot(Vector2(-150 - k * 3.1, 20), Vector2(speed, 0), turned)
		step_factory(ticks)
		assert_false(_alive(a), "cut (%d)" % k)
		assert_lt(_at(b).x, 0.0, "turned back (%d)" % k)
		assert_almost_eq(b.get_bullet_direction(0).x, -1.0, 0.001)
		b.clear_bullet(0)


func test_a_shot_that_dies_at_a_beam_never_reaches_what_was_behind() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 400.0)
	var laser: LaserVolley2D = factory.spawn_laser(d, [Transform2D(PI / 2.0, Vector2(60, -200))])
	laser.clash_join(_clash(BulletClash2D.CLASH_REPORT))
	step_factory(2)
	var front := _shot(Vector2(30, 0), Vector2.ZERO, _clash(BulletClash2D.CLASH_DESTROY))
	var behind := _shot(Vector2(120, 0), Vector2.ZERO, _clash(BulletClash2D.CLASH_DESTROY))
	var shot := _shot(Vector2.ZERO, Vector2(12000, 0), _clash(BulletClash2D.CLASH_DESTROY, 2))
	step_factory(1)
	assert_false(_alive(front))
	assert_false(_alive(shot))
	assert_true(_alive(behind))


## A handler that takes the other one out spares what it would have met later.
func test_a_handler_may_take_a_fast_shot_out_of_its_flight() -> void:
	var shot := _shot(Vector2.ZERO, Vector2(12000, 0), _clash(BulletClash2D.CLASH_REPORT))
	var orbs := []
	for i in 4:
		orbs.append(_shot(Vector2(30 + i * 30, 0), Vector2.ZERO, _clash(BulletClash2D.CLASH_DESTROY)))
	factory.bullet_clashed.connect(func(v: BulletVolley2D, i: int, other: Object, _oi: int, _p: Vector2) -> void:
		if v == orbs[1] and other == shot:
			shot.clear_bullet(0)
		assert_true(v.is_bullet_status_enabled(i)))
	step_factory(1)
	assert_eq(orbs.map(_alive), [false, false, true, true])


func test_absurd_speeds_neither_hang_nor_break_the_pass() -> void:
	var c := _clash(BulletClash2D.CLASH_REPORT)
	var d := H.make_volley_data(2000, 100.0, 30.0)
	d.collision_shape = H.make_circle_shape(4.0)
	var spots := []
	for i in 2000:
		spots.append(Transform2D(i * 0.37, Vector2((i % 50) * 20.0, (i / 50) * 20.0)))
	d.transforms = spots
	factory.spawn_volley(d).clash_join(c)
	for speed: float in [1e5, 1e7, 1e12, 1e18]:
		for k in 5:
			_shot(Vector2(-50, k * 31.0), Vector2(speed, speed * 0.3 * k), c)
	var started := work_msec()
	step_factory(4)
	assert_lt(work_msec() - started, time_budget_ms(400))
	assert_gt(events.size(), 100, "they hit what they flew over")


# ---- Against two other ways of finding out.

## Every pair's first touch within a tick, worked out one by one: who clashes
## with whom, and (Destroy) who is used up first.
func _one_by_one(from: Array, to: Array, radii: Array, durability: Array) -> Dictionary:
	var meets := []
	for i in from.size():
		for j in range(i + 1, from.size()):
			var reach: float = radii[i] + radii[j]
			var d0: Vector2 = from[i] - from[j]
			var d1: Vector2 = to[i] - to[j]
			var t := -1.0
			if d0.length() < reach:
				t = 0.0
			else:
				# Where along the line the distance falls to `reach`: halving
				# between the start and the closest approach.
				var m := d1 - d0
				var near := clampf(-d0.dot(m) / maxf(m.length_squared(), 1e-9), 0.0, 1.0)
				if (d0 + m * near).length() < reach:
					var lo := 0.0
					var hi := near
					for k in 40:
						var mid := (lo + hi) * 0.5
						if (d0 + m * mid).length() < reach:
							hi = mid
						else:
							lo = mid
					t = hi
			if t >= 0.0:
				# Still touching at the end and not parting yet: it counts then.
				if d1.length() < reach and (t == 0.0 or (d1 - d0).dot(d1) <= 0.0):
					t = 1.0
				meets.append([t, i, j])
	meets.sort_custom(func(a: Array, b: Array) -> bool: return a[0] < b[0])
	var left := durability.duplicate()
	var over := []
	over.resize(from.size())
	over.fill(INF)
	var pairs := {}
	for m: Array in meets:
		if over[m[1]] < m[0] or over[m[2]] < m[0]:
			continue
		pairs[Vector2i(m[1], m[2])] = m[0]
		for side: int in [m[1], m[2]]:
			left[side] -= 1
			if left[side] <= 0:
				over[side] = minf(over[side], m[0])
	return {"pairs": pairs, "over": over}


## `CLASH_SEEDS=<n>` soaks, `CLASH_FROM` starts elsewhere.
func test_random_crowds_clash_like_pair_by_pair_math() -> void:
	var count := int(OS.get_environment("CLASH_SEEDS")) if OS.has_environment("CLASH_SEEDS") else 60
	var first := int(OS.get_environment("CLASH_FROM")) if OS.has_environment("CLASH_FROM") else 0
	var rng := RandomNumberGenerator.new()
	var wrong: Array[String] = []
	var met := 0
	for s in range(first, first + count):
		rng.seed = s
		var n := rng.randi_range(2, 40)
		var fast := pow(10.0, rng.randf_range(1.5, 5.5)) # px/s
		var spread := rng.randf_range(20.0, 800.0)
		var destroys := rng.randf() < 0.6
		var shots := []
		var radii := []
		var left := []
		for i in n:
			var speed := fast * rng.randf() if rng.randf() < 0.7 else rng.randf_range(0.0, 60.0)
			radii.append(rng.randf_range(1.0, 14.0))
			left.append(rng.randi_range(1, 3) if destroys else 1000)
			var c := _clash(BulletClash2D.CLASH_DESTROY, left[i])
			shots.append(_shot(Vector2(rng.randf_range(-spread, spread), rng.randf_range(-spread, spread)), Vector2.from_angle(rng.randf_range(-PI, PI)) * maxf(speed, 0.001), c, radii[i]))
		var from := shots.map(_at)
		events.clear()
		var to := range(n).map(func(i: int) -> Vector2: return from[i] + shots[i].get_bullet_velocity(0) * TICK)
		var expected := _one_by_one(from, to, radii, left)
		step_factory(1)
		var pairs := {}
		for e: Dictionary in events:
			var i := shots.find(e.volley)
			var j := shots.find(e.other)
			pairs[Vector2i(mini(i, j), maxi(i, j))] = pairs.get(Vector2i(mini(i, j), maxi(i, j)), 0) + 1
		met += pairs.size()
		var bad := []
		for p: Vector2i in expected.pairs:
			# One used up by another clash of the very same moment (they all touch
			# when the tick ends) has nothing more to say.
			var silent := int(expected.over[p.x] == expected.pairs[p]) + int(expected.over[p.y] == expected.pairs[p])
			if pairs.get(p, 0) < 2 - silent:
				bad.append("missed %s" % p)
		for p: Vector2i in pairs:
			if not expected.pairs.has(p):
				bad.append("never met %s" % p)
			elif pairs[p] > 2:
				bad.append("%s reported %d times" % [p, pairs[p]])
		for i in n:
			if _alive(shots[i]) != (expected.over[i] == INF):
				bad.append("%d %s" % [i, "lives" if _alive(shots[i]) else "is gone"])
		if not bad.is_empty():
			wrong.append("seed %d (%d bullets, %d px/s): %s" % [s, n, fast, ", ".join(bad.slice(0, 4))])
		factory.clear_active_bullets()
		step_factory(1)
	assert_eq("\n".join(wrong.slice(0, 12)), "")
	assert_gt(met, count, "they do meet")


## Two bullets that fly straight on meet at most once in their lives: every
## such pair reports exactly once per side, whatever the ticks cut its overlap
## into.
func test_over_a_whole_flight_every_pair_clashes_once() -> void:
	var count := int(OS.get_environment("CLASH_SEEDS")) if OS.has_environment("CLASH_SEEDS") else 60
	var first := int(OS.get_environment("CLASH_FROM")) if OS.has_environment("CLASH_FROM") else 0
	var rng := RandomNumberGenerator.new()
	var c := _clash(BulletClash2D.CLASH_REPORT)
	c.with_same_volley = true
	var wrong: Array[String] = []
	for s in range(first, first + count):
		rng.seed = s
		var n := rng.randi_range(2, 60)
		var fast := pow(10.0, rng.randf_range(1.5, 5.0))
		var spread := rng.randf_range(50.0, 1500.0)
		var radius := rng.randf_range(1.0, 14.0)
		var d := H.make_volley_data(n, 100.0, 30.0)
		d.collision_shape = H.make_circle_shape(radius)
		var spots := []
		var speeds: Array[BulletSpeedData2D] = []
		for i in n:
			spots.append(Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-spread, spread), rng.randf_range(-spread, spread))))
			var speed := BulletSpeedData2D.new()
			speed.speed = fast * rng.randf()
			speeds.append(speed)
		d.transforms = spots
		d.all_bullet_speed_data = speeds
		var v: BulletVolley2D = factory.spawn_volley(d)
		v.clash_join(c)
		events.clear()
		var ticks := rng.randi_range(2, 14)
		step_factory(ticks)
		var seen := {}
		for e: Dictionary in events:
			var p := Vector2i(mini(e.bullet, e.other_index), maxi(e.bullet, e.other_index))
			seen[p] = seen.get(p, 0) + 1
		var bad := []
		for i in n:
			for j in range(i + 1, n):
				var d0: Vector2 = spots[i].origin - spots[j].origin
				var m: Vector2 = (v.get_bullet_velocity(i) - v.get_bullet_velocity(j)) * TICK * ticks
				var near := (d0 + m * clampf(-d0.dot(m) / maxf(m.length_squared(), 1e-9), 0.0, 1.0)).length() - radius * 2.0
				if absf(near) < 0.05:
					continue # by a hair: float32 decides
				var expected := 2 if near < 0.0 else 0
				if d0.length() < radius * 2.0 + 0.05:
					var after_one := (d0 + m / ticks).length() - radius * 2.0
					if absf(after_one) < 0.05 or absf(d0.length() - radius * 2.0) < 0.05:
						continue
					if after_one > 0.0:
						expected = 0 # fired on each other in one volley and parted at once
				var got: int = seen.get(Vector2i(i, j), 0)
				if got != expected:
					bad.append("%d and %d: %d of %d" % [i, j, got, expected])
		if not bad.is_empty():
			wrong.append("seed %d (%d bullets, %d px/s): %s" % [s, n, fast, ", ".join(bad.slice(0, 4))])
		factory.clear_active_bullets()
		step_factory(1)
	assert_eq("\n".join(wrong.slice(0, 12)), "")
