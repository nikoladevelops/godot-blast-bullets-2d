extends BlastTest
## Live-volley API: adopt_live_volley rejects bad instances loudly,
## clear_live_volleys_homing really empties the queues, and the live control
## calls act on every volley the spawner owns (homing or not):
## override_live_volleys_velocity, apply_to_live_volleys (homing, split),
## home_live_volleys_to (node, point, group, mouse), aim_live_volleys_at and
## the live speed calls, each rejecting bad input with its exact text.

var target: Node2D


func before_each() -> void:
	await super()
	target = Node2D.new()
	target.position = Vector2(400, 0)
	add(target)


func _homing_spawner() -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(2, 50.0, 30.0))
	sp.set_homing_enabled(true)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	return sp


func test_adopt_rejects_null_pooled_and_dying_volleys() -> void:
	var sp := _homing_spawner()
	assert_false(sp.adopt_live_volley(null), "null")
	expect_error_sequence(["adopt_live_volley: instance is null"])
	var pooled := quick_volley(2)
	await idle(1)
	factory.clear_active_bullets()
	await idle(1)
	assert_false(sp.adopt_live_volley(pooled), "pooled")
	expect_error_sequence(["adopt_live_volley: instance is not live"])
	var dying := quick_volley(2)
	dying.queue_free()
	assert_false(sp.adopt_live_volley(dying), "queued for deletion")
	expect_error_sequence(["adopt_live_volley: instance is queued for deletion"])
	assert_eq(sp.get_live_volley_count(), 0, "nothing adopted")


func test_clear_live_volleys_homing_empties_the_queues() -> void:
	var sp := _homing_spawner()
	assert_true(sp.shoot_once(), "homing shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	assert_eq(v.shared_homing_deque_get_current_homing_target(), target, "chasing before")
	assert_eq(sp.clear_live_volleys_homing(), 1, "one volley cleared")
	assert_null(v.shared_homing_deque_get_current_homing_target(), "queue empty after")


func test_override_velocity_changes_flight_and_rejects_nan() -> void:
	var sp := _homing_spawner()
	sp.set_homing_retarget_mode(BulletSpawner2D.HOMING_RETARGET_OFF) # no re-aim mid-measure
	assert_true(sp.shoot_once(), "shot")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	sp.clear_live_volleys_homing() # straight flight from here
	assert_eq(sp.override_live_volleys_velocity(Vector2(0, 600)), 1, "one volley overridden")
	var before: Vector2 = v.get_bullet_transform(0).origin
	await physics(6)
	var moved: Vector2 = v.get_bullet_transform(0).origin - before
	assert_gt(moved.y, 40.0, "flies along the new velocity (+Y)")
	assert_lt(absf(moved.x), 5.0, "no leftover sideways motion")
	sp.override_live_volleys_velocity(Vector2(NAN, 0))
	expect_error_sequence(["override_live_volleys_velocity: velocity must be finite"])


func _plain_spawner(n := 2, speed := 50.0) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(n, speed, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, n)
	sp.helper_ring_radius = 20.0
	return sp


func _shoot(sp: BulletSpawner2D) -> BulletVolley2D:
	var got: Array = []
	sp.volley_fired.connect(func(v, _n) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fires")
	return got[0]


func test_override_velocity_reaches_volleys_fired_without_homing() -> void:
	var sp := _plain_spawner()
	var v := _shoot(sp)
	assert_eq(sp.override_live_volleys_velocity(Vector2(0, 90)), 1, "a plain volley counts too")
	assert_eq(v.get_bullet_velocity(0), Vector2(0, 90), "and flies the new velocity")


func test_apply_homing_arms_volleys_fired_while_it_was_off() -> void:
	assert_true(ClassDB.class_has_method("BulletSpawner2D", "apply_to_live_volleys"), "bound")
	var sp := _plain_spawner()
	var v := _shoot(sp)
	assert_false(v.shared_homing_deque_check_has_homing_targets(), "fired without homing")
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	sp.set_homing_enabled(true)
	watch_signals(sp)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "armed now")
	assert_signal_emit_count(sp, "volley_homing_configured", 1, "with the shot's homing signals")
	assert_true(v.shared_homing_deque_check_has_homing_targets(), "it chases")
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 0, "armed alike: left alone")
	sp.set_homing_enabled(false)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "off: the chase is cleared")
	assert_false(v.shared_homing_deque_check_has_homing_targets(), "no target left")


