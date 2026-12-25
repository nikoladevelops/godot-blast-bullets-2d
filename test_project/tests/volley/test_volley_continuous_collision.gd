extends BlastTest
## BulletVolleyData2D.continuous_collision: a bullet faster than its own size
## per tick never steps over a thin target. A bullet whose path crossed a
## target it did not touch at its old pose is placed at the first point that
## touches it; the next physics step reports the hit (or bounce) through the
## normal pipeline. Off by default: off, a fast bullet can skip a thin target.

const FAST := 6000.0 # 100 px per 1/60 s tick


## One bullet at (0, 0) flying +x at `speed`, 4 px radius, mask layer 3.
func _shot(speed: float, ccd: bool, max_hits := 1) -> BulletVolley2D:
	var d := H.make_volley_data(1, speed, 5.0)
	d.transforms = [Transform2D(0.0, Vector2.ZERO)]
	d.collision_shape = H.make_circle_shape(4.0)
	d.set_collision_mask_from_array([3])
	d.bullet_max_collision_count = max_hits
	d.continuous_collision = ccd
	_uncap(d)
	return factory.spawn_volley(d)


## The helper data caps speed at 3000 px/s: lift it so FAST stays FAST.
func _uncap(d: BulletVolleyData2D) -> void:
	for sp in d.all_bullet_speed_data:
		(sp as BulletSpeedData2D).max_speed = 100000.0


func _hits_on(area: Area2D) -> Array:
	var hits := []
	factory.area_entered.connect(func(target, v, i) -> void:
		if target == area:
			hits.append([v, i]))
	return hits


func test_off_a_fast_bullet_can_skip_a_thin_target() -> void:
	var thin := make_area(Vector2(150, 0), Vector2(8, 200))
	await idle(2)
	var hits := _hits_on(thin)
	var v := _shot(FAST, false)
	for i in 10:
		await physics(1)
	assert_eq(hits.size(), 0, "100 px steps jump over 8 px (the documented limit)")
	assert_gt(v.get_bullet_transform(0).origin.x, 300.0, "flew on")


func test_on_a_fast_bullet_hits_the_thin_target() -> void:
	var thin := make_area(Vector2(150, 0), Vector2(8, 200))
	await idle(2)
	var hits := _hits_on(thin)
	var v := _shot(FAST, true)
	for i in 10:
		await physics(1)
	assert_eq(hits.size(), 1, "exactly one hit")
	assert_false(v.is_volley_active(), "the hit took it")


func test_a_piercing_bullet_hits_once_and_flies_on() -> void:
	var thin := make_area(Vector2(150, 0), Vector2(8, 200))
	await idle(2)
	var hits := _hits_on(thin)
	var v := _shot(FAST, true, 0)
	for i in 12:
		await physics(1)
	assert_eq(hits.size(), 1, "one hit for one crossing")
	assert_gt(v.get_bullet_transform(0).origin.x, 400.0, "and it keeps flying")


func test_a_fast_bullet_bounces_off_a_thin_wall() -> void:
	make_wall(Vector2(150, 0), Vector2(8, 400), 4, 2)
	await idle(2)
	handle_events(factory)
	var d := H.make_volley_data(1, FAST, 5.0)
	d.transforms = [Transform2D(0.0, Vector2.ZERO)]
	d.collision_shape = H.make_circle_shape(4.0)
	d.set_collision_mask_from_array([3])
	d.set_bounce_mask_from_array([3])
	d.monitorable = true
	d.bounce_max_count = 0
	d.bounce_mode = BulletVolleyData2D.BOUNCE_PRECISE_SHAPE
	d.continuous_collision = true
	_uncap(d)
	var v: BulletVolley2D = factory.spawn_volley(d)
	var beyond := false
	for i in 12:
		await physics(1)
		beyond = beyond or v.get_bullet_transform(0).origin.x > 154.0
	assert_eq(v.bullet_get_bounce_count(0), 1, "it bounced")
	assert_lt(v.get_bullet_direction(0).x, -0.99, "back the way it came")
	assert_false(beyond, "never beyond the wall")


