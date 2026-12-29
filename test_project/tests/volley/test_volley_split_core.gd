extends BlastTest
## Splitting, one generation (BulletSplitStage2D on a factory volley armed
## with split_set_data): every trigger splits exactly once and only with its
## switch on (hit after the handler's veto, lifetime after an extension's
## veto, the volley timer, despawn, clear, manual); a parent becomes exactly
## `count` children in ONE new volley at the pose it died at, spawned in the
## same sweep; directions (Fan, Ring, Random In Spread, relative or world,
## jitter), speed modes and ramps, offset and scale; the next tick moves each
## child by its reported velocity; seeded splits repeat; chance 0 never
## splits; bullet_split reports position, cause, children and depth; the
## On Split effect and sound fire at the parent and fire_death_effects
## silences the parent's own death effects.

const DT := 1.0 / 60.0

var splits: Array = [] # [position, cause, children, depth] per bullet_split


func before_each() -> void:
	await super()
	splits.clear()
	factory.bullet_split.connect(func(pos, cause, children, depth): splits.append([pos, cause, children, depth]))


func _stage(count := 3) -> BulletSplitStage2D:
	var s := BulletSplitStage2D.new()
	s.count = count
	return s


func _chain(stages: Array) -> BulletSplitData2D:
	var d := BulletSplitData2D.new()
	d.stages = stages
	return d


## A factory volley of n bullets at (24 i, 0) flying +X, armed with `stages`.
func _armed(stages: Array, n := 1, speed := 100.0, lifetime := 0.1) -> BulletVolley2D:
	var data := H.make_volley_data(n, speed, lifetime)
	var v := factory.spawn_volley(data)
	assert_true(v.split_set_data(_chain(stages), data), "armed")
	return v


## Steps until the first split is reported (at most `ticks`).
func _step_until_split(ticks := 30) -> void:
	for i in ticks:
		factory.debug_advance_time(DT)
		if not splits.is_empty():
			return


func _angles(v: BulletVolley2D) -> Array:
	var out: Array = []
	for i in v.get_amount_bullets():
		out.append(snappedf(rad_to_deg(v.get_bullet_direction(i).angle()), 0.01))
	return out


func test_lifetime_over_splits_each_bullet_into_one_volley_of_count_children() -> void:
	var v := _armed([_stage(3)], 2, 0.0)
	var poses := origins(v)
	_step_until_split()
	assert_eq(splits.size(), 2, "one bullet_split per parent")
	for k in splits.size():
		var children: BulletVolley2D = splits[k][2]
		assert_eq(children.get_amount_bullets(), 3, "exactly count children")
		assert_eq(splits[k][1], BulletVolley2D.SPLIT_CAUSE_LIFETIME_OVER, "cause")
		assert_eq(splits[k][3], 1, "first generation")
		assert_eq(splits[k][0], poses[k], "reported where the parent died")
		for c in 3:
			assert_eq(children.get_bullet_transform(c).origin, poses[k], "child %d spawned at the parent's pose" % c)
		assert_ne(children, v, "a new volley")
		assert_eq(children.split_get_depth(), 1, "children know their generation")
	assert_eq(factory.get_pending_split_count(), 0, "nothing left queued")


func test_children_spawn_in_the_sweep_the_parent_died_and_tick_from_the_next() -> void:
	var v := _armed([_stage(2)], 1, 100.0, 0.05)
	factory.debug_advance_time(0.03)
	assert_true(splits.is_empty(), "alive")
	factory.debug_advance_time(0.03) # expires in this sweep
	assert_eq(splits.size(), 1, "split in the same sweep")
	var children: BulletVolley2D = splits[0][2]
	var at: Vector2 = children.get_bullet_transform(0).origin
	assert_eq(at, splits[0][0], "not moved yet")
	factory.debug_advance_time(0.1)
	assert_almost_eq(children.get_bullet_transform(0).origin.distance_to(at), 10.0, 0.01, "first move on the next sweep: 100 px/s x 0.1 s")
	assert_false(v.is_bullet_status_enabled(0), "the parent is gone")


func test_fan_spreads_around_the_parent_heading() -> void:
	var s := _stage(3)
	s.spread_degrees = 90.0
	var v := _armed([s])
	v.set_bullet_direction(0, Vector2.DOWN)
	_step_until_split()
	assert_eq(_angles(splits[0][2]), [45.0, 90.0, 135.0], "fan centered on the parent's heading (down)")


func test_world_relative_ring_ignores_the_parent_heading() -> void:
	var s := _stage(4)
	s.direction_mode = BulletSplitStage2D.DIRECTION_RING
	s.relative_to_parent_heading = false
	s.angle_offset_degrees = 45.0
	var v := _armed([s])
	v.set_bullet_direction(0, Vector2.DOWN)
	_step_until_split()
	assert_eq(_angles(splits[0][2]), [45.0, 135.0, -135.0, -45.0], "ring from the world offset")