func test_apply_split_arms_volleys_fired_while_it_was_off() -> void:
	var sp := _plain_spawner(1, 0.0)
	sp.spawn_data.max_life_time = 0.1
	var _v := _shoot(sp)
	var stage := BulletSplitStage2D.new()
	stage.count = 3
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	sp.split_data = chain
	sp.split_enabled = true
	var children: Array = []
	sp.bullet_split.connect(func(_p, _c, ch, _d) -> void: children.append(ch))
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_ALL), 1, "every group at once counts the volley once")
	for f in 20:
		await physics(1)
		if not children.is_empty():
			break
	assert_eq(children.size(), 1, "the volley fired while splitting was off now splits")
	assert_eq(children[0].get_amount_bullets(), 3, "by the chain")


func test_home_live_volleys_to_every_kind_of_target() -> void:
	var sp := _plain_spawner(2, 100.0)
	sp.homing_smoothing = 0.0 # snap: the heading shows the target at once
	var v := _shoot(sp)
	assert_eq(sp.home_live_volleys_to(target), 1, "a node")
	step_factory(1)
	assert_almost_eq(v.get_bullet_direction(0), (target.global_position - v.get_bullet_transform(0).origin).normalized(), Vector2(0.05, 0.05), "fired without homing, it turns to the node")
	assert_eq(sp.home_live_volleys_to(Vector2(0, -500)), 1, "a point")
	step_factory(1)
	assert_lt(v.get_bullet_direction(0).y, -0.9, "it turns to the point")
	var left := make_graze_target(Vector2(-300, 0), &"live_hunt")
	var right := make_graze_target(Vector2(300, 0), &"live_hunt")
	assert_eq(sp.home_live_volleys_to(&"live_hunt"), 1, "a group")
	assert_eq(v.bullet_get_current_homing_target(0), right, "bullet 0 (east of the ring) chases the nearest member")
	assert_eq(v.bullet_get_current_homing_target(1), left if v.get_bullet_transform(1).origin.x < 0.0 else right, "bullet 1 too")
	assert_eq(sp.home_live_volleys_to(null), 1, "null: the mouse")
	assert_true(v.shared_homing_deque_check_has_homing_targets(), "a mouse target queued")
	for bad in [3, Vector2(NAN, 0), &""]:
		assert_eq(sp.home_live_volleys_to(bad), 0, "refused")
		expect_error_sequence(["BulletSpawner2D::home_live_volleys_to: target must be a Node2D in the tree, a finite Vector2, a group name or null (the mouse), nothing changed."])


func test_aim_and_speed_reach_every_live_bullet() -> void:
	var sp := _plain_spawner(4, 100.0)
	var v := _shoot(sp)
	assert_eq(sp.aim_live_volleys_at(Vector2(0, 1000)), 1, "aimed")
	for i in 4:
		assert_almost_eq(v.get_bullet_direction(i), (Vector2(0, 1000) - v.get_bullet_transform(i).origin).normalized(), Vector2(0.001, 0.001), "bullet %d faces the point" % i)
	assert_eq(sp.set_live_volleys_speed(250.0), 1, "speed set")
	assert_eq(Array(v.all_bullets_get_speed()), [250.0, 250.0, 250.0, 250.0], "read back")
	assert_eq(sp.scale_live_volleys_speed(0.5), 1, "scaled")
	assert_eq(Array(v.all_bullets_get_speed()), [125.0, 125.0, 125.0, 125.0], "halved")
	assert_eq(sp.scale_live_volleys_speed(0.0), 1, "zero stops them")
	step_factory(2)
	assert_eq(v.get_bullet_velocity(0), Vector2.ZERO, "standing still")
	assert_eq(sp.aim_live_volleys_at(Vector2(NAN, 0)), 0, "bad aim")
	expect_error_sequence(["BulletSpawner2D::aim_live_volleys_at: position must be finite, nothing changed."])
	assert_eq(sp.set_live_volleys_speed(INF), 0, "bad speed")
	expect_error_sequence(["BulletSpawner2D::set_live_volleys_speed: speed must be finite, nothing changed."])
	assert_eq(sp.scale_live_volleys_speed(-1.0), 0, "bad factor")
	expect_error_sequence(["BulletSpawner2D::scale_live_volleys_speed: factor must be finite and >= 0, nothing changed."])


func _park(v: BulletVolley2D) -> void:
	v.set_is_auto_pooling_enabled(false)
	for i in v.get_amount_bullets():
		v.disable_bullet(i)
	assert_true(v.is_parked(), "parked")


