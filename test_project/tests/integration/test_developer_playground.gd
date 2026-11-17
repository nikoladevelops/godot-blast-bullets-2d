extends BlastTest
## What a game developer pokes at while building a shooter, each checked by an
## invariant instead of a hand-picked example: many targets hit in the same
## frame, many spawners on one pool, volleys driven by hand (disable, enable,
## teleport, pool on/off, free at random), homing queues commanded every
## frame, settings edited every frame, time scale and hit-stop under physics
## interpolation, and homing + orbit + flock while targets die. After every
## step: books balanced (debug_assert_no_dangling), every bullet finite.

var rng := RandomNumberGenerator.new()


func before_each() -> void:
	await super()
	rng.seed = 4242


func _books(what: String) -> bool:
	var books: Dictionary = factory.debug_assert_no_dangling()
	assert_true(books["ok"], "%s: %s" % [what, books["error"]])
	return books["ok"]


func _all_finite(volleys: Array) -> bool:
	for v in volleys:
		if not is_instance_valid(v) or v.is_pooled():
			continue
		for i in v.get_amount_bullets():
			if not v.get_bullet_transform(i).is_finite():
				return false
	return true


## Three areas on top of each other and 50 bullets (5 volleys) inside all of
## them in the same frame: every (bullet, area) pair reports exactly once,
## also on the frames after (the overlap persists).
func test_many_targets_hit_many_bullets_in_one_frame_exactly_once_each() -> void:
	var areas := []
	for k in 3:
		areas.append(make_area(Vector2(40, 0), Vector2(200, 200)))
	await idle(2)
	var pairs := {}
	factory.area_entered.connect(func(area: Object, v: BulletVolley2D, i: int) -> void:
		var key := "%d:%d:%d" % [v.get_instance_id(), i, area.get_instance_id()]
		pairs[key] = int(pairs.get(key, 0)) + 1)
	for k in 5:
		var d := H.make_still_data(10)
		var t: Array = []
		for i in 10:
			t.append(Transform2D(0.0, Vector2(i * 8.0, k * 8.0 - 16.0)))
		d.transforms = t
		factory.spawn_volley(d)
	for i in 10:
		await physics(1)
	assert_eq(pairs.size(), 150, "every bullet met every area")
	var repeated := pairs.values().filter(func(n): return n != 1)
	assert_eq(repeated, [], "each pair exactly once")
	_books("after the hits")


## A bullet that dies at its second hit while three targets touch it in the
## same frame reports exactly two hits.
func test_a_bullet_dying_mid_frame_reports_no_hit_after_its_death() -> void:
	for k in 3:
		make_area(Vector2(0, 0), Vector2(100, 100))
	await idle(2)
	var hits := [0]
	factory.area_entered.connect(func(_a, _v, _i) -> void: hits[0] += 1)
	var d := H.make_still_data(1)
	d.bullet_max_collision_count = 2
	var v: BulletVolley2D = factory.spawn_volley(d)
	for i in 10:
		await physics(1)
	assert_eq(hits[0], 2, "two hits, then it is gone")
	assert_false(v.is_volley_active(), "destroyed by the second")
	_books("after the kill")


## Ten spawners share one pool through many shot cycles: once warm, the
## object count stays flat and every shot comes from the pool.
func test_ten_spawners_share_one_pool_and_stay_flat() -> void:
	var d := H.make_volley_data(16, 300.0, 0.25)
	var spawners := []
	for k in 10:
		var sp := make_spawner(d, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 16)
		sp.position = Vector2(k * 30.0, 0)
		spawners.append(sp)
	var counts := []
	for cycle in 8:
		for sp in spawners:
			assert_true(sp.shoot_once(), "cycle %d fires" % cycle)
		for i in 30:
			await idle(1)
		counts.append(Performance.get_monitor(Performance.OBJECT_COUNT))
	assert_eq(factory.get_active_bullet_count(), 0, "every bullet expired")
	assert_eq(counts[7], counts[3], "flat once warm: %s" % [counts])
	assert_eq(factory.debug_get_bullets_pool_amount(), 10, "ten volleys parked in the pool, reused every cycle")
	_books("after the cycles")