func test_random_in_spread_stays_inside_the_spread_and_jitter_is_bounded() -> void:
	var s := _stage(32)
	s.direction_mode = BulletSplitStage2D.DIRECTION_RANDOM_IN_SPREAD
	s.spread_degrees = 40.0
	s.angle_jitter_degrees = 5.0
	s.seed = 7
	_armed([s])
	_step_until_split()
	var bad: Array = []
	for a in _angles(splits[0][2]):
		if absf(a) > 25.0 + 0.01:
			bad.append(a)
	assert_eq(bad, [], "every child within +-(spread/2 + jitter) of the heading")


## The same seed and the same events (a fresh world each run) split the
## same way; another seed differs; a second life of the parent volley (the
## pool reuses it: another life id salts the rolls) differs too.
func test_seeded_splits_repeat_and_other_seeds_differ() -> void:
	var runs: Array = []
	var lives: Array = []
	for seed_value in [11, 11, 12, 11]:
		splits.clear()
		if runs.size() < 3:
			await _fresh_factory()
		var s := _stage(6)
		s.direction_mode = BulletSplitStage2D.DIRECTION_RANDOM_IN_SPREAD
		s.speed_distribution = BulletSplitStage2D.SPEED_RANDOM
		s.speed_multiplier_min = 0.5
		s.speed_multiplier_max = 2.0
		s.seed = seed_value
		lives.append(_armed([s]).get_life_id())
		_step_until_split()
		var children: BulletVolley2D = splits[0][2]
		var speeds: Array = []
		for i in children.get_amount_bullets():
			speeds.append(snappedf(children.get_bullet_speed_data(i).speed, 0.001))
		runs.append([_angles(children), speeds])
	assert_eq(runs[0], runs[1], "same seed, same events: same split")
	assert_ne(runs[0], runs[2], "another seed, another split")
	assert_eq(lives, [1, 1, 1, 2], "the last run reuses the pooled parent volley (its second life)")
	assert_ne(runs[0], runs[3], "the next life of the same seed splits another way")


## A fresh factory (the old one is freed): a run with no pool history.
func _fresh_factory() -> void:
	if is_instance_valid(factory):
		factory.free()
	factory = BulletFactory2D.new()
	add_child_autofree(factory)
	await idle(1)
	factory.bullet_split.connect(func(pos, cause, children, depth): splits.append([pos, cause, children, depth]))


func test_speed_modes_and_ramp() -> void:
	var multiply := _stage(3)
	multiply.speed_multiplier_min = 1.0
	multiply.speed_multiplier_max = 2.0
	_armed([multiply], 1, 100.0)
	_step_until_split()
	var c: BulletVolley2D = splits[0][2]
	assert_eq([c.get_bullet_speed_data(0).speed, c.get_bullet_speed_data(1).speed, c.get_bullet_speed_data(2).speed], [100.0, 150.0, 200.0], "parent speed ramped x1..x2")
	assert_eq(c.get_bullet_speed_data(2).max_speed, 6000.0, "top speed scaled with it")
	splits.clear()
	var fixed := _stage(1)
	fixed.speed_mode = BulletSplitStage2D.SPEED_FIXED
	fixed.fixed_speed = 40.0
	_armed([fixed], 1, 100.0)
	_step_until_split()
	assert_eq((splits[0][2] as BulletVolley2D).get_bullet_speed_data(0).speed, 40.0, "fixed speed")
	splits.clear()
	var from_data := _stage(1)
	from_data.speed_mode = BulletSplitStage2D.SPEED_FROM_SPAWN_DATA
	from_data.speed_multiplier_min = 0.5
	from_data.speed_multiplier_max = 0.5
	from_data.child_data = H.make_volley_data(1, 30.0, 5.0)
	_armed([from_data], 1, 100.0)
	_step_until_split()
	assert_eq((splits[0][2] as BulletVolley2D).get_bullet_speed_data(0).speed, 15.0, "the child data's speed x0.5")


func test_every_child_moves_by_its_reported_velocity() -> void:
	var s := _stage(5)
	s.direction_mode = BulletSplitStage2D.DIRECTION_RING
	s.speed_multiplier_min = 0.5
	s.speed_multiplier_max = 3.0
	_armed([s], 1, 120.0)
	_step_until_split()
	var c: BulletVolley2D = splits[0][2]
	var before := origins(c)
	var velocities: Array = []
	for i in c.get_amount_bullets():
		velocities.append(c.get_bullet_velocity(i))
	factory.debug_advance_time(DT)
	var bad: Array = []
	for i in c.get_amount_bullets():
		var moved: Vector2 = c.get_bullet_transform(i).origin - before[i]
		if moved.distance_to(velocities[i] * DT) > 0.01:
			bad.append("%d: moved %s, velocity %s" % [i, moved, velocities[i]])
	assert_eq(bad, [], "position += velocity x dt for every child")
	assert_eq(broken_bullets(c), [], "finite poses, unit headings")