func _chases(v: BulletVolley2D) -> bool:
	if v.shared_homing_deque_check_has_homing_targets():
		return true
	for amount in v.all_bullets_get_homing_targets_amount():
		if amount > 0:
			return true
	return false


## A parked homing volley (auto pooling off, every bullet out) stays on the
## retarget list: woken, it is retargeted again like any live volley.
func test_a_woken_parked_volley_is_still_retargeted() -> void:
	var sp := _homing_spawner()
	var v := _shoot(sp)
	assert_eq(sp.get_tracked_volley_count(), 1, "tracked")
	_park(v)
	assert_eq(sp.get_tracked_volley_count(), 1, "a parked volley stays on the list (a retarget pass prunes it like this)")
	assert_eq(sp.retarget_live_volleys(), 0, "but a pass never touches it while parked")
	v.enable_bullet(0)
	assert_eq(sp.get_tracked_volley_count(), 1, "still on the retarget list once woken")
	var other: Node2D = add(Node2D.new())
	other.position = Vector2(0, 400)
	sp.set_homing_target_path(sp.get_path_to(other))
	assert_eq(sp.retarget_live_volleys(), 1, "the woken volley is retargeted")
	assert_eq(v.shared_homing_deque_get_current_homing_target(), other, "chasing the new target")


## apply_to_live_volleys(LIVE_HOMING) reaches parked volleys (documented:
## live or parked): homing off clears their chase, which would otherwise
## resume on a wake; homing on arms them when they wake, like a fresh shot
## (Shared and Per Bullet, with the shot's homing signals).
func test_apply_homing_reaches_parked_volleys(mode: int = use_parameters([0, 1])) -> void:
	var sp := _homing_spawner()
	sp.set_homing_mode(mode)
	var v := _shoot(sp)
	assert_true(_chases(v), "fired chasing")
	_park(v)
	sp.set_homing_enabled(false)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "off: the parked chase is cleared")
	v.enable_bullet(0)
	assert_false(_chases(v), "woken, it flies straight")
	v.disable_bullet(0)
	assert_true(v.is_parked(), "parked again")
	sp.set_homing_enabled(true)
	watch_signals(sp)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "on: the parked volley is armed for its wake")
	assert_signal_emit_count(sp, "volley_homing_configured", 0, "nothing configures while it is parked")
	v.enable_bullet(1)
	assert_signal_emit_count(sp, "volley_homing_configured", 1, "armed at the wake")
	assert_true(_chases(v), "it chases once woken")
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 0, "armed alike now")


## A volley a script made follow a BulletTargets2D owns its targets: a wake
## the spawner armed before (LIVE_HOMING on a parked volley) arms nothing.
func test_a_following_volley_wakes_without_the_spawners_homing() -> void:
	var sp := _homing_spawner()
	sp.set_homing_mode(BulletSpawner2D.HOMING_PER_BULLET)
	var v := _shoot(sp)
	_park(v)
	sp.set_homing_enabled(false)
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING)
	sp.set_homing_enabled(true)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "marked for its wake")
	assert_true(v.homing_follow(BulletTargets2D.from_positions(PackedVector2Array([Vector2(0, -500)]))), "a script takes the homing over")
	watch_signals(sp)
	v.enable_bullet(0)
	assert_signal_emit_count(sp, "volley_homing_configured", 0, "the wake arms nothing")
	assert_false(_chases(v), "no spawner target until the follow picks")
	step_factory(1)
	assert_eq(v.shared_homing_deque_get_current_homing_target(), Vector2(0, -500), "the follow's pick")
	assert_eq(Array(v.all_bullets_get_homing_targets_amount()).max(), 0, "no per-bullet spawner targets")


## Off then on again re-arms what the off cleared: a cleared volley leaves
## the retarget list, so it never counts as "armed alike" afterwards.
func test_apply_homing_off_then_on_rearms_the_cleared_volleys() -> void:
	var sp := _homing_spawner()
	var v := _shoot(sp)
	sp.set_homing_enabled(false)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "off: cleared")
	assert_false(_chases(v), "flies straight")
	assert_eq(sp.get_tracked_volley_count(), 0, "and leaves the retarget list")
	sp.set_homing_enabled(true)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "on again: re-armed")
	assert_true(_chases(v), "it chases again")


