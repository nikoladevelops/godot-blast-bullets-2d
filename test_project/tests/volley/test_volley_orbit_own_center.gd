extends BlastTest
## Every orbiting bullet circles ITS OWN front target on every tick. The
## per-tick orbit center comes from the deque that bullet steered by, never
## from another bullet's target, including zero-delta ticks (where homing
## steering is skipped): a zero step moves nothing, and each bullet stays on
## its own ring.
##
## Re-running all_bullets_enable_orbiting_linear updates EVERY passed
## parameter on already-orbiting bullets (not just the radius); OrbitRandom
## keeps each bullet's rolled direction (re-rolling mid-flight is wrong).

const RADIUS := 40.0


func _orbit_data() -> BulletVolleyData2D:
	var d := H.make_volley_data(2, 300.0, 30.0)
	d.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(0, 30))]
	d.homing_smoothing = 30.0
	d.homing_take_control_of_texture_rotation = true
	return d


func _locked_volley() -> BulletVolley2D:
	var v: BulletVolley2D = factory.spawn_volley(_orbit_data())
	v.bullet_homing_push_back_global_position_target(0, Vector2(250, 0))
	v.bullet_homing_push_back_global_position_target(1, Vector2(-250, 0))
	for b in 2:
		v.bullet_enable_orbiting(b, RADIUS, BulletVolley2D.OrbitRight, BulletVolley2D.FaceTarget)
	for i in 240: # ~4 s of flight: both bullets reach their ring and lock
		factory.debug_advance_time(1.0 / 60.0)
		if v.bullet_is_orbiting_locked(0) and v.bullet_is_orbiting_locked(1):
			break
	assert_true(v.bullet_is_orbiting_locked(0) and v.bullet_is_orbiting_locked(1), "both bullets locked onto their rings")
	return v


func test_a_zero_delta_tick_moves_no_orbiting_bullet() -> void:
	var v := _locked_volley()
	await idle(1)
	var before := [v.get_bullet_transform(0).origin, v.get_bullet_transform(1).origin]
	assert_true(factory.debug_advance_time(0.0), "a zero step runs")
	for b in 2:
		assert_almost_eq(v.get_bullet_transform(b).origin, before[b], Vector2(0.01, 0.01), "bullet %d did not move on a zero step" % b)


## The tick right after the lock: the lock tick spends one step and may stop
## short of its ring slot; a frozen world (hit-stop: time_scale 0) must not
## snap that gap. A rigid follower still rides its target 1:1 on a zero step.
func test_a_zero_delta_tick_right_after_the_lock_moves_only_with_the_target(direction: int = use_parameters([BulletVolley2D.OrbitRight, BulletVolley2D.OrbitLeft, BulletVolley2D.DontMove])) -> void:
	var problems: Array[String] = []
	for speed in [160.0, 300.0, 90.0]:
		for start_y in [0.0, 7.0, 13.0, 21.0]:
			var d := _orbit_data()
			d.transforms = [Transform2D(0.0, Vector2(0, start_y))]
			d.all_bullet_speed_data = [H.make_speed(speed)]
			var target: Node2D = add(Node2D.new())
			target.position = Vector2(250, 0)
			var v: BulletVolley2D = factory.spawn_volley(d)
			v.bullet_homing_push_back_node2d_target(0, target)
			v.bullet_enable_orbiting(0, RADIUS, direction, BulletVolley2D.FaceTarget)
			for i in 600:
				factory.debug_advance_time(1.0 / 60.0)
				if v.bullet_is_orbiting_locked(0):
					break
			if not v.bullet_is_orbiting_locked(0):
				problems.append("speed %s y %s: never locked" % [speed, start_y])
				continue
			var before := v.get_bullet_transform(0).origin
			factory.debug_advance_time(0.0)
			var moved := v.get_bullet_transform(0).origin - before
			if moved.length() > 1e-4:
				problems.append("speed %s y %s: a zero step moved %s" % [speed, start_y, moved])
			# The target jumps during the freeze: a rigid follower rides it 1:1.
			target.position += Vector2(10, 5)
			before = v.get_bullet_transform(0).origin
			factory.debug_advance_time(0.0)
			moved = v.get_bullet_transform(0).origin - before
			if moved.distance_to(Vector2(10, 5)) > 1e-3:
				problems.append("speed %s y %s: a zero step with the target moved by (10, 5) moved %s" % [speed, start_y, moved])
			v.disable_bullet(0)
			await idle(1)
	assert_eq(problems.size(), 0, "\n".join(problems))

func test_each_bullet_stays_on_its_own_ring_across_zero_and_real_ticks() -> void:
	var v := _locked_volley()
	await idle(1)
	var centers := [Vector2(250, 0), Vector2(-250, 0)]
	for step in [0.0, 1.0 / 60.0, 0.0, 1.0 / 60.0]:
		factory.debug_advance_time(step)
		for b in 2:
			var d: float = v.get_bullet_transform(b).origin.distance_to(centers[b])
			assert_almost_eq(d, RADIUS, 1.0, "bullet %d rides its own ring (step %s)" % [b, step])