func test_offset_and_scale_shape_the_children() -> void:
	var s := _stage(4)
	s.direction_mode = BulletSplitStage2D.DIRECTION_RING
	s.spawn_offset_px = 10.0
	s.scale_multiplier = 0.5
	var v := _armed([s], 1, 0.0)
	var at: Vector2 = v.get_bullet_transform(0).origin
	_step_until_split()
	var c: BulletVolley2D = splits[0][2]
	for i in 4:
		var t: Transform2D = c.get_bullet_transform(i)
		assert_almost_eq(t.origin.distance_to(at), 10.0, 0.001, "child %d sits 10 px out" % i)
		assert_almost_eq(t.get_scale().x, 0.5, 0.001, "child %d at half size" % i)
	assert_gt(min_pair_distance(origins(c)), 0.5, "no two children stacked")


func test_chance_zero_never_splits_and_manual_ignores_it() -> void:
	var s := _stage(2)
	s.chance = 0.0
	var v := _armed([s], 2, 0.0, 5.0)
	assert_true(v.split_bullet(0), "a manual split ignores the odds")
	v.set_life_time_left(0.01)
	_step_until_split(3)
	for i in 3:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "only the manual split; expiry with chance 0 never splits")
	assert_eq(splits[0][1], BulletVolley2D.SPLIT_CAUSE_MANUAL, "manual cause")


func test_extending_the_lifetime_in_the_handler_vetoes_the_split() -> void:
	var data := H.make_volley_data(1, 0.0, 0.05)
	data.is_life_time_over_signal_enabled = true
	var v := factory.spawn_volley(data)
	v.split_set_data(_chain([_stage(2)]), data)
	factory.life_time_over.connect(func(volley, _idx): volley.set_life_time_left(5.0), CONNECT_ONE_SHOT)
	for i in 6:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 0, "no expiry, no split")
	assert_true(v.is_bullet_status_enabled(0), "alive")


func test_timer_splits_the_whole_volley_once() -> void:
	var s := _stage(2)
	s.split_on_lifetime_over = false
	s.split_after_sec = 0.1
	var v := _armed([s], 3, 50.0, 5.0)
	for i in 5:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 0, "before the timer")
	for i in 3:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 3, "every live bullet split at 0.1 s")
	for e in splits:
		assert_eq(e[1], BulletVolley2D.SPLIT_CAUSE_TIMER, "timer cause")
	assert_eq(int(v.debug_get_volley_info()["active_bullets"]), 0, "the parents left")
	for i in 20:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 3, "children of a one-stage chain never split again")



## The timer splits the bullets the stage lets split; a bullet that lost its
## roll (chance) keeps flying instead of vanishing without a split.
func test_timer_keeps_the_bullets_that_did_not_split() -> void:
	var s := _stage(2)
	s.split_on_lifetime_over = false
	s.split_after_sec = 0.05
	s.chance = 0.5
	s.seed = 7
	var v := _armed([s], 8, 50.0, 5.0)
	for i in 6:
		factory.debug_advance_time(DT)
	var split_count := splits.size()
	assert_between(split_count, 1, 7, "the seeded roll splits some and keeps some")
	assert_eq(int(v.debug_get_volley_info()["active_bullets"]), 8 - split_count, "every bullet that did not split still flies")
	for e in splits:
		assert_eq(e[1], BulletVolley2D.SPLIT_CAUSE_TIMER, "timer cause")


## A timer blocked by a full split queue is not spent: the queue drains in
## the same sweep (the flush runs after the volleys), the next tick retries
## and the split still happens — once, with the timer cause.
func test_a_timer_blocked_by_a_full_queue_retries_once_it_drains() -> void:
	factory.split_max_pending = 1 # smallest cap: one earlier request fills it
	var filler_stage := _stage(2)
	filler_stage.split_on_lifetime_over = false
	filler_stage.split_after_sec = 0.05
	var filler := _armed([filler_stage], 1, 0.0, 5.0) # ticks first: its request fills the queue
	var target_stage := _stage(2)
	target_stage.split_on_lifetime_over = false
	target_stage.split_after_sec = 0.05
	var target := _armed([target_stage], 1, 0.0, 5.0)
	for i in 6:
		factory.debug_advance_time(DT)
		if not splits.is_empty():
			break
	assert_eq(splits.size(), 1, "only the first timer recorded a split: the queue was full")
	assert_eq(splits[0][1], BulletVolley2D.SPLIT_CAUSE_TIMER, "timer cause")
	expect_warning_sequence(["BulletFactory2D: split_max_pending (1) reached, new splits are dropped until the queue drains (raise it, or 0 = no cap)."])
	assert_eq(int(factory.debug_get_split_stats()["pending"]), 0, "the flush drained the one request")
	assert_eq(int(factory.debug_get_split_stats()["dropped_total"]), 1, "the blocked split counted, never silently lost")
	assert_true(target.is_bullet_status_enabled(0), "the blocked parent is still alive")
	assert_false(filler.is_bullet_status_enabled(0), "the first parent left with its split")
	for i in 2:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 2, "the blocked timer retried once the queue drained")
	if splits.size() != 2:
		return # a build that spends the timer reports the assert above alone
	assert_eq(splits[1][1], BulletVolley2D.SPLIT_CAUSE_TIMER, "timer cause")
	assert_false(target.is_bullet_status_enabled(0), "the parent left with its split")


