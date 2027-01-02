extends BlastTest
## BulletVolleyData2D.continuous_collision: a bullet faster than its own size
## per tick never steps over a thin target. A bullet whose path crossed a
## target it did not touch at its old pose is placed at the first point that
## touches it; the next physics step reports the hit (or bounce) through the
## normal pipeline. Off by default: off, a fast bullet can skip a thin target.
## own process: long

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


## Counts hits per target name (areas and bodies).
func _count_hits() -> Dictionary:
	var hits := {}
	factory.area_entered.connect(func(target, _v, _i) -> void: hits[str(target.name)] = hits.get(str(target.name), 0) + 1)
	factory.body_entered.connect(func(target, _v, _i) -> void: hits[str(target.name)] = hits.get(str(target.name), 0) + 1)
	return hits


func _enemy(kind: String, at: Vector2, size := Vector2(40, 40)) -> CollisionObject2D:
	if kind == "area":
		return make_area(at, size)
	if kind == "wall":
		return make_wall(at, size)
	var body := CharacterBody2D.new()
	body.position = at
	body.collision_layer = 4
	body.collision_mask = 0
	var col := CollisionShape2D.new()
	var box := RectangleShape2D.new()
	box.size = size
	col.shape = box
	body.add_child(col)
	add(body)
	return body


## Point blank: bullets fired from inside their targets hit them, however fast
## they leave (the place a bullet appears at was never tested: from 100 px per
## tick on it hit nothing, with continuous collision as well). One hit takes
## the older target, a piercing bullet hits both, each once.
func test_a_bullet_spawned_on_top_of_two_enemies_hits_them_at_any_speed(p: Array = use_parameters([
	["area", false], ["area", true], ["character", false], ["character", true], ["wall", false], ["wall", true]])) -> void:
	var kind: String = p[0]
	var hits := _count_hits()
	var wrong: Array[String] = []
	for speed: float in [0.0, 600.0, FAST, 60000.0]:
		for max_hits: int in [1, 2, 0]:
			for timing: String in ["idle", "physics"]:
				var enemies := [_enemy(kind, Vector2(0, 0)), _enemy(kind, Vector2(4, 0))]
				enemies[0].name = "A"
				enemies[1].name = "B"
				await idle(2)
				hits.clear()
				if timing == "physics":
					await physics(1)
				var d := H.make_volley_data(1, speed, 5.0)
				d.transforms = [Transform2D(0.0, Vector2.ZERO)]
				d.collision_shape = H.make_circle_shape(4.0)
				d.set_collision_mask_from_array([3])
				d.bullet_max_collision_count = max_hits
				d.continuous_collision = p[1]
				d.monitorable = kind == "wall"
				_uncap(d)
				var v := factory.spawn_volley(d)
				await idle(7)
				var want := {"A": 1} if max_hits == 1 else {"A": 1, "B": 1}
				if hits != want:
					wrong.append("%s px/s, max %d, %s: %s" % [speed, max_hits, timing, hits])
				if max_hits == 0 and speed > 0.0 and v.is_volley_active() and v.get_bullet_transform(0).origin.x < speed / 60.0 * 3.0 - 1.0:
					wrong.append("%s px/s, max %d, %s: held at %s" % [speed, max_hits, timing, v.get_bullet_transform(0).origin])
				factory.clear_active_bullets()
				for e in enemies:
					e.free()
				await idle(1)
	assert_eq("\n".join(wrong), "", "every target it appeared on, once")


## A fast bullet never flies through an enemy that walks into it: what it
## touches after an enemy moved is no old news, and the physics step tests a
## body where it stood before its move (5 to 30 of 100 such shots hit nothing).
func test_a_fast_bullet_hits_every_enemy_that_moves(p: Array = use_parameters([
	["area", Vector2(-1, 0)], ["character", Vector2(-1, 0)], ["character", Vector2(1, 0)], ["character", Vector2(0, 1)], ["character", Vector2(0, -1)]])) -> void:
	var hits := _count_hits()
	var missed: Array[String] = []
	for enemy_speed: float in [120.0, 300.0, 900.0]:
		for speed: float in [1500.0, 3000.0, FAST]:
			for k in 12:
				var way: Vector2 = p[1]
				var x := 400.0 + k * 7.3
				# A sideways walker stands within 5 px of the line when the bullet comes.
				var meets := way * enemy_speed * ((x - 12.0) / speed) - Vector2(0, (k % 3 - 1) * 5.0)
				var enemy := _enemy(p[0], Vector2(x, -meets.y), Vector2(16, 60))
				enemy.name = "E"
				await idle(2)
				hits.clear()
				_shot(speed, true)
				for f in 90:
					await physics(1)
					if p[0] == "area":
						enemy.position += way * enemy_speed / 60.0
					else:
						(enemy as CharacterBody2D).velocity = way * enemy_speed
						(enemy as CharacterBody2D).move_and_slide()
					if not hits.is_empty():
						break
				await idle(2)
				if hits != {"E": 1}:
					missed.append("enemy %s px/s, bullet %s px/s, shot %d: %s" % [enemy_speed, speed, k, hits])
				factory.clear_active_bullets()
				enemy.free()
				await idle(1)
	assert_eq("\n".join(missed), "", "every shot hits its enemy exactly once")


