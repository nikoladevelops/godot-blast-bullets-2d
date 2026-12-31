extends BlastTest
## No missed and no invented bullet: whatever way a bullet flies and a zone
## moves, turns and grows within a physics step, the zone meets exactly the
## bullets whose path touches it (checked against the same motion sampled in
## tiny steps). Teleports are jumps, not ways. ZONE_SEEDS=<n> soaks from seed
## ZONE_FROM.
## own process: long

const STEP := 1.0 / 60.0
const SAMPLES := 400
const RADIUS := 6.0


func _signed_distance(zone: Dictionary, share: float, at: Vector2) -> float:
	var center: Vector2 = zone.from.lerp(zone.to, share)
	var p := (at - center).rotated(-lerpf(zone.angle_from, zone.angle_to, share))
	if zone.circle:
		var d := p.length()
		var ring := maxf(d - zone.radius, zone.inner - d if zone.inner > 0.0 else -INF)
		var half: float = zone.arc * 0.5
		if zone.arc >= TAU:
			return ring
		# An arc: outside its angle the nearest place is on one of its ends.
		var ends := INF
		for side: float in [-1.0, 1.0]:
			var way := Vector2.from_angle(half * side)
			ends = minf(ends, p.distance_to(Geometry2D.get_closest_point_to_segment(p, way * zone.inner, way * zone.radius)))
		if absf(p.angle()) > half:
			return ends
		return ring if ring > 0.0 else maxf(ring, -ends)
	var q := p.abs() - zone.half as Vector2
	return Vector2(maxf(q.x, 0.0), maxf(q.y, 0.0)).length() + minf(maxf(q.x, q.y), 0.0)


## The least distance between the zone's edge and a bullet's center on the way.
func _closest(zone: Dictionary, from: Vector2, to: Vector2) -> float:
	var least := INF
	for k in SAMPLES + 1:
		var share := float(k) / SAMPLES
		least = minf(least, _signed_distance(zone, share, from.lerp(to, share)))
	return least


func test_a_zone_meets_exactly_the_bullets_whose_way_touches_it() -> void:
	var from := int(OS.get_environment("ZONE_FROM"))
	var met := 0
	for s in range(from, from + maxi(int(OS.get_environment("ZONE_SEEDS")), 12)):
		met += await _run(s)
		if is_failing():
			return
	assert_gt(met, 40, "the runs meet bullets at all")