## The wake arming runs the homing signals (user code): a handler that frees
## the volley it is arming ends the arming, nothing touches the volley again.
func test_a_wake_arming_handler_may_free_the_volley() -> void:
	var sp := _plain_spawner()
	var v := _shoot(sp)
	_park(v)
	sp.set_homing_target_source(BulletSpawner2D.HOMING_SOURCE_NODE_PATH)
	sp.set_homing_target_path(sp.get_path_to(target))
	sp.set_homing_enabled(true)
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING), 1, "marked for its wake")
	var configured: Array = []
	sp.homing_targets_resolved.connect(func(vol: BulletVolley2D, _t) -> void: vol.free(), CONNECT_ONE_SHOT)
	sp.volley_homing_configured.connect(func(_vol, _n) -> void: configured.append(true))
	v.enable_bullet(0)
	assert_true(freed_or_going(v), "freed by the handler (queued: a free inside a plugin callback acts like queue_free)")
	assert_eq(configured, [], "the arming stops with the volley")
	expect_no_errors("no error, no touch of the freed volley")
	await idle(1)
	assert_false(is_instance_valid(v), "gone at the end of the frame")
	assert_eq(sp.get_tracked_volley_count(), 0, "nothing left on the list")


## A freed node handed to the spawner's API (a script variable that outlived
## its node) is refused with the standard error. It used to be read through
## its dangling pointer: home_live_volleys_to crashed the engine.
func test_freed_nodes_handed_to_the_api_are_refused() -> void:
	var sp := _plain_spawner()
	var v := _shoot(sp)
	var gone := Node2D.new()
	add_child(gone)
	gone.free()
	assert_eq(sp.home_live_volleys_to(gone), 0, "nothing changed")
	expect_error_sequence(["home_live_volleys_to: target must be a Node2D in the tree, a finite Vector2, a group name or null (the mouse), nothing changed."])
	var bad: Array = [gone] # untyped: a script can pass anything
	sp.set_graze_zones(bad)
	expect_error_sequence(["BulletSpawner2D: graze_zones entries must be GrazeZone2D or null, keeping the old value."])
	sp.sound_effects = [gone]
	expect_error_sequence(["BulletSpawner2D: sound_effects entries must be BulletSoundData2D or null, keeping the old value."])
	v.shared_homing_deque_replace_homing_targets_with_new_target_array([gone])
	expect_error_sequence(["Invalid type passed to shared_homing_deque_replace_homing_targets_with_new_target_array. Nothing was changed."])
	v.all_bullets_replace_homing_targets_with_new_target(gone)
	expect_error_sequence(["Invalid homing target type in all_bullets_replace_homing_targets_with_new_target. Use a Node2D or Vector2. Nothing was changed."])
	assert_false(_chases(v), "no target was taken")


## The kill switch reaches parked volleys too: woken, they no longer resume
## the chase it cleared.
func test_clear_live_volleys_homing_reaches_parked_volleys() -> void:
	var sp := _homing_spawner()
	var v := _shoot(sp)
	_park(v)
	assert_eq(sp.clear_live_volleys_homing(), 1, "the parked volley is cleared")
	v.enable_bullet(0)
	assert_false(_chases(v), "woken, it flies straight")