## The bullet stops where its own hitbox touches, not a circle around it: a
## long thin bullet flies past what is beside it and hits what is ahead, one that
## flies upright meets both (a circle stopped short, was never reported there,
## and the bullet then flew through).
func test_a_long_thin_bullet_stops_with_its_own_shape(shape: String = use_parameters(["capsule", "rectangle"])) -> void:
	var beside := make_area(Vector2(300, 22), Vector2(20, 20))
	beside.name = "Beside"
	var ahead := make_area(Vector2(700, 0), Vector2(6, 60))
	ahead.name = "Ahead"
	await idle(2)
	var hits := _count_hits()
	var wrong: Array[String] = []
	for k in 20:
		hits.clear()
		var d := H.make_volley_data(1, FAST, 5.0)
		d.transforms = [Transform2D(0.0, Vector2(k * 5.3, 0))]
		if shape == "capsule":
			var capsule := CapsuleShape2D.new() # upright: across its flight, it meets both
			capsule.radius = 3.0
			capsule.height = 60.0
			d.collision_shape = capsule
		else:
			var box := RectangleShape2D.new()
			box.size = Vector2(60, 6)
			d.collision_shape = box
		d.continuous_collision = true
		d.set_collision_mask_from_array([3])
		_uncap(d)
		factory.spawn_volley(d)
		await idle(12)
		var want := {"Ahead": 1} if shape == "rectangle" else {"Beside": 1}
		if hits != want:
			wrong.append("start %s: %s" % [k * 5.3, hits])
		factory.clear_active_bullets()
		await idle(1)
	assert_eq("\n".join(wrong), "", "exactly what the hitbox meets first")


## Teleported or woken onto an enemy, a fast bullet hits it as well.
func test_a_fast_bullet_put_onto_an_enemy_hits_it(p: Array = use_parameters([["teleport", false], ["teleport", true], ["wake", false], ["wake", true], ["transform", false], ["transform", true]])) -> void:
	var enemy := make_area(Vector2(5000, 0), Vector2(40, 40))
	enemy.name = "E"
	await idle(2)
	var hits := _count_hits()
	var d := H.make_volley_data(2, FAST, 5.0)
	d.transforms = [Transform2D(PI, Vector2(0, 0)), Transform2D(PI, Vector2(0, 100))]
	d.collision_shape = H.make_circle_shape(4.0)
	d.set_collision_mask_from_array([3])
	d.continuous_collision = p[1]
	_uncap(d)
	var v := factory.spawn_volley(d)
	await idle(3)
	match p[0]:
		"teleport":
			v.teleport_bullet(0, Vector2(5000, 0))
		"transform":
			v.set_bullet_transform(0, Transform2D(PI, Vector2(5000, 0)))
		"wake":
			v.disable_bullet(0)
			await idle(2)
			v.teleport_bullet(0, Vector2(5000, 0))
			v.enable_bullet(0)
	await idle(4)
	assert_eq(hits, {"E": 1}, "one hit")