func _run(s: int) -> int:
	var rng := RandomNumberGenerator.new()
	rng.seed = s
	var zone := BulletZone2D.new()
	zone.response = BulletZone2D.RESPONSE_LET_THROUGH
	zone.shape = s % 2 as BulletZone2D.Shape
	zone.radius = rng.randf_range(2, 120)
	zone.inner_radius = zone.radius * rng.randf_range(0.3, 0.95) if s % 4 == 0 else 0.0
	zone.size = Vector2(rng.randf_range(2, 260), rng.randf_range(2, 60))
	if s % 3 == 1: # a cone, a curved shield
		zone.shape = BulletZone2D.SHAPE_CIRCLE
		zone.inner_radius = zone.radius * [0.0, rng.randf_range(0.3, 0.95)][rng.randi() % 2]
		zone.arc_degrees = [rng.randf_range(0, 360), 180.0, 90.0, 0.0][rng.randi() % 4]
	zone.count_bullet_size = rng.randf() < 0.7
	zone.position = Vector2(rng.randf_range(-100, 100), rng.randf_range(-100, 100))
	zone.rotation = rng.randf_range(-PI, PI)
	add(zone)

	var poses: Array = []
	for i in 40:
		var size := rng.randf_range(0.3, 2.5)
		poses.append(Transform2D(rng.randf_range(-PI, PI), Vector2(size, size), 0.0, Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))))
	var data := H.make_flight_data(poses)
	data.collision_shape = H.make_circle_shape(RADIUS)
	for speed: BulletSpeedData2D in data.all_bullet_speed_data:
		speed.max_speed = 0.0
		speed.speed = [0.0, 60.0, 600.0, 6000.0, 20000.0][rng.randi() % 5] * rng.randf_range(0.5, 1.0)
	var v: BulletVolley2D = factory.spawn_volley(data)

	var entered := {}
	var left := {}
	zone.bullets_entered.connect(func(_v: BulletVolley2D, bullets: PackedInt32Array, _at: PackedVector2Array) -> void:
		for i in bullets: entered[i] = true)
	zone.bullets_exited.connect(func(_v: BulletVolley2D, bullets: PackedInt32Array) -> void:
		for i in bullets: left[i] = true)

	var inside := {}
	var met := 0
	var last := {}
	for tick in 25:
		var fast: float = [0.0, 100.0, 3000.0][rng.randi() % 3]
		zone.position += Vector2.from_angle(rng.randf() * TAU) * fast * STEP
		zone.rotation += rng.randf_range(-1.0, 1.0) * [0.0, 0.1, 1.5][rng.randi() % 3]
		# Fliers that left come back from a new place: a jump, never a way.
		for i in 40:
			if v.get_bullet_transform(i).origin.length() > 900.0:
				var pose := v.get_bullet_transform(i)
				pose.origin = Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))
				v.set_bullet_transform(i, pose, false)
		var before := origins(v)
		entered.clear()
		left.clear()
		step_factory()
		var after := origins(v)
		var now := {
			"circle": zone.shape == BulletZone2D.SHAPE_CIRCLE, "radius": zone.radius, "inner": zone.inner_radius, "arc": deg_to_rad(zone.arc_degrees),
			"half": zone.size * 0.5, "to": zone.global_position, "angle_to": zone.global_rotation,
		}
		now.from = last.get("to", now.to)
		now.angle_from = now.angle_to - angle_difference(last.get("angle_to", now.angle_to), now.angle_to)
		last = now
		for i in 40:
			var r: float = RADIUS * v.get_bullet_transform(i).get_scale().x if zone.count_bullet_size else 0.0
			var where := "seed %d tick %d bullet %d (r %.2f, %s -> %s, zone %s)" % [s, tick, i, r, before[i], after[i], now]
			if inside.has(i):
				var gap := _signed_distance(now, 1.0, after[i]) - r
				if absf(gap) > 0.05 and left.has(i) != (gap > 0.0):
					fail_test("%s: in the zone, gap %.3f now, exited: %s" % [where, gap, left.has(i)])
					return met
				if entered.has(i):
					fail_test("%s: entered twice" % where)
					return met
			else:
				var gap := _closest(now, before[i], after[i]) - r
				# The samples of a far flight are apart: only a sure miss or a
				# sure hit counts.
				var blur: float = 0.05 + (before[i].distance_to(after[i]) + now.from.distance_to(now.to) + absf(now.angle_to - now.angle_from) * now.radius) / SAMPLES
				if (gap < -0.05 and not entered.has(i)) or (gap > blur and entered.has(i)):
					fail_test("%s: closest %.3f, entered: %s" % [where, gap, entered.has(i)])
					return met
				if left.has(i):
					fail_test("%s: left without being in it" % where)
					return met
			if entered.has(i):
				inside[i] = true
				met += 1
			if left.has(i):
				inside.erase(i)
	factory.clear_active_bullets()
	zone.free()
	await idle(1)
	return met


## Seen from a zone that turns, a fast bullet flies a curve: the faster it is
## and the more the zone turns, the farther from the straight line.
func test_a_zone_that_turns_a_little_meets_the_fastest_bullets(turn: float = use_parameters([0.0199, -0.0199, 0.3])) -> void:
	var zone := make_zone(Vector2.ZERO, 0.0, BulletZone2D.RESPONSE_LET_THROUGH)
	zone.shape = BulletZone2D.SHAPE_RECTANGLE
	zone.size = Vector2(20, 100)
	zone.count_bullet_size = false
	var spots := range(400).map(func(i: int) -> Vector2: return Vector2(-490, 35.0 + i * 0.05)) # the edge is at 50
	var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data(H.transforms_at(spots), 0.0))
	var met := {}
	zone.bullets_entered.connect(func(_v: BulletVolley2D, bullets: PackedInt32Array, _at: PackedVector2Array) -> void:
		for i in bullets: met[i] = true)
	step_factory()
	v.all_bullets_set_speed(58800.0)
	zone.rotation = turn
	step_factory()
	var way := {"circle": false, "half": zone.size * 0.5, "from": Vector2.ZERO, "to": Vector2.ZERO, "angle_from": 0.0, "angle_to": turn}
	var wrong: Array[String] = []
	var now := origins(v)
	for i in 400:
		var gap := _closest(way, spots[i], now[i])
		if absf(gap) > 0.1 and met.has(i) != (gap < 0.0):
			wrong.append("y %.2f: %.2f px, met: %s" % [spots[i].y, gap, met.has(i)])
	assert_eq(wrong.size(), 0, "\n".join(wrong.slice(0, 5)))
	assert_between(met.size(), 100, 390, "some fly past it")