## A volley that found no split timer skips the lookup until a split rule
## changes: turning the timer on in flight still splits on time.
func test_a_timer_switched_on_in_flight_splits() -> void:
	var s := _stage(2)
	s.split_on_lifetime_over = false
	var v := _armed([s], 3, 50.0, 5.0) # 3 parents: their 2-child volleys never reuse v
	for i in 3:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 0, "no timer, no split")
	s.split_after_sec = 0.1 # the volley clock is already at 0.05
	for i in 5:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 3, "the new timer split every parent at 0.1 s")
	assert_eq(int(v.debug_get_volley_info()["active_bullets"]), 0, "the parents left")

func test_clear_and_despawn_split_only_when_switched_on() -> void:
	var s := _stage(2)
	var v := _armed([s], 2, 0.0, 5.0)
	v.clear_all_bullets()
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 0, "clears never split by default")
	s.split_on_clear = true
	var w := _armed([s], 2, 0.0, 5.0)
	w.clear_bullet(1)
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "split_on_clear: the cleared bullet split")
	assert_eq(splits[0][1], BulletVolley2D.SPLIT_CAUSE_CLEAR, "clear cause")
	splits.clear()
	factory.despawn_bounds_rect = Rect2(-50, -50, 100, 100)
	factory.despawn_bounds_enabled = true
	var d := _stage(2)
	d.split_on_lifetime_over = false
	var leaving := _armed([d], 1, 3000.0, 5.0)
	for i in 3:
		factory.debug_advance_time(DT)
	assert_false(leaving.is_bullet_status_enabled(0), "culled")
	assert_eq(splits.size(), 0, "despawn never splits by default")
	d.split_on_despawn = true
	_armed([d], 1, 3000.0, 5.0)
	for i in 3:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "split_on_despawn")
	assert_eq(splits[0][1], BulletVolley2D.SPLIT_CAUSE_DESPAWN, "despawn cause")


func test_pickup_conversion_reset_and_free_never_split() -> void:
	var s := _stage(2)
	s.split_on_clear = true
	_armed([s], 2, 0.0, 5.0)
	var pickup := BulletPickupData2D.new()
	pickup.fire_clear_effects = true
	factory.convert_all_bullets_to_pickups(pickup, Vector2.ZERO)
	_armed([s], 2, 0.0, 0.01)
	factory.debug_advance_time(DT) # expires: two splits queued, then spawned
	splits.clear()
	_armed([s], 2, 0.0, 5.0).clear_all_bullets() # queued for the next sweep
	assert_eq(factory.get_pending_split_count(), 2, "queued")
	factory.free_active_bullets()
	assert_eq(factory.get_pending_split_count(), 0, "free_active_bullets drops queued splits")
	_armed([s], 1, 0.0, 5.0).clear_all_bullets()
	factory.reset()
	assert_eq(factory.get_pending_split_count(), 0, "reset drops them too")
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 0, "converted, freed and reset bullets never split")


func test_split_effects_and_death_effect_silencing() -> void:
	factory.debug_set_effect_log_enabled(true)
	var s := _stage(2)
	var data := H.make_volley_data(1, 0.0, 0.03)
	data.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_ON_SPLIT), H.make_effect_layer(EffectLayerData2D.EFFECT_ON_LIFETIME_OVER)]
	var v := factory.spawn_volley(data)
	v.split_set_data(_chain([s]), H.make_volley_data(1, 0.0, 5.0))
	_step_until_split()
	var kinds: Array = factory.debug_get_effect_log().map(func(e): return int(e["trigger"]))
	assert_eq(kinds, [EffectLayerData2D.EFFECT_ON_SPLIT, EffectLayerData2D.EFFECT_ON_LIFETIME_OVER], "On Split, then the parent's own death effect")
	factory.debug_clear_effect_log()
	s.fire_death_effects = false
	var w := factory.spawn_volley(data)
	w.split_set_data(_chain([s]), H.make_volley_data(1, 0.0, 5.0))
	splits.clear()
	_step_until_split()
	kinds = factory.debug_get_effect_log().map(func(e): return int(e["trigger"]))
	assert_eq(kinds, [EffectLayerData2D.EFFECT_ON_SPLIT], "fire_death_effects off: only On Split")