## Godot does not notice an enemy whose layer changed while the two already
## touch (its i-frames end with the bullet inside). A fast bullet does: one hit,
## no second one when Godot finds the pair later, and it flies on at once.
func test_an_enemy_that_can_be_hit_again_under_a_fast_bullet_is_hit_once(kind: String = use_parameters(["area", "character"])) -> void:
	var hits := _count_hits()
	var enemy := _enemy(kind, Vector2.ZERO, Vector2(500, 500))
	enemy.name = "E"
	enemy.collision_layer = 8
	await idle(2)
	var d := H.make_volley_data(1, 1.0, 5.0)
	d.transforms = [Transform2D(0.0, Vector2.ZERO)]
	d.collision_shape = H.make_circle_shape(4.0)
	d.set_collision_mask_from_array([3])
	d.continuous_collision = true
	d.bullet_max_collision_count = 0
	_uncap(d)
	var v := factory.spawn_volley(d)
	await idle(3)
	enemy.collision_layer = 4
	v.bullet_set_velocity(0, Vector2(FAST, 0))
	await idle(5)
	assert_eq(hits, {"E": 1}, "hit once")
	assert_gt(v.get_bullet_transform(0).origin.x, 250.0, "and it flew on")
	await idle(10)
	assert_eq(hits, {"E": 1}, "never twice")


## An enemy that dashes across the path stands on it for one tick only, and is
## gone again when the physics step looks: it was hit all the same.
func test_a_fast_bullet_hits_an_enemy_that_dashes_across_its_path(kind: String = use_parameters(["area", "character"])) -> void:
	var hits := _count_hits()
	var wrong: Array[String] = []
	for dash: float in [12.0, 30.0, 60.0, -90.0]: # px per tick
		for max_hits: int in [1, 0]:
			for on_line_after in [0, 1, 2, 3, 4]:
				var enemy := _enemy(kind, Vector2(250, dash * -on_line_after), Vector2(40, 8))
				enemy.name = "E"
				await idle(2)
				hits.clear()
				_shot(FAST, true, max_hits) # 100 px per tick: the third one crosses x = 250
				for f in range(1, 10):
					await physics(1)
					enemy.position.y = dash * (f - on_line_after)
				await idle(1)
				var want := {"E": 1} if on_line_after == 2 else {}
				if hits != want:
					wrong.append("%s px per tick, on the line after tick %d, max %d: %s" % [dash, on_line_after, max_hits, hits])
				factory.clear_active_bullets()
				enemy.free()
				await idle(1)
	assert_eq("\n".join(wrong), "", "hit where it stood when the bullet came past, once")


## What happens to a bullet or its target while it waits at it counts: a target
## that is gone, hidden or on another layer by then is not hit, nor is one by a
## bullet that was taken out or put elsewhere.
func test_a_hit_nobody_reported_needs_both_of_them(how: String = use_parameters(["", "freed", "queued", "hidden", "layer", "disabled", "teleported", "cleared", "paused"])) -> void:
	handle_events(factory)
	var hits := _count_hits()
	var enemy := make_area(Vector2(250, 0), Vector2(40, 8))
	enemy.name = "E"
	await idle(2)
	var v := _shot(FAST, true, 0)
	await idle(2)
	await physics(1)
	enemy.position.y = 500.0 # the step will not see it there any more
	await idle(1)
	assert_almost_eq(v.get_bullet_transform(0).origin.x, 226.0, 1.0, "stopped at it")
	match how:
		"freed": enemy.free()
		"queued": enemy.queue_free()
		"hidden": enemy.monitorable = false
		"layer": enemy.collision_layer = 8
		"disabled": v.disable_bullet(0)
		"teleported": v.teleport_bullet(0, Vector2(0, 900))
		"cleared": factory.clear_active_bullets()
		"paused":
			factory.is_factory_processing_bullets = false
			await idle(4)
			factory.is_factory_processing_bullets = true
	await idle(6)
	assert_eq(hits, {"E": 1} if how in ["", "paused"] else {}, how)


## The swallowed duplicate lasts as long as the touch: an enemy that left and
## comes back is hit again.
func test_an_enemy_that_dashed_on_and_comes_back_is_hit_again(kind: String = use_parameters(["area", "character"])) -> void:
	var hits := _count_hits()
	var enemy := _enemy(kind, Vector2(250, 0), Vector2(40, 8))
	enemy.name = "E"
	await idle(2)
	var v := _shot(FAST, true, 0)
	await idle(2)
	await physics(1)
	enemy.position.y = 500.0
	await idle(2)
	assert_eq(hits, {"E": 1}, "hit in passing")
	v.bullet_set_velocity(0, Vector2.ZERO)
	await idle(4)
	enemy.position = v.get_bullet_transform(0).origin
	await idle(4)
	assert_eq(hits, {"E": 2}, "and again")