func test_rearm_updates_every_parameter() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_still_data(2))
	v.all_bullets_enable_orbiting_linear(40.0, 10.0, BulletVolley2D.OrbitRight, BulletVolley2D.FaceTarget)
	assert_eq(v.bullet_get_orbiting_direction(0), BulletVolley2D.OrbitRight, "armed OrbitRight")
	v.all_bullets_enable_orbiting_linear(50.0, 5.0, BulletVolley2D.OrbitLeft, BulletVolley2D.FaceOppositeTarget, 0, 1, BulletVolley2D.FollowDeadzone, 12.0, BulletVolley2D.RelockAlways, false)
	assert_eq(v.bullet_get_orbiting_direction(0), BulletVolley2D.OrbitLeft, "direction re-armed")
	assert_eq(v.bullet_get_orbiting_direction(1), BulletVolley2D.OrbitLeft, "second bullet re-armed too")
	assert_eq(v.bullet_get_orbiting_texture_rotation(0), BulletVolley2D.FaceOppositeTarget, "texture rotation re-armed")
	assert_almost_eq(v.bullet_get_orbiting_radius(0), 50.0, 0.01, "radius updated")
	assert_almost_eq(v.bullet_get_orbiting_radius(1), 55.0, 0.01, "linear fan kept")


func test_orbit_random_never_rerolls() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_still_data(2))
	v.all_bullets_enable_orbiting_linear(40.0, 0.0, BulletVolley2D.OrbitRandom, BulletVolley2D.FaceTarget)
	var d0: int = v.bullet_get_orbiting_direction(0)
	var d1: int = v.bullet_get_orbiting_direction(1)
	assert_true(d0 == BulletVolley2D.OrbitLeft or d0 == BulletVolley2D.OrbitRight, "rolled a concrete direction")
	v.all_bullets_enable_orbiting_linear(60.0, 0.0, BulletVolley2D.OrbitRandom, BulletVolley2D.FaceTarget)
	assert_eq(v.bullet_get_orbiting_direction(0), d0, "no re-roll on re-arm")
	assert_eq(v.bullet_get_orbiting_direction(1), d1, "second bullet stable too")
	assert_almost_eq(v.bullet_get_orbiting_radius(0), 60.0, 0.01, "radius still updates under Random")


func _lock_on(v: BulletVolley2D, follow: int) -> void:
	v.bullet_enable_orbiting(0, 40.0, BulletVolley2D.OrbitRight, BulletVolley2D.FaceTarget, follow, 0.0, BulletVolley2D.RelockAlways, true)
	for i in 300:
		factory.debug_advance_time(1.0 / 60.0)
		if v.bullet_is_orbiting_locked(0):
			break
	assert_true(v.bullet_is_orbiting_locked(0), "locked")


## A lock follows the deque the bullet STEERS by (its own first, the shared
## one as the fallback): edits of the other deque - and the documented
## no-op pops of an empty shared deque - leave it alone. They unlocked the
## ring (or re-pinned an Anchored one) whatever the bullet steered by.
func test_an_orbit_ignores_edits_of_a_deque_it_does_not_steer_by(edit: String = use_parameters(["pop_back", "pop_front", "shared_clear"])) -> void:
	var own := Node2D.new()
	own.position = Vector2(150, 0)
	add(own)
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 300.0, 90.0))
	v.set_homing_smoothing(0.0)
	v.set_homing_take_control_of_texture_rotation(true)
	v.bullet_homing_push_back_node2d_target(0, own) # its OWN deque only
	_lock_on(v, BulletVolley2D.FollowTarget)
	if edit == "shared_clear":
		v.shared_homing_deque_push_back_global_position_target(Vector2(800, 300))
	match edit:
		"pop_back": assert_eq(v.shared_homing_deque_pop_back_target(), null, "an empty shared deque pops nothing")
		"pop_front": assert_eq(v.shared_homing_deque_pop_front_target(), null, "an empty shared deque pops nothing")
		"shared_clear": v.shared_homing_deque_clear_homing_targets()
	assert_true(v.bullet_is_orbiting_locked(0), "%s: the ring on its own target stays locked" % edit)


## An Anchored ring locked on the SHARED deque stays where it locked when the
## bullet's own (empty) deque is cleared: nothing it steers by changed (it
## was re-pinned onto a far target).
func test_an_anchored_ring_survives_clearing_an_empty_own_deque() -> void:
	var t := Node2D.new()
	t.position = Vector2(200, 0)
	add(t)
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 300.0, 120.0))
	v.set_homing_smoothing(0.0)
	v.set_homing_take_control_of_texture_rotation(true)
	v.shared_homing_deque_push_back_node2d_target(t)
	_lock_on(v, BulletVolley2D.Anchored)
	var center := v.bullet_get_orbiting_center(0)
	t.position = Vector2(800, 300)
	v.bullet_clear_homing_targets(0)
	factory.debug_advance_time(1.0 / 60.0)
	assert_true(v.bullet_is_orbiting_locked(0), "still locked")
	assert_eq(v.bullet_get_orbiting_center(0), center, "the anchor stays where it locked")