## Volleys driven by hand at random for 400 frames: disable / enable bullets,
## teleport them, toggle auto pooling, queue_free or free whole volleys,
## spawn new ones, reuse pooled volleys through enable_volley.
func test_driving_volleys_by_hand_at_random_keeps_the_books() -> void:
	var data := H.make_volley_data(8, 120.0, 4.0)
	var volleys := []
	for k in 4:
		volleys.append(factory.spawn_volley(data))
	for frame in 400:
		volleys = volleys.filter(func(v): return is_instance_valid(v) and not v.is_queued_for_deletion())
		var live := volleys.filter(func(v): return not v.is_pooled())
		match rng.randi() % 9:
			0:
				volleys.append(factory.spawn_volley(data))
			1:
				if not live.is_empty():
					var v: BulletVolley2D = live[rng.randi() % live.size()]
					v.disable_bullet(rng.randi() % 8, rng.randf() < 0.5, rng.randf() < 0.5)
			2:
				if not live.is_empty():
					var v: BulletVolley2D = live[rng.randi() % live.size()]
					if v.is_volley_active() or v.is_parked():
						v.enable_bullet(rng.randi() % 8)
			3:
				if not live.is_empty():
					var v: BulletVolley2D = live[rng.randi() % live.size()]
					if v.is_volley_active():
						v.set_bullet_transform(rng.randi() % 8, Transform2D(rng.randf() * TAU, Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))))
			4:
				if not live.is_empty():
					var v: BulletVolley2D = live[rng.randi() % live.size()]
					v.set_is_auto_pooling_enabled(not v.get_is_auto_pooling_enabled())
			5:
				if not volleys.is_empty() and rng.randf() < 0.3:
					var v: BulletVolley2D = volleys[rng.randi() % volleys.size()]
					if rng.randf() < 0.5:
						v.queue_free()
					else:
						v.free()
			6:
				var pooled := volleys.filter(func(v): return v.is_pooled())
				if not pooled.is_empty():
					assert_true((pooled[0] as BulletVolley2D).enable_volley(data), "a pooled volley reused by hand")
			7:
				factory.clear_bullets_in_circle(Vector2(rng.randf_range(-200, 200), 0), rng.randf_range(0, 150))
			8:
				if rng.randf() < 0.1:
					factory.free_bullets_pool()
		await idle(1)
		if not _books("frame %d" % frame):
			return
		if not _all_finite(volleys):
			assert_true(false, "a bullet left the finite world at frame %d" % frame)
			return
	for err in get_errors():
		# Documented refusals of a stale handle (a volley pooled since it was picked).
		if err.contains_text("is pooled") or err.contains_text("stale"):
			err.handled = true


## Homing queues commanded every frame: hundreds of targets per bullet,
## pushes and pops at both ends, positions and nodes, targets freed, shared
## replaces and clears, pops inside the reached handler.
func test_homing_queues_under_command_stay_consistent() -> void:
	var targets := []
	for k in 40:
		var n := Node2D.new()
		n.position = Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))
		add(n)
		targets.append(n)
	var d := H.make_volley_data(12, 160.0, 30.0)
	d.homing_distance_before_reached = 10.0
	var v: BulletVolley2D = factory.spawn_volley(d)
	for i in 12:
		for k in 200:
			v.bullet_homing_push_back_homing_target(i, targets[k % targets.size()])
	v.bullet_homing_target_reached.connect(func(_v, i: int, _t, _p) -> void:
		if v.bullet_homing_check_targets_amount(i) > 0:
			v.bullet_homing_pop_front_target(i))
	for frame in 300:
		targets = targets.filter(func(t): return is_instance_valid(t))
		var i := rng.randi() % 12
		match rng.randi() % 8:
			0:
				if not targets.is_empty():
					targets[rng.randi() % targets.size()].free()
			1:
				v.bullet_homing_push_front_global_position_target(i, Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)))
			2:
				if v.bullet_homing_check_targets_amount(i) > 0:
					v.bullet_homing_pop_back_target(i)
			3:
				v.shared_homing_deque_replace_homing_targets_with_new_target(Vector2(rng.randf_range(-300, 300), 0))
			4:
				v.bullet_clear_homing_targets(i)
			5:
				if not targets.is_empty():
					v.bullet_homing_push_back_homing_target(i, targets[rng.randi() % targets.size()])
			6:
				v.shared_homing_deque_clear_homing_targets()
			7:
				var n := Node2D.new()
				n.position = Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))
				add(n)
				targets.append(n)
		await idle(1)
		if not _books("frame %d" % frame) or not _all_finite([v]):
			assert_true(_all_finite([v]), "finite at frame %d" % frame)
			return