## Two enemies at the same spot are both hit in passing, and with shape-level
## hits every shape of an enemy counts.
func test_everything_touched_at_the_stop_counts(by_object: bool = use_parameters([true, false])) -> void:
	var hits := _count_hits()
	var enemies: Array[Area2D] = []
	for id in ["A", "B"]:
		var enemy := make_area(Vector2(250, 0), Vector2(40, 8))
		enemy.name = id
		var second := CollisionShape2D.new()
		second.shape = (enemy.get_child(0) as CollisionShape2D).shape
		enemy.add_child(second)
		enemies.append(enemy)
	await idle(2)
	var v := _shot(FAST, true, 0)
	v.collision_dedup_by_object = by_object
	await idle(2)
	await physics(1)
	for enemy in enemies:
		enemy.position.y = 500.0
	await idle(4)
	assert_eq(hits, {"A": 1, "B": 1} if by_object else {"A": 2, "B": 2}, "both, once per %s" % ("target" if by_object else "shape"))


func _seeds() -> Array:
	var out := []
	var first := int(OS.get_environment("CCD_FROM")) if OS.has_environment("CCD_FROM") else 1
	var count := int(OS.get_environment("CCD_SEEDS")) if OS.has_environment("CCD_SEEDS") else 12
	for k in count:
		out.append(first + k)
	return out


func _random_shape(rng: RandomNumberGenerator, grow := 0.0) -> Shape2D:
	var a := rng.randf_range(3.0, 30.0) + grow
	var b := rng.randf_range(3.0, 30.0) + grow
	match rng.randi() % 3:
		0:
			var circle := CircleShape2D.new()
			circle.radius = a
			return circle
		1:
			var box := RectangleShape2D.new()
			box.size = Vector2(a, b) * 2.0
			return box
	var capsule := CapsuleShape2D.new()
	capsule.radius = minf(a, b)
	capsule.height = maxf(a, b) * 2.0
	return capsule


## Any hitbox, size, turn and speed through a field of targets of every kind: a
## piercing bullet hits exactly what a walk along its path in half-pixel steps
## touches, each once (what the walk only grazes by less than a pixel may go
## either way).
func test_a_piercing_bullet_hits_exactly_what_lies_on_its_path(seed_value: int = use_parameters(_seeds())) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var targets: Array[CollisionObject2D] = []
	var hidden: Array[String] = []
	for k in 40:
		var kind := rng.randi() % 4
		var target: CollisionObject2D = [Area2D, Area2D, CharacterBody2D, StaticBody2D][kind].new()
		target.name = "T%d" % k
		target.position = Vector2(rng.randf_range(-20, 3000), rng.randf_range(-90, 90))
		target.rotation = rng.randf() * TAU
		target.collision_layer = 4
		target.collision_mask = 0
		if kind == 0 and rng.randf() < 0.3:
			(target as Area2D).monitorable = false
			hidden.append(str(target.name))
		var col := CollisionShape2D.new()
		col.shape = _random_shape(rng)
		target.add_child(col)
		add(target)
		targets.append(target)
	var hits := _count_hits()
	await idle(2)
	var wrong: Array[String] = []
	for shot in 6:
		hits.clear()
		var speed: float = [900.0, 3000.0, FAST, 20000.0, 60000.0][rng.randi() % 5]
		var size := Vector2.ONE * rng.randf_range(0.4, 2.0)
		var turn := rng.randf_range(-0.05, 0.05)
		var d := H.make_volley_data(1, speed, 5.0)
		d.transforms = [Transform2D(turn, size, 0.0, Vector2.ZERO)]
		var state := rng.state
		d.collision_shape = _random_shape(rng)
		rng.state = state
		var thin := _random_shape(rng, -1.0 / size.x)
		rng.state = state
		var thick := _random_shape(rng, 1.0 / size.x)
		d.collision_shape_offset = Vector2(rng.randf_range(-15, 15), rng.randf_range(-15, 15)) if rng.randf() < 0.4 else Vector2.ZERO
		d.set_collision_mask_from_array([3])
		d.bullet_max_collision_count = 0
		d.continuous_collision = true
		d.monitorable = rng.randf() < 0.5
		_uncap(d)
		var v := factory.spawn_volley(d)
		var hitbox := v.debug_get_bullet_shape_transform(0)
		for f in 240:
			await idle(1)
			if v.get_bullet_transform(0).origin.x > 3200.0:
				break
		await idle(2)
		var must := _on_the_way(thin, hitbox, turn)
		var may := _on_the_way(thick, hitbox, turn)
		for t in targets:
			var id := str(t.name)
			var seen: bool = id not in hidden and (t is not StaticBody2D or d.monitorable)
			var got: int = hits.get(id, 0)
			if got > 1 or (got == 1 and not (seen and id in may)) or (got == 0 and seen and id in must):
				wrong.append("shot %d (%s px/s, %s, size %.2f): %s %s at %s hit %d times" % [shot, speed, d.collision_shape.get_class(), size.x, t.get_class(), id, t.position, got])
		factory.clear_active_bullets()
		await idle(1)
	assert_eq("\n".join(wrong), "", "seed %d" % seed_value)