func test_a_target_touched_at_the_start_does_not_stop_the_bullet() -> void:
	make_area(Vector2(0, 0), Vector2(40, 40)) # the bullet starts inside it
	await idle(2)
	handle_events(factory)
	var v := _shot(FAST, true, 0)
	for i in 4:
		await physics(1)
	assert_gt(v.get_bullet_transform(0).origin.x, 200.0, "it leaves at full speed")


func test_slow_bullets_move_exactly_as_without_it() -> void:
	var make := func(ccd: bool) -> BulletVolley2D:
		var d := H.make_volley_data(4, 120.0, 5.0)
		d.continuous_collision = ccd
		return factory.spawn_volley(d)
	var plain: BulletVolley2D = make.call(false)
	var swept: BulletVolley2D = make.call(true)
	for i in 30:
		factory.debug_advance_time(1.0 / 60.0)
	for i in 4:
		assert_eq(swept.get_bullet_transform(i), plain.get_bullet_transform(i), "bullet %d bit-identical" % i)


func test_other_bullets_never_stop_a_fast_bullet() -> void:
	var wall := H.make_still_data(20) # other bullets on the fast one's mask layer
	var t: Array = []
	for i in 20:
		t.append(Transform2D(0.0, Vector2(150, -100 + i * 10)))
	wall.transforms = t
	wall.set_collision_layer_from_array([3])
	factory.spawn_volley(wall)
	await idle(2)
	var v := _shot(FAST, true)
	for i in 4:
		await physics(1)
	assert_gt(v.get_bullet_transform(0).origin.x, 290.0, "bullets are not targets")


func test_the_switch_follows_the_data_per_life_and_the_volley_setter() -> void:
	var v := _shot(FAST, true)
	assert_true(v.get_continuous_collision(), "from the data")
	v.set_continuous_collision(false)
	assert_false(v.get_continuous_collision(), "the volley's own switch")
	v.clear_all_bullets()
	var again := _shot(FAST, true)
	assert_true(again.get_continuous_collision(), "a new life reads its data again")


## A target queued for deletion (queue_free(): a kill earlier in the frame)
## never stops a fast bullet: the drain drops its hits, so the sweep must
## not place the bullet on the corpse either.
func test_a_target_queued_for_deletion_never_stops_a_fast_bullet() -> void:
	var thin := make_area(Vector2(150, 0), Vector2(8, 200))
	await idle(2)
	var hits := _hits_on(thin)
	var v := _shot(FAST, true)
	var before := 0.0
	for i in 10: # inside the frame whose tick crosses x = 150
		await physics(1)
		before = v.get_bullet_transform(0).origin.x
		if before >= 100.0:
			break
	thin.queue_free()
	await physics(1)
	assert_almost_eq(v.get_bullet_transform(0).origin.x - before, 100.0, 0.5, "a full step past the corpse")
	assert_eq(hits.size(), 0, "no hit on it")


## The sweep follows the hitbox, not the sprite center: with a
## collision_shape_offset the shifted hitbox stops on a thin target its
## center path never touches (it flew through: no stop, no hit), and a
## leading hitbox stops on the target, not a radius past it.
func test_an_offset_hitbox_is_swept_where_it_flies(offset: Vector2 = use_parameters([Vector2(0, 20), Vector2(20, 0)])) -> void:
	var thin := make_area(Vector2(90, offset.y), Vector2(8, 20))
	await idle(2)
	var hits := _hits_on(thin)
	var d := H.make_volley_data(1, FAST, 5.0)
	d.transforms = [Transform2D(0.0, Vector2(-100, 0))]
	d.collision_shape = H.make_circle_shape(4.0)
	d.collision_shape_offset = offset
	d.set_collision_mask_from_array([3])
	d.continuous_collision = true
	_uncap(d)
	var v: BulletVolley2D = factory.spawn_volley(d)
	for i in 8:
		await physics(1)
	assert_eq(hits.size(), 1, "the hitbox hit the target its path crossed")
	assert_false(v.is_volley_active(), "the hit took it")