func test_a_fast_bullet_never_skips_a_thin_wall() -> void:
	var wall := make_zone(Vector2(500, 0))
	wall.shape = BulletZone2D.SHAPE_RECTANGLE
	wall.size = Vector2(1, 400)
	wall.count_bullet_size = false
	var data := H.make_flight_data([Transform2D(0.0, Vector2(7, 0))], 0.0)
	var v: BulletVolley2D = factory.spawn_volley(data)
	v.all_bullets_set_speed(59000.0) # 983 px in one step
	watch_signals(factory)
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0, "cleared by the wall it jumped over")
	assert_signal_emit_count(factory, "bullets_cleared", 1)


func test_a_wall_that_rushes_over_still_bullets_takes_them_all() -> void:
	var wall := make_zone(Vector2(-300, 0))
	wall.shape = BulletZone2D.SHAPE_RECTANGLE
	wall.size = Vector2(2, 400)
	wall.count_bullet_size = false
	var v: BulletVolley2D = factory.spawn_volley(H.make_still_data(8))
	step_factory()
	assert_eq(v.get_active_bullet_count(), 8, "not there yet")
	wall.position.x = 700.0
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0, "what it passed within one step is gone")


func test_a_wall_that_swings_takes_what_it_swept() -> void:
	var blade := make_zone()
	blade.shape = BulletZone2D.SHAPE_RECTANGLE
	blade.size = Vector2(400, 2)
	blade.count_bullet_size = false
	var spots := H.transforms_at([Vector2.from_angle(0.6) * 150.0, Vector2.from_angle(-0.6) * 150.0, Vector2.from_angle(0.6 + PI) * 190.0])
	var v: BulletVolley2D = factory.spawn_volley(H.make_flight_data(spots, 0.0))
	step_factory()
	assert_eq(v.get_active_bullet_count(), 3)
	blade.rotation = 1.2
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [1], "only the one on the other side is left")


## Inside the tick: the zones noted where the bullets were already.
func test_a_hit_handler_that_teleports_a_bullet_across_a_zone(whole_pose: bool = use_parameters([false, true])) -> void:
	var zone := make_zone(Vector2.ZERO, 50.0)
	watch_signals(zone)
	make_area(Vector2(-400, 0), Vector2(20, 60), 8)
	var d := H.make_flight_data([Transform2D(0.0, Vector2(-500, 0))], 600.0)
	d.bullet_max_collision_count = 0
	var v := factory.spawn_volley(d)
	factory.area_entered.connect(func(_t: Object, volley: BulletVolley2D, i: int) -> void:
		if whole_pose:
			volley.set_bullet_transform(i, Transform2D(0.0, Vector2(500, 0)), false)
		else:
			volley.teleport_bullet(i, Vector2(500, 0)))
	for i in 30:
		await idle(1)
		if origins(v)[0].x > 400.0:
			break
	assert_gt(origins(v)[0].x, 400.0, "the handler put it on the other side")
	assert_eq(v.get_active_bullet_count(), 1)
	assert_signal_emit_count(zone, "bullets_entered", 0)


func test_a_teleported_bullet_did_not_fly_there() -> void:
	make_zone(Vector2(300, 0), 50.0)
	var v: BulletVolley2D = factory.spawn_volley(H.make_still_data(1))
	step_factory()
	v.teleport_bullet(0, Vector2(600, 0))
	step_factory()
	assert_eq(v.get_active_bullet_count(), 1, "a jump over the zone")
	v.set_bullet_transform(0, Transform2D(0.0, Vector2(-100, 0)), false)
	step_factory()
	assert_eq(v.get_active_bullet_count(), 1, "back over it")
	v.teleport_bullet(0, Vector2(300, 0))
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0, "into it counts")


func test_a_zone_that_jumps_did_not_sweep() -> void:
	var zone := make_zone(Vector2(-300, 0), 20.0)
	var v: BulletVolley2D = factory.spawn_volley(H.make_still_data(1))
	step_factory()
	zone.position.x = 300.0
	zone.reset_sweep()
	step_factory()
	assert_eq(v.get_active_bullet_count(), 1, "reset_sweep(): put there, not moved there")
	# Godot tells the node only while the project interpolates.
	get_tree().physics_interpolation = true # (tells every node once itself)
	step_factory()
	zone.position.x = -300.0
	zone.reset_physics_interpolation()
	get_tree().physics_interpolation = false
	step_factory()
	assert_eq(v.get_active_bullet_count(), 1, "reset_physics_interpolation() says the same")
	zone.enabled = false
	step_factory()
	zone.position.x = 300.0
	zone.enabled = true
	step_factory()
	assert_eq(v.get_active_bullet_count(), 1, "nor does the way it went while it was off")
	zone.position.x = -300.0
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0, "a plain move sweeps")