func test_split_set_data_and_manual_api_contract() -> void:
	var v := quick_volley(3, 0.0, 5.0)
	assert_true(v.has_method("split_set_data"), "bound")
	assert_false(v.split_set_data(null))
	expect_error_sequence(["split_set_data: split must be a BulletSplitData2D (split_clear() stops splitting), nothing changed."])
	assert_false(v.split_set_data(_chain([_stage()])))
	expect_error_sequence(["split_set_data: this volley has no spawn data to copy (pass child_spawn_data), nothing changed."])
	assert_false(v.split_bullet(0), "not armed: nothing splits")
	assert_true(v.is_bullet_status_enabled(0), "and the bullet stays")
	assert_true(v.split_set_data(_chain([_stage(2)]), H.make_volley_data(1, 0.0, 5.0)))
	assert_eq(v.split_get_depth(), 0, "generation 0")
	assert_not_null(v.split_get_data(), "armed")
	assert_false(v.split_bullet(9))
	expect_errors_containing("split_bullet", 1, "OOB index")
	assert_eq(v.all_bullets_split(2, 0), 0, "inverted range")
	expect_errors_containing("Invalid index range in all_bullets_split", 1, "range contract")
	assert_eq(v.all_bullets_split(), 3, "every live bullet split")
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 3, "three parents reported")
	var w := quick_volley(1, 0.0, 5.0)
	w.split_set_data(_chain([_stage(2)]), H.make_volley_data(1, 0.0, 5.0))
	w.split_clear()
	assert_null(w.split_get_data(), "cleared")
	assert_false(w.split_bullet(0), "cleared volleys never split")


func test_hit_split_after_the_handler_and_a_heal_vetoes_it() -> void:
	make_wall(Vector2(200, 0))
	await physics()
	var data := H.make_volley_data(2, 300.0, 8.0)
	data.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(0, 60))]
	data.monitorable = true
	data.set_collision_mask_from_array([3])
	data.collision_shape = H.make_circle_shape(6.0)
	data.bullet_max_collision_count = 1
	var s := _stage(3)
	s.direction_mode = BulletSplitStage2D.DIRECTION_RING
	var v := factory.spawn_volley(data)
	var child_data := H.make_volley_data(1, 0.0, 5.0)
	child_data.set_collision_mask_from_array([]) # children never hit the wall again
	v.split_set_data(_chain([s]), child_data)
	# Bullet 1 is healed in the handler: it survives and never splits.
	factory.body_entered.connect(func(_body, volley, idx):
		if idx == 1:
			volley.set_bullet_collision_count(1, 0))
	for i in 60:
		await physics()
		if not v.is_bullet_status_enabled(0) and splits.size() > 0:
			break
	assert_eq(splits.size(), 1, "only the killed bullet split")
	assert_eq(splits[0][1], BulletVolley2D.SPLIT_CAUSE_HIT, "hit cause")
	assert_almost_eq((splits[0][0] as Vector2).y, 0.0, 0.001, "bullet 0 split")
	assert_gt((splits[0][0] as Vector2).x, 150.0, "at the impact pose near the wall")
	assert_eq((splits[0][2] as BulletVolley2D).get_amount_bullets(), 3, "three children")


func test_a_manual_split_that_cannot_split_keeps_the_bullet() -> void:
	factory.debug_set_effect_log_enabled(true)
	var data := H.make_volley_data(2, 0.0, 5.0)
	data.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_ON_CLEAR)]
	var v := factory.spawn_volley(data)
	var chain := _chain([_stage(2)])
	v.split_set_data(chain, data)
	chain.stages = [] # no stage for generation 0 any more
	assert_false(v.split_bullet(0), "nothing to split by")
	assert_eq(v.all_bullets_split(), 0, "nor for the range")
	assert_true(v.is_bullet_status_enabled(0) and v.is_bullet_status_enabled(1), "the bullets stay")
	assert_eq(factory.debug_get_effect_log().size(), 0, "no On Clear for a bullet that never left")
	var pickup := factory.convert_all_bullets_to_pickups(BulletPickupData2D.new(), Vector2.ZERO)
	var coin: BulletVolley2D = pickup[0]
	assert_false(coin.split_set_data(_chain([_stage()]), data), "pickups never split")
	expect_error_sequence(["split_set_data: pickups never split, nothing changed."])