func _on_the_way(shape: Shape2D, hitbox: Transform2D, turn: float, steps := 6200) -> Array[String]:
	var out: Array[String] = []
	var query := PhysicsShapeQueryParameters2D.new()
	query.shape = shape
	query.collision_mask = 4
	query.collide_with_areas = true
	var space := factory.get_world_2d().direct_space_state
	for step in steps:
		query.transform = Transform2D(hitbox.x, hitbox.y, hitbox.origin + Vector2.from_angle(turn) * step * 0.5)
		for hit in space.intersect_shape(query, 64):
			var id := str((hit["collider"] as Node).name)
			if id not in out:
				out.append(id)
	return out


func _field_shape(rng: RandomNumberGenerator, k: int) -> Shape2D:
	var a := rng.randf_range(5.0, 15.0)
	var points := PackedVector2Array([Vector2(-a, -a), Vector2(a, -a), Vector2(-a, a)])
	match k % 6:
		0:
			var polygon := ConvexPolygonShape2D.new()
			polygon.points = points
			return polygon
		1:
			var edges := ConcavePolygonShape2D.new()
			edges.segments = PackedVector2Array([points[0], points[1]])
			return edges
		2:
			var segment := SegmentShape2D.new()
			segment.a = points[1]
			segment.b = points[2]
			return segment
	return _random_shape(rng)


## 200,000 px out a place is rounded to 1/64 px: held up by a neighbour right at
## a target's edge, Godot's own step reports entered, left, entered (seed 30605).
func test_group_crosses_transformed_targets(seed_value: int = use_parameters(_seeds())) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_value
	var origin := Vector2(200000, 200000) if seed_value % 2 else Vector2.ZERO
	var targets: Array[Area2D] = []
	for k in 80 if seed_value % 3 == 0 else 16:
		var target := Area2D.new()
		target.name = "Field%d" % k
		target.collision_layer = 4
		target.collision_mask = 0
		var pos := Vector2(80 + k * 10, rng.randf_range(-18, 18))
		var scale_factor := rng.randf_range(0.6, 1.6)
		var turn := rng.randf() * TAU
		var disabled := CollisionShape2D.new()
		disabled.shape = H.make_circle_shape(50.0)
		disabled.disabled = true
		target.add_child(disabled)
		var col := CollisionShape2D.new()
		col.shape = _field_shape(rng, k)
		# Godot itself loses a stretched capsule and a skewed circle, capsule or
		# rectangle: a box over them is not seen, a circle passing touches twice.
		var even := (k / 6) % 3 == 0 or col.shape is CapsuleShape2D
		var skewed := (k / 6) % 3 == 2 and not (col.shape is CircleShape2D or even or col.shape is RectangleShape2D)
		target.transform = Transform2D(turn, Vector2(scale_factor, scale_factor if even else 1.0), 0.35 if skewed else 0.0, origin + pos)
		target.add_child(col)
		add(target)
		targets.append(target)
	await idle(2)
	var hits := {}
	factory.area_entered.connect(func(target, _v, i) -> void:
		var key := "%s/%d" % [target.name, i]
		hits[key] = hits.get(key, 0) + 1)
	var d := H.make_volley_data(30, 60000.0, 5.0)
	var poses: Array[Transform2D] = []
	poses.resize(30)
	poses.fill(Transform2D(0.0, origin))
	d.transforms = poses
	d.collision_shape = H.make_circle_shape(5.0)
	d.set_collision_mask_from_array([3])
	d.bullet_max_collision_count = 0
	d.continuous_collision = true
	_uncap(d)
	var v := factory.spawn_volley(d)
	var pose := v.debug_get_bullet_shape_transform(0)
	var must := _on_the_way(H.make_circle_shape(4.0), pose, 0.0, 2000)
	var may := _on_the_way(H.make_circle_shape(6.0), pose, 0.0, 2000)
	for tick in 100:
		await idle(1)
		if v.get_bullet_transform(0).origin.x > origin.x + 1000.0:
			break
	await idle(2)
	var wrong: Array[String] = []
	for t in targets:
		for i in 30:
			var key := "%s/%d" % [t.name, i]
			var got: int = hits.get(key, 0)
			if got > (2 if seed_value % 2 else 1) or (got > 0 and str(t.name) not in may) or (got == 0 and str(t.name) in must):
				wrong.append("%s got %d pos %s %s" % [key, got, t.position - origin, t.get_child(1).shape.get_class()])
				break
	assert_eq(wrong, [], "seed %d" % seed_value)