## However fast: a bullet flying hundreds of its radii per tick still stops on
## a thin target (the first-touch search sampled at most 64 points, so a
## target between two samples was skipped past ~256 radii per tick).
func test_a_hyperspeed_bullet_still_stops_on_a_thin_target(per_tick: float = use_parameters([300.0, 2000.0, 40000.0])) -> void:
	var step := per_tick * 4.0 # px per tick for a 4 px radius
	var target_x := step / 64.0 * 31.5 # between two of the old 64 samples
	var thin := make_area(Vector2(target_x, 0), Vector2(8, 200))
	await idle(2)
	var hits := _hits_on(thin)
	var d := H.make_volley_data(1, step * 60.0, 5.0)
	d.transforms = [Transform2D(0.0, Vector2.ZERO)]
	d.collision_shape = H.make_circle_shape(4.0)
	d.set_collision_mask_from_array([3])
	d.continuous_collision = true
	for sp in d.all_bullet_speed_data:
		(sp as BulletSpeedData2D).max_speed = 1e9
	var v: BulletVolley2D = factory.spawn_volley(d)
	for i in 4:
		await physics(1)
	assert_eq(hits.size(), 1, "%d radii per tick: the target is hit" % per_tick)
	assert_false(v.is_volley_active(), "the hit took it")


func _thin(target: CollisionObject2D) -> CollisionObject2D:
	var box := RectangleShape2D.new()
	box.size = Vector2(8, 200)
	var shape := CollisionShape2D.new()
	shape.shape = box
	target.add_child(shape)
	target.collision_layer = 4
	target.collision_mask = 0
	target.position = Vector2(150, 0)
	if target is RigidBody2D:
		(target as RigidBody2D).gravity_scale = 0.0
	add(target)
	return target


## A fast bullet stops at exactly what a slow one hits: Godot reports a moving
## body (an enemy) to every volley, a static one to a monitorable volley, and an
## area only while it is monitorable itself.
func test_a_fast_bullet_stops_at_exactly_what_a_slow_one_hits(monitorable: bool = use_parameters([false, true])) -> void:
	handle_events(factory)
	var wrong := []
	for kind: Object in [Area2D, StaticBody2D, AnimatableBody2D, CharacterBody2D, RigidBody2D, null]:
		var target := _thin(kind.new() if kind != null else Area2D.new())
		if kind == null:
			(target as Area2D).monitorable = false
		await idle(2)
		var seen := []
		for shot in ["slow", "fast", "fast without it"]:
			var hits := []
			var on_hit := func(_target, _volley, _bullet) -> void: hits.append(1)
			factory.area_entered.connect(on_hit)
			factory.body_entered.connect(on_hit)
			var v := _shot(600.0 if shot == "slow" else FAST, shot != "fast without it", 0)
			v.set_monitorable(monitorable)
			var path := []
			for i in 30 if shot == "slow" else 6:
				await idle(1)
				path.append(v.get_bullet_transform(0).origin.x)
			seen.append([hits.size(), path])
			factory.area_entered.disconnect(on_hit)
			factory.body_entered.disconnect(on_hit)
			factory.clear_active_bullets()
			await idle(2)
		var is_target: bool = seen[0][0] == 1
		var stopped: bool = seen[1][1] != seen[2][1]
		if seen[1][0] != seen[0][0] or stopped != is_target or seen[2][0] != 0:
			wrong.append("%s: slow %d, fast %d hits, stopped %s" % [target.get_class() + (" (hidden)" if kind == null else ""), seen[0][0], seen[1][0], stopped])
		target.free()
		await idle(2)
	assert_eq(wrong, [], "volley monitorable: %s" % monitorable)