## inherit_parent_velocity hands the parent volley's inherited momentum to the
## children; off, the children start from their own speed alone.
func test_children_inherit_the_parent_momentum_only_when_asked() -> void:
	for inherit in [true, false]:
		splits.clear()
		var s := _stage(2)
		s.speed_mode = BulletSplitStage2D.SPEED_FIXED
		s.fixed_speed = 0.0
		s.inherit_parent_velocity = inherit
		var data := H.make_volley_data(1, 0.0, 5.0)
		var v := factory.spawn_volley(data, Vector2(40, -30))
		v.split_set_data(_chain([s]), H.make_volley_data(1, 0.0, 5.0))
		v.split_bullet(0)
		factory.debug_advance_time(DT)
		assert_eq(splits.size(), 1, "split")
		var children: BulletVolley2D = splits[0][2]
		var want := Vector2(40, -30) if inherit else Vector2.ZERO
		for i in children.get_amount_bullets():
			assert_almost_eq(children.get_bullet_velocity(i).distance_to(want), 0.0, 0.001, "inherit %s: child %d velocity" % [inherit, i])


## Splits recorded before a hit-stop (processing off) or a frozen bullet
## world (time_scale 0) are never lost or doubled: each spawns exactly once,
## and the books stay balanced throughout.
func test_queued_splits_survive_a_pause_and_a_frozen_world() -> void:
	for freeze in ["pause", "time_scale"]:
		splits.clear()
		var v := _armed([_stage(2)], 3, 0.0, 5.0)
		v.all_bullets_split()
		if freeze == "pause":
			factory.set_is_factory_processing_bullets(false)
		else:
			factory.time_scale = 0.0
		for i in 3:
			factory.debug_advance_time(DT)
			assert_true(factory.debug_assert_no_dangling()["ok"], "%s: balanced books while frozen" % freeze)
		var while_frozen := splits.size()
		factory.set_is_factory_processing_bullets(true)
		factory.time_scale = 1.0
		for i in 3:
			factory.debug_advance_time(DT)
		assert_lte(while_frozen, 3, "%s: never more than the three splits" % freeze)
		assert_eq(splits.size(), 3, "%s: each queued split spawned exactly once" % freeze)
		assert_eq(factory.get_pending_split_count(), 0, "%s: nothing left waiting" % freeze)


## Huge (but valid) stage values never put a non-finite child on the physics
## server: an overflowing pose falls back to the parent's, an overflowing
## speed keeps the spawn data's.
func test_huge_stage_values_keep_children_finite() -> void:
	var s := _stage(4)
	s.spawn_offset_px = 1e30
	s.scale_multiplier = 1e30
	s.speed_mode = BulletSplitStage2D.SPEED_FIXED
	s.fixed_speed = 1e30
	var v := _armed([s], 1, 50.0, 5.0)
	v.split_bullet(0)
	for i in 3:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "split")
	var children: BulletVolley2D = splits[0][2]
	assert_eq(broken_bullets(children), [], "finite, sane children")
	expect_no_errors("no engine error for the overflowing settings")


## The other end: a tiny (but valid, > 0) scale the spawn would refuse as
## singular never loses the split. The parent used to leave and no child
## came (one spawn error each); the children fall back to the parent's pose.
func test_a_tiny_stage_scale_never_loses_the_split() -> void:
	var s := _stage(2)
	s.scale_multiplier = 0.00001
	var v := _armed([s], 1, 50.0, 5.0)
	v.split_bullet(0)
	for i in 3:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "split")
	var children: BulletVolley2D = splits[0][2]
	assert_eq(children.get_amount_bullets(), 2, "every child spawned")
	assert_eq(broken_bullets(children), [], "sane children")
	expect_no_errors("the spawn refused nothing")


## A parent's own per-bullet curves and wobble (its entries, or per-bullet
## writes) reach every child that copies the parent's data.
func test_children_carry_the_parent_bullet_curves_and_wobble() -> void:
	var data := H.make_volley_data(2, 60.0, 5.0)
	var v := factory.spawn_volley(data)
	v.split_set_data(_chain([_stage(3)]), data) # the parent's own data: children copy the parent
	var curves := BulletCurvesData2D.new()
	curves.movement_speed_curve = H.make_flat_curve(90.0)
	var wobble := BulletWobbleData2D.new()
	wobble.enabled = true
	wobble.amplitude = 12.0
	v.bullet_set_curves_data(1, curves)
	v.bullet_set_wobble_data(1, wobble)
	v.split_bullet(1)
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "bullet 1 split")
	var children: BulletVolley2D = splits[0][2]
	for i in children.get_amount_bullets():
		assert_eq(children.bullet_get_curves_data(i), curves, "child %d flies the parent's curves" % i)
		assert_eq(children.bullet_get_wobble_data(i), wobble, "child %d wobbles like the parent" % i)