## detach_from_spawner makes one volley factory-owned (Hand To Factory for one
## volley): its hits reach the factory, the spawner no longer lists or steers
## it, its clock drops the spawner's time scale; a factory volley is untouched
## (false), a pooled handle refused.
func test_detaching_a_volley_hands_it_to_the_factory() -> void:
	var sp := make_spawner(H.make_volley_data(2, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	var fired: Array = []
	sp.volley_fired.connect(func(fired_volley: BulletVolley2D, _n) -> void: fired.append(fired_volley))
	assert_true(sp.shoot_once(), "fires")
	var v: BulletVolley2D = fired[0]
	assert_same(v.get_owner_spawner(), sp, "owned at first")
	sp.time_scale = 0.0 # the spawner's clock would freeze its volleys
	assert_true(v.detach_from_spawner(), "detached")
	assert_null(v.get_owner_spawner(), "factory-owned now")
	assert_eq(sp.get_live_volleys(), [], "the spawner no longer lists it")
	assert_eq(factory.get_volleys_owned_by(null), [v], "the factory does")
	v.bullet_set_velocity(0, Vector2(100, 0))
	var x0: float = v.get_bullet_transform(0).origin.x
	factory.debug_advance_time(0.5)
	assert_almost_eq(v.get_bullet_transform(0).origin.x - x0, 50.0, 0.01, "its clock ignores the spawner's time scale")
	assert_false(v.detach_from_spawner(), "already factory-owned: no change")
	expect_no_errors("no error for a factory volley")
	v.clear_all_bullets()
	await idle(1)
	assert_false(v.detach_from_spawner(), "pooled")
	expect_error_sequence(["detach_from_spawner: this volley is in the pool (its last bullet died), so this handle is stale. Spawn a new volley instead."])


## The spawner's explicit homing commands are the script's latest order: they
## end a volley's homing_follow (its next pick would undo them otherwise);
## the implicit re-applies leave a following volley alone.
func test_explicit_homing_commands_end_a_follow() -> void:
	var sp := _homing_spawner()
	var v := _shoot(sp)
	var point := PackedVector2Array([Vector2(0, -500)])
	assert_true(v.homing_follow(BulletTargets2D.from_positions(point)), "follows")
	assert_eq(sp.home_live_volleys_to(target), 1, "homed by the spawner")
	assert_false(v.is_homing_following(), "the follow ended")
	step_factory(2)
	assert_eq(v.shared_homing_deque_get_current_homing_target(), target, "the spawner's order stands")
	assert_true(v.homing_follow(BulletTargets2D.from_positions(point)), "follows again")
	assert_eq(sp.clear_live_volleys_homing(), 1, "cleared by the spawner")
	assert_false(v.is_homing_following(), "the follow ended")
	step_factory(2)
	assert_false(_chases(v), "nothing refills the queue")


## A probe entry that never fires in this suite (no expiry) and carries a
## valid stream (no empty-stream warning): only its PREDELETE matters.
func _probe_sound() -> FreeSpawnerOnPredeleteSound2D:
	var p := FreeSpawnerOnPredeleteSound2D.new()
	p.streams = [H.make_sound_stream()]
	p.trigger = BulletSoundData2D.SOUND_ON_LIFETIME_OVER
	return p


## A sound entry's LAST reference can drop inside a live leg (an arm replaces
## it): its NOTIFICATION_PREDELETE is user code that may free the spawner.
## Every leg walks a snapshot and re-validates the owner before each touch,
## so the freed spawner is never written through: no crash, a clean factory,
## spawning still works. Two probe entries (one per volley) make a death
## happen before at least one later touch whichever order the leg walks.
func test_a_sound_predelede_freeing_the_spawner_mid_leg_is_survived() -> void:
	var sp := _plain_spawner()
	sp.sound_enabled = true
	sp.sound_effects = [_probe_sound()] # volley 1's entry
	var first := _shoot(sp)
	sp.sound_effects = [_probe_sound()] # volley 2's entry (drops volley 1's spawner ref)
	var second := _shoot(sp)
	sp.sound_effects = [H.make_sound(BulletSoundData2D.SOUND_ON_HIT)] # what the leg arms towards
	var third := _shoot(sp)
	FreeSpawnerOnPredeleteSound2D.fired = 0
	FreeSpawnerOnPredeleteSound2D.victim = sp
	check_factory_after = false
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_SOUND)
	assert_gt(FreeSpawnerOnPredeleteSound2D.fired, 0, "a probe's last reference dropped inside the leg")
	assert_true(freed_or_going(sp), "the PREDELETE handler freed the spawner (queued: a free inside a plugin callback acts like queue_free)")
	# The factory and its volleys survive the death; a subsequent spawn works.
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_true(is_instance_valid(first) and is_instance_valid(second) and is_instance_valid(third), "the volleys are alive")
	assert_not_null(quick_volley(2), "the factory still spawns")


## Replacing an armed emitter timing: a volley holds the shared config's Ref,
## so the member drop leaves the probe alive and the LAST reference drops
## inside apply_emitter_config's own replacement. Its NOTIFICATION_PREDELETE
## may free the spawner; every later read of `this` (in the apply and in the
## setter after it) must be guarded (ASan: heap-use-after-free otherwise).
func test_an_armed_emitter_predelede_freeing_the_spawner_mid_setter_is_survived() -> void:
	var tpl := make_spawner(H.make_volley_data(1, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	tpl.name = "Template"
	var sp := make_spawner(H.make_volley_data(1, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.emitter_enabled = true
	sp.emitter = BulletEmitterData2D.new()
	sp.emitter_spawner_path = sp.get_path_to(tpl)
	var got: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fires")
	assert_eq(got.size(), 1, "the volley armed the shared config")
	var probe := FreeSpawnerOnPredeleteEmitter2D.new()
	sp.emitter = probe
	probe = null
	FreeSpawnerOnPredeleteEmitter2D.fired = 0
	FreeSpawnerOnPredeleteEmitter2D.victim = sp
	check_factory_after = false
	sp.emitter = null
	assert_gt(FreeSpawnerOnPredeleteEmitter2D.fired, 0, "the last Ref dropped inside apply_emitter_config")
	assert_true(freed_or_going(sp), "the PREDELETE handler freed the spawner (queued: a free inside a plugin callback acts like queue_free)")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_not_null(quick_volley(2), "the factory still spawns")


## apply_to_live_volleys runs its legs back to back: a leg whose dropped
## Resource frees the spawner (a script PREDELETE) stops, and so must the
## sequence (the next leg read the freed spawner: SIGSEGV). The flock and the
## emitter legs, each followed by later legs in LIVE_ALL.
func test_a_leg_freeing_the_spawner_stops_the_whole_sequence(leg: String = use_parameters(["flock", "emitter"])) -> void:
	var script := GDScript.new()
	script.source_code = "extends %s\nvar target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tinstance_from_id(target_id).free()\n" % ("BulletFlock2D" if leg == "flock" else "BulletEmitterData2D")
	assert_eq(script.reload(), OK, "the hostile resource compiles")
	var sp := _plain_spawner()
	var tpl := _plain_spawner()
	if leg == "flock":
		sp.flock_enabled = true
	else:
		sp.emitter = BulletEmitterData2D.new()
		sp.emitter_spawner_path = sp.get_path_to(tpl)
		sp.emitter_enabled = true
	sp.split_enabled = true
	var stage := BulletSplitStage2D.new()
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	sp.split_data = chain
	var v := _shoot(sp)
	var hostile: Resource = script.new()
	hostile.set("target_id", sp.get_instance_id())
	if leg == "flock":
		assert_true(v.flock_join(hostile), "the volley holds its own flock")
	else:
		assert_true(v.emitter_set(hostile, tpl), "the volley holds its own emitter timing")
	hostile = null # the volley's own config holds the last reference
	check_factory_after = false
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_ALL)
	assert_false(is_instance_valid(sp), "the PREDELETE handler freed the spawner inside its leg")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_not_null(quick_volley(2), "the factory still spawns")


## The live legs re-arm a volley that holds its own flock or emitter config:
## the old config drops, and its resource's script PREDELETE may free the
## VOLLEY. flock_set_config / emitter_arm wrote the volley's state after that
## drop (a write into freed memory: tools/run_sanitizer_tests.py reports it);
## they drop it last now. The leg goes on with the other volleys.
func test_a_leg_whose_drop_frees_the_volley_is_survived(leg: String = use_parameters(["flock", "emitter"])) -> void:
	var script := GDScript.new()
	script.source_code = "extends %s\nvar target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tBulletFactory2D.debug_free_like_release(instance_from_id(target_id))\n" % ("BulletFlock2D" if leg == "flock" else "BulletEmitterData2D")
	assert_eq(script.reload(), OK, "the hostile resource compiles")
	var sp := _plain_spawner()
	var tpl := _plain_spawner()
	if leg == "flock":
		sp.flock_enabled = true
	else:
		sp.emitter = BulletEmitterData2D.new()
		sp.emitter_spawner_path = sp.get_path_to(tpl)
		sp.emitter_enabled = true
	var v := _shoot(sp)
	var other := _shoot(sp)
	var hostile: Resource = script.new()
	hostile.set("target_id", v.get_instance_id())
	if leg == "flock":
		assert_true(v.flock_join(hostile), "the volley holds its own flock")
	else:
		assert_true(v.emitter_set(hostile, tpl), "the volley holds its own emitter timing")
	hostile = null # the volley's own config holds the last reference
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_FLOCK if leg == "flock" else BulletSpawner2D.LIVE_EMITTER)
	await idle(1)
	assert_false(is_instance_valid(v), "the PREDELETE handler freed the volley inside the leg")
	assert_true(is_instance_valid(sp) and is_instance_valid(other), "the spawner and its other volley survive")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")


## A spawner pointed at another factory (set_bullet_factory) still owns the
## volleys it fired into the first one: every "volleys this spawner owns"
## call walks every factory it may have fired into, like the laser spawner
## and the orphan policy (they all asked the current factory only: carry,
## apply, census, budget, list, clear and pickups missed the old volleys).
func test_owned_volleys_in_a_previous_factory_are_still_owned() -> void:
	var other := BulletFactory2D.new()
	add(other)
	await idle(1)
	var sp := _plain_spawner(2, 0.0)
	sp.set_bullet_factory(factory)
	var v := _shoot(sp)
	sp.set_bullet_factory(other)
	assert_eq([sp.get_active_live_bullet_count(), sp.get_live_volley_count(), sp.get_live_volleys()], [2, 1, [v]], "counted and listed")
	sp.max_live_bullets = 2
	assert_false(sp.shoot_once(), "the budget sees them")
	sp.max_live_bullets = 0
	var p0: Vector2 = v.get_bullet_transform(0).origin
	sp.teleport(sp.global_position + Vector2(300, 100), true)
	assert_eq(v.get_bullet_transform(0).origin - p0, Vector2(300, 100), "carried by the teleport")
	sp.graze_zones = [H.make_graze_zone([40.0])]
	sp.graze_node_group = &"owned_probe_targets"
	sp.graze_enabled = true
	assert_eq(sp.apply_to_live_volleys(BulletSpawner2D.LIVE_GRAZE), 1, "applied")
	assert_true(v.is_graze_armed(), "armed")
	var made: Array = sp.convert_live_bullets_to_pickups(BulletPickupData2D.new(), Vector2(100, 100))
	assert_eq(made.size(), 1, "converted where they fly")
	var w := _shoot(sp) # into the current factory
	sp.set_bullet_factory(factory)
	assert_eq(sp.clear_active_bullets(false), 2, "cleared in the other factory too")
	assert_ne(w.debug_get_life_state(), "active", "the newer volley left")
	expect_no_errors()


## The live aim / speed / velocity calls return how many volleys CHANGED: a
## volley whose curves own every bullet's direction or speed keeps them (one
## warning) and is not counted (it was).
func test_live_writes_count_only_the_volleys_they_change() -> void:
	var curves := BulletCurvesData2D.new()
	curves.x_direction_curve = H.make_flat_curve(0.5)
	curves.movement_speed_curve = H.make_flat_curve(0.5)
	var owned_data := H.make_volley_data(2, 100.0, 30.0)
	owned_data.shared_bullet_curves_data = curves
	var sp := make_spawner(owned_data, BulletSpawner2D.PATTERN_FROM_SELF, 2)
	_shoot(sp)
	sp.spawn_data = H.make_volley_data(2, 100.0, 30.0)
	_shoot(sp)
	assert_eq(sp.aim_live_volleys_at(Vector2(-400, 0)), 1, "aim: only the curve-free volley")
	assert_eq(sp.set_live_volleys_speed(999.0), 1, "speed: only the curve-free volley")
	assert_eq(sp.override_live_volleys_velocity(Vector2(0, 500)), 1, "velocity: only the curve-free volley")
	expect_warning_sequence([
		"You are trying to set bullet direction directly while having a direction curve assigned to the shared curves data. The curve will override any direct direction changes. Set the curve to null first if you want to set direction directly.",
		"You are trying to set bullet speed directly while having a movement speed curve assigned to the shared curves data. The curve will override any direct speed changes. Set the curve to null first if you want to set speed directly.",
		"You are trying to set bullet velocity directly while having a movement speed curve assigned to the shared curves data. The curve will override any direct velocity changes. Set the curve to null first if you want to set velocity directly.",
	])
	# A factor multiplies what the curve gives: both volleys take it.
	assert_eq(sp.scale_live_volleys_speed(4.0), 2, "scale: the curve's volley too")
	step_factory(2)
	assert_almost_eq((sp.get_live_volleys()[0] as BulletVolley2D).get_bullet_speed(0), 2.0, 0.001, "4 x the curve")
	expect_warning_sequence([])


## Switching homing_mode from Per Bullet to Shared drops the per-bullet
## queues the spawner handed out: the shared target steers the volley.
func test_switching_to_shared_homing_steers_by_the_shared_target() -> void:
	var t1: Node2D = add(Node2D.new())
	t1.position = Vector2(200, 0)
	t1.add_to_group(&"mode_targets")
	var t2: Node2D = add(Node2D.new())
	t2.position = Vector2(-200, 0)
	t2.add_to_group(&"mode_targets")
	await idle(2)
	var sp := make_spawner(H.make_volley_data(2, 0.0, 120.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.helper_ring_radius = 10.0
	sp.set_homing_enabled(true)
	sp.homing_target_source = BulletSpawner2D.HOMING_SOURCE_NODE_GROUP
	sp.homing_node_group = &"mode_targets"
	sp.homing_mode = BulletSpawner2D.HOMING_PER_BULLET
	sp.homing_target_selection = BulletSpawner2D.HOMING_SELECT_DISTRIBUTE
	sp.homing_max_targets = 2
	sp.homing_smoothing = 0.0
	sp.homing_take_control_of_texture_rotation = true
	sp.homing_retarget_interval_sec = 1000.0
	var got: Array = []
	sp.volley_fired.connect(func(v, _n) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fired")
	var v: BulletVolley2D = got[0]
	await idle(1)
	sp.homing_mode = BulletSpawner2D.HOMING_SHARED
	sp.homing_target_selection = BulletSpawner2D.HOMING_SELECT_NEAREST
	sp.homing_max_targets = 1
	sp.retarget_live_volleys()
	step_factory(2)
	var shared: Node2D = v.shared_homing_deque_get_current_homing_target()
	for i in 2:
		var to_target := (shared.global_position - v.get_bullet_transform(i).origin).normalized()
		assert_gt(v.get_bullet_direction(i).dot(to_target), 0.99, "bullet %d chases the shared target" % i)


## homing_follow switched from Each Nearest to Shared Nearest steers by the
## shared pick (the per-bullet picks are dropped).
func test_homing_follow_each_then_shared_steers_by_the_shared_pick() -> void:
	var near: Node2D = add(Node2D.new())
	near.position = Vector2(100, 0)
	near.add_to_group(&"switch_targets")
	await idle(2)
	var d := H.make_volley_data(2, 0.0, 120.0)
	d.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(20, 0))]
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_homing_smoothing(0.0)
	v.set_homing_take_control_of_texture_rotation(true)
	v.homing_follow(BulletTargets2D.from_group(&"switch_targets"), 0.0, BulletVolley2D.HOMING_FOLLOW_EACH_NEAREST)
	step_factory(1)
	v.homing_follow(BulletTargets2D.from_positions(PackedVector2Array([Vector2(0, -500)])), 0.0, BulletVolley2D.HOMING_FOLLOW_SHARED_NEAREST)
	step_factory(2)
	assert_lt(v.get_bullet_direction(0).y, -0.9, "steers up to the shared point")


## A shared curve owns every bullet: the live aim and velocity calls warn
## once per volley, never once per bullet.
func test_live_aim_and_velocity_under_a_shared_curve_warn_once() -> void:
	var sp := make_spawner(H.make_volley_data(8, 100.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 8)
	var got: Array = []
	sp.volley_fired.connect(func(v, _n) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fired")
	var v: BulletVolley2D = got[0]
	await idle(1)
	var curves := BulletCurvesData2D.new()
	curves.x_direction_curve = H.make_flat_curve(0.5)
	curves.movement_speed_curve = H.make_flat_curve(100.0)
	v.shared_bullet_curves_data = curves
	sp.aim_live_volleys_at(Vector2(500, 500))
	expect_warning_sequence(["You are trying to set bullet direction directly while having a direction curve assigned to the shared curves data. The curve will override any direct direction changes. Set the curve to null first if you want to set direction directly."])
	sp.override_live_volleys_velocity(Vector2(10, 10))
	assert_eq(_count_warnings(), 1, "one velocity warning for 8 bullets")


func _count_warnings() -> int:
	var n := 0
	for err in get_errors():
		if not err.handled and err.is_push_warning():
			err.handled = true
			n += 1
	return n


## LIVE_HOMING arming in Distribute deals the targets resolved now: each
## bullet's queue is REPLACED, like Shared and the other selections (a push
## kept a script's old target in front, steering forever).
func test_live_homing_distribute_replaces_each_bullets_queue() -> void:
	var a := Node2D.new()
	a.position = Vector2(100, 0)
	add(a)
	a.add_to_group(&"distribute_foes")
	var b := Node2D.new()
	b.position = Vector2(-100, 0)
	add(b)
	b.add_to_group(&"distribute_foes")
	await idle(2)
	var sp := make_spawner(H.make_volley_data(2, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.homing_mode = BulletSpawner2D.HOMING_PER_BULLET
	sp.homing_target_selection = BulletSpawner2D.HOMING_SELECT_DISTRIBUTE
	sp.homing_max_targets = 2
	sp.homing_node_group = &"distribute_foes"
	assert_true(sp.shoot_once(), "a plain shot while homing is off")
	var v: BulletVolley2D = sp.get_live_volleys()[0]
	for i in 2:
		v.bullet_homing_push_back_global_position_target(i, Vector2(0, 500))
	sp.homing_enabled = true
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_HOMING)
	var got: Array = []
	for i in 2:
		got.append([v.bullet_homing_check_targets_amount(i), v.bullet_get_current_homing_target(i) is Node2D])
	assert_eq(got, [[1, true], [1, true]], "one dealt node target per bullet, the old point gone")