func test_signal_between_volleys_changes_the_next_sweep(edit: String = use_parameters(["move", "resize", "disable", "free"])) -> void:
	var target := make_area(Vector2(50, 0), Vector2(8, 20))
	await idle(2)
	_count_hits()
	var first := _shot(FAST, true, 0)
	var d := H.make_still_data(1)
	var frames := SpriteFrames.new()
	frames.add_frame("default", ImageTexture.create_from_image(Image.create_empty(1, 1, false, Image.FORMAT_RGBA8)))
	frames.set_animation_speed("default", 120.0)
	frames.set_animation_loop("default", false)
	d.sprite_frames = frames
	var middle := factory.spawn_volley(d)
	var last := _shot(FAST, true, 0)
	var during := []
	middle.sprite_animation_finished.connect(func(_v) -> void:
		during.append([first.get_bullet_transform(0).origin.x, last.get_bullet_transform(0).origin.x])
		var col := target.get_child(0) as CollisionShape2D
		match edit:
			"move":
				target.position.x = 80
				target.force_update_transform()
			"resize": (col.shape as RectangleShape2D).size.x = 48
			"disable": col.disabled = true
			"free": target.free()
		var query := PhysicsPointQueryParameters2D.new()
		query.position = Vector2(50, 0)
		query.collision_mask = 4
		query.collide_with_areas = true
		assert_eq(factory.get_world_2d().direct_space_state.intersect_point(query).size(), 1 if edit == "resize" else 0, "fresh query")
		)
	step_factory()
	assert_eq(during.size(), 1, str(during))
	if during.size() == 1:
		assert_almost_eq(during[0][0], 42.0, 1.0)
		assert_eq(during[0][1], 0.0)
	assert_almost_eq(first.get_bullet_transform(0).origin.x, 42.0, 1.0, str(during))
	var expected := 72.0 if edit == "move" else (22.0 if edit == "resize" else 100.0)
	assert_almost_eq(last.get_bullet_transform(0).origin.x, expected, 1.0, str(during))


## A hit on the vertical edge confirms the box for the upper lane only.
## The lower lane reaches the slope much later despite sharing the same box.
func test_confirmed_hit_does_not_fill_a_polygons_empty_corner() -> void:
	var target := make_area(Vector2.ZERO)
	target.scale = Vector2(10, 10)
	var polygon := ConvexPolygonShape2D.new()
	polygon.points = PackedVector2Array([Vector2(20, -40), Vector2(90, -40), Vector2(90, 40), Vector2(20, 0)])
	(target.get_child(0) as CollisionShape2D).shape = polygon
	await idle(2)
	_count_hits()
	var d := H.make_volley_data(30, 60000.0, 5.0)
	var poses: Array[Transform2D] = []
	for i in 30:
		poses.append(Transform2D(0.0, Vector2(0, -200 if i % 2 == 0 else 200)))
	d.transforms = poses
	d.collision_shape = H.make_circle_shape(40.0)
	d.set_collision_mask_from_array([3])
	d.continuous_collision = true
	_uncap(d)
	var v := factory.spawn_volley(d)
	step_factory()
	for i in 30:
		# At y = 200 the slope crosses x = 550. Offset by the radius
		# along its normal, then project back onto the horizontal line.
		var x := 160.0 if i % 2 == 0 else 550.0 - 40.0 * Vector2(70, 40).length() / 40.0
		assert_almost_eq(v.get_bullet_transform(i).origin.x, x, 0.5, "bullet %d" % i)