## Fixed-speed children of a parent whose top speed is 0 (no cap) keep
## accelerating like the parent would (they used to be capped at the fixed
## speed).
func test_fixed_speed_children_keep_an_unlimited_top_speed() -> void:
	var s := _stage(1)
	s.speed_mode = BulletSplitStage2D.SPEED_FIXED
	s.fixed_speed = 40.0
	var data := H.make_volley_data(1, 100.0, 0.1)
	data.all_bullet_speed_data = []
	data.shared_bullet_speed_data = H.make_speed(100.0, 0.0, 600.0) # max 0 = no cap
	var v := factory.spawn_volley(data)
	assert_true(v.split_set_data(_chain([s]), data), "armed")
	_step_until_split()
	assert_eq(splits.size(), 1, "split")
	var c: BulletVolley2D = splits[0][2]
	for i in 4: # the children live 0.1 s like their parent
		factory.debug_advance_time(DT)
	assert_gt(c.get_bullet_velocity(0).length(), 70.0, "40 px/s + 600 px/s^2 x 4 ticks, no cap at 40")


## all_bullets_split counts the splits of its own bullets: an attachment
## callback that splits another volley's bullets meanwhile is not counted.
func test_all_bullets_split_counts_only_its_own_splits() -> void:
	AttachmentHookProbe2D.clear_hook()
	var probe: Node = AttachmentHookProbe2D.new()
	var scene := PackedScene.new()
	assert_eq(scene.pack(probe), OK, "probe scene packs")
	probe.free()
	var other := quick_volley(4, 0.0, 5.0)
	other.split_set_data(_chain([_stage(2)]), H.make_volley_data(1, 0.0, 5.0))
	var data := H.make_volley_data(2, 0.0, 5.0)
	data.shared_bullet_attachment = scene
	var v := factory.spawn_volley(data)
	v.split_set_data(_chain([_stage(2)]), H.make_volley_data(1, 0.0, 5.0))
	AttachmentHookProbe2D.hook_on = ["disable"]
	AttachmentHookProbe2D.hook = func() -> void: other.all_bullets_split()
	assert_eq(v.all_bullets_split(), 2, "two own bullets split (the other volley's four are not counted)")
	assert_eq(AttachmentHookProbe2D.fired, 1, "the callback split the other volley")
	AttachmentHookProbe2D.clear_hook()
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 6, "every split happened")


## A parent's texture rotation is cosmetic: its children wear it once (drawn
## at heading + texture rotation, never twice) and their hitboxes face their
## heading, exactly like a bullet spawned at that heading.
func test_children_wear_the_texture_rotation_once() -> void:
	var s := _stage(3)
	s.spread_degrees = 90.0
	var data := H.make_volley_data(1, 100.0, 0.1)
	data.texture_rotation_radians = PI / 2.0
	var v := factory.spawn_volley(data)
	assert_true(v.split_set_data(_chain([s]), data), "armed")
	_step_until_split()
	var children: BulletVolley2D = splits[0][2]
	var off: Array = []
	for c in 3:
		var heading := children.get_bullet_direction(c).angle()
		var drawn := angle_difference(children.get_bullet_transform(c).get_rotation(), heading + PI / 2.0)
		var hitbox := angle_difference(children.debug_get_bullet_shape_transform(c).get_rotation(), heading)
		if absf(drawn) > 0.001 or absf(hitbox) > 0.001:
			off.append([c, snappedf(drawn, 0.001), snappedf(hitbox, 0.001)])
	assert_eq(off, [], "every child: drawn at heading + texture rotation, hitbox at its heading")
	factory.debug_advance_time(DT)
	var after: Array = []
	for c in 3:
		if absf(angle_difference(children.debug_get_bullet_shape_transform(c).get_rotation(), children.get_bullet_direction(c).angle())) > 0.001:
			after.append(c)
	assert_eq(after, [], "and after a tick")


## Re-arming a volley in mid-life keeps what that life already spent: the
## same chain armed again never re-fires its split timer (a surviving parent
## would split a second time), and max_splits_per_bullet keeps counting the
## life. A different chain is a new rule: its own timer runs on the life clock.
func test_rearming_mid_life_keeps_the_lifes_splits() -> void:
	var s := _stage(2)
	s.split_on_lifetime_over = false
	s.split_after_sec = 0.05
	s.parent_survives = true
	s.max_splits_per_bullet = 2
	var data := H.make_volley_data(1, 50.0, 5.0)
	var v := factory.spawn_volley(data)
	var chain := _chain([s])
	assert_true(v.split_set_data(chain, data), "armed")
	for i in 5:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "the timer split the parent once (it survives)")
	assert_true(v.split_set_data(chain, data), "the same chain armed again")
	for i in 5:
		factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "the same chain's timer already fired this life")
	var other := _stage(2)
	other.split_on_lifetime_over = false
	other.split_after_sec = 0.05 # already past on the life clock
	other.parent_survives = true
	other.max_splits_per_bullet = 2
	assert_true(v.split_set_data(_chain([other]), data), "a different chain")
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 2, "a new rule: its timer fires (the life has split once, the cap is 2)")
	var third := _stage(2)
	third.split_on_lifetime_over = false
	third.split_after_sec = 0.05
	third.parent_survives = true
	third.max_splits_per_bullet = 2
	assert_true(v.split_set_data(_chain([third]), data), "yet another chain")
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 2, "max_splits_per_bullet still counts the whole life: no third split")