## A spawner's settings, its shared spawn data and the time scales edited
## every frame while it fires, with physics interpolation on.
func test_editing_everything_every_frame_while_firing() -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	var data := H.make_volley_data(12, 150.0, 1.0)
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 12)
	sp.shoot_interval_sec = 0.05
	sp.set_shooting_enabled(true)
	var choices := [
		{"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_FAN, "helper_bullets_amount": 7},
		{"pattern_source": BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL, "helper_bullets_amount": 20},
		{"spin_enabled": true, "spin_speed_deg_per_sec": 300.0},
		{"burst_enabled": true, "burst_count": 3},
		{"helper_ring_radius": 60.0, "shoot_interval_sec": 0.02},
		{"time_scale": 0.0},
		{"time_scale": 3.0},
	]
	var speed: BulletSpeedData2D = data.all_bullet_speed_data[0]
	for frame in 240:
		sp.apply_settings(choices[rng.randi() % choices.size()], rng.randf() < 0.5)
		speed.speed = rng.randf_range(0.0, 400.0)
		factory.time_scale = [0.0, 0.25, 1.0, 2.0][rng.randi() % 4]
		if rng.randf() < 0.05:
			factory.hit_stop(rng.randf_range(0.0, 0.2), rng.randf_range(0.0, 0.5))
		await physics(1)
		if not _all_finite(sp.get_live_volleys()):
			assert_true(false, "finite at frame %d" % frame)
			return
	sp.set_shooting_enabled(false)
	expect_no_errors()
	_books("after the edits")


## Under physics interpolation every tick moves a bullet by exactly
## speed x dt x time scale, whatever the time scale did the frame before
## (hit-stops included), and a hit-stop restores the scale it found.
func test_time_scale_moves_bullets_exactly_under_interpolation() -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	var d := H.make_volley_data(1, 120.0, 30.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	await idle(1)
	var problems := []
	for tick in 120:
		var scale: float = [0.0, 0.25, 1.0, 2.0, 0.5][rng.randi() % 5]
		factory.time_scale = scale
		if tick % 37 == 0:
			factory.hit_stop(0.05, 0.1)
		var effective: float = factory.time_scale
		var before := v.get_bullet_transform(0).origin
		await idle(1)
		var moved := v.get_bullet_transform(0).origin.x - before.x
		if absf(moved - 120.0 / 60.0 * effective) > 0.01:
			problems.append("tick %d scale %s: moved %s" % [tick, effective, moved])
	assert_eq("\n".join(problems), "", "every tick moves by speed x dt x scale")


## Homing + orbit + flock on a group whose members die and come back.
func test_orbit_flock_and_homing_while_targets_die() -> void:
	var data := H.make_volley_data(10, 180.0, 6.0)
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 10)
	sp.set_homing_enabled(true)
	sp.homing_node_group = &"pg_targets"
	sp.homing_retarget_interval_sec = 0.1
	sp.orbiting_enabled = true
	sp.orbiting_radius = 40.0
	sp.flock_enabled = true
	sp.homing_warn_when_no_target = false
	sp.shoot_interval_sec = 0.2
	sp.set_shooting_enabled(true)
	var targets := []
	for frame in 600:
		targets = targets.filter(func(t): return is_instance_valid(t))
		if targets.size() < 4 or rng.randf() < 0.03:
			var n := Node2D.new()
			n.position = Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))
			n.add_to_group(&"pg_targets")
			add(n)
			targets.append(n)
		if not targets.is_empty() and rng.randf() < 0.04:
			targets[rng.randi() % targets.size()].queue_free()
		await physics(1)
		if frame % 30 == 0 and (not _books("frame %d" % frame) or not _all_finite(sp.get_live_volleys())):
			assert_true(_all_finite(sp.get_live_volleys()), "finite at frame %d" % frame)
			return
	sp.set_shooting_enabled(false)