## Spawn data as it comes: homing has no say in it.
func _plain_data() -> BulletVolleyData2D:
	var data := H.make_volley_data(1, 120.0, 5.0)
	data.homing_take_control_of_texture_rotation = false
	return data


## One bullet at the origin flying +X after `target`, about to burst by `stage`.
func _hunter(stage: BulletSplitStage2D, target: Node2D, smoothing := 3.0) -> BulletVolley2D:
	stage.split_on_lifetime_over = false
	var data := H.make_volley_data(1, 120.0, 5.0)
	var v := factory.spawn_volley(data)
	v.homing_take_control_of_texture_rotation = true
	v.homing_smoothing = smoothing
	v.shared_homing_deque_push_back_node2d_target(target)
	assert_true(v.split_set_data(_chain([stage]), data), "armed")
	return v


func _children_of(v: BulletVolley2D) -> BulletVolley2D:
	splits.clear()
	v.split_bullet(0)
	factory.debug_advance_time(DT)
	assert_eq(splits.size(), 1, "split")
	return splits[0][2]


func _far_target() -> Node2D:
	var target := Node2D.new()
	target.position = Vector2(0, 5000)
	return add(target)


## Shards with spawn data of their own fly after their parent's target like
## shards of the parent's data. Plain data cannot steer: they had the target,
## flew straight on and the plugin complained about their data.
func test_children_with_plain_data_home_like_their_parent() -> void:
	var headings: Array = []
	for own_data: bool in [false, true]:
		var stage := _stage(1)
		stage.speed_mode = BulletSplitStage2D.SPEED_FIXED
		stage.fixed_speed = 120.0
		if own_data:
			stage.child_data = _plain_data()
		var c := _children_of(_hunter(stage, _far_target()))
		assert_true(c.homing_take_control_of_texture_rotation, "own data %s: steers" % own_data)
		assert_almost_eq(c.homing_smoothing, 3.0, 0.0001, "own data %s: as gently as its parent" % own_data)
		step_factory(10)
		headings.append(c.get_bullet_direction(0).angle())
	assert_between(rad_to_deg(headings[1]), 15.0, 60.0, "turning down to the target")
	assert_almost_eq(headings[0], headings[1], 0.0001, "whoever's data it is")
	expect_warning_sequence([])


## Data that steers is used exactly as written.
func test_children_whose_data_steers_keep_their_own_steering() -> void:
	var stage := _stage(1)
	stage.child_data = _plain_data()
	stage.child_data.homing_take_control_of_texture_rotation = true
	stage.child_data.homing_smoothing = 0.5
	stage.child_data.homing_delay_sec = 0.25
	var c := _children_of(_hunter(stage, _far_target()))
	assert_almost_eq(c.homing_smoothing, 0.5, 0.0001)
	assert_almost_eq(c.homing_delay_sec, 0.25, 0.0001)
	var spinning := _stage(1)
	spinning.child_data = _plain_data()
	spinning.child_data.all_bullet_rotation_data = [H.make_rotation(4.0)] as Array[BulletRotationData2D]
	c = _children_of(_hunter(spinning, _far_target()))
	assert_false(c.homing_take_control_of_texture_rotation, "its rotation data owns the facing")
	assert_almost_eq(c.homing_smoothing, 0.0, 0.0001)
	step_factory(2)
	assert_gt(c.get_bullet_direction(0).y, 0.9, "and it turns to the target all the same, at once")
	expect_warning_sequence([])


## A parent can steer without `homing_take_control_of_texture_rotation` (it
## spins): its children have nothing that spins them, and still fly after it.
func test_children_of_a_spinning_hunter_home_as_well() -> void:
	var stage := _stage(1)
	stage.child_data = _plain_data()
	var v := _hunter(stage, _far_target())
	v.homing_take_control_of_texture_rotation = false
	v.all_bullets_set_rotation_data(H.make_rotation(4.0))
	var c := _children_of(v)
	step_factory(10)
	assert_between(rad_to_deg(c.get_bullet_direction(0).angle()), 15.0, 60.0, "turning down to the target")
	expect_warning_sequence([])


## With keep_homing off nothing of it reaches them.
func test_children_without_homing_fly_straight() -> void:
	var stage := _stage(1)
	stage.keep_homing = false
	stage.child_data = _plain_data()
	var c := _children_of(_hunter(stage, _far_target()))
	assert_false(c.homing_take_control_of_texture_rotation)
	step_factory(10)
	assert_almost_eq(c.get_bullet_direction(0).angle(), 0.0, 0.0001)
	expect_warning_sequence([])
