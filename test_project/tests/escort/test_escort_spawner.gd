extends BlastTest
## Escorts from spawners: the Escorts group of BulletSpawner2D and
## shoot_escorts(): one volley of the other spawner's pattern around every
## bullet, bullets with everything that spawner gives them, escorts of escorts,
## setups that cannot work, and the inspector.


## A spawner whose bullets fly right from one spot.
func _gun(speed := 200.0, bullets := 1) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(bullets, speed, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_LINE, bullets)
	sp.helper_line_spacing = 150.0
	return sp


func _ring(bullets := 5, radius := 40.0, speed := 150.0) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(bullets, speed, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, bullets)
	sp.helper_ring_radius = radius
	return sp


func _escorted(gun: BulletSpawner2D, by: BulletSpawner2D, settings: BulletEscort2D = null) -> void:
	gun.escorts = settings
	gun.escorts_spawner_path = gun.get_path_to(by)
	gun.escorts_enabled = true


func _fired_by(sp: BulletSpawner2D) -> Array:
	var fired: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: fired.append(v))
	return fired


func test_every_bullet_gets_the_pattern_around_it_in_one_volley() -> void:
	var gun := _gun(200.0, 3)
	gun.position = Vector2(100, 50)
	gun.rotation = 0.6
	var ring := _ring()
	ring.position = Vector2(-4000, 3000) # where it stands does not matter
	_escorted(gun, ring)
	var guns := _fired_by(gun)
	var rings := _fired_by(ring)
	assert_true(gun.shoot_once())
	assert_eq([guns.size(), rings.size()], [1, 1])
	var lead: BulletVolley2D = guns[0]
	var v: BulletVolley2D = rings[0]
	assert_eq(v.get_amount_bullets(), 15)
	assert_eq(lead.get_escort_volleys(), [v] as Array[BulletVolley2D])
	for tick in 40:
		for i in 15:
			assert_eq(v.bullet_get_leader(i), i / 5)
			assert_almost_eq(v.get_bullet_transform(i).origin.distance_to(lead.get_bullet_transform(i / 5).origin), 40.0, 0.01)
		step_factory()


## A line never follows its own spawner's rotation: around a bullet it turns.
func test_the_pattern_and_its_offset_turn_with_the_bullet() -> void:
	var gun := _gun()
	gun.helper_line_direction = Vector2.DOWN
	var side := make_spawner(H.make_volley_data(2, 150.0, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_LINE, 2)
	side.helper_line_spacing = 60.0
	var e := BulletEscort2D.new()
	e.spin_speed_degrees = 0.0
	_escorted(gun, side, e)
	var rings := _fired_by(side)
	gun.shoot_once()
	var turned: Array = origins(rings[0])
	e.turn_with_leader = false
	gun.shoot_once()
	var upright: Array = origins(rings[1])
	assert_eq(upright, [Vector2(-30, 0), Vector2(30, 0)])
	for i in 2:
		assert_almost_eq((upright[i] as Vector2).rotated(PI / 2.0), turned[i], Vector2(0.01, 0.01))
	e.turn_with_leader = true
	side.spawn_position_offset = Vector2(10, 5)
	gun.shoot_once()
	assert_almost_eq(origins(rings[2])[1], Vector2(10, 35), Vector2(0.01, 0.01), "a global offset stays")
	side.spawn_position_offset_space = BulletSpawner2D.SPAWN_OFFSET_LOCAL
	gun.shoot_once()
	assert_almost_eq(origins(rings[3])[1], Vector2(-5, 40), Vector2(0.01, 0.01), "a local one turns")
	step_factory(30)
	assert_almost_eq(origins(rings[3])[1] - origins(rings[3])[0], Vector2(0, 60), Vector2(0.01, 0.01))


func test_a_shape_burst_grows_when_the_escorts_leave() -> void:
	var gun := _gun(0.0, 2)
	var burst := make_spawner(H.make_volley_data(4, 200.0, 60.0), BulletSpawner2D.PATTERN_FROM_HELPER_LINE, 4)
	burst.helper_line_spacing = 20.0
	burst.shape_burst_mode = 1
	_escorted(gun, burst)
	var fired := _fired_by(burst)
	gun.shoot_once()
	step_factory(5)
	(fired[0] as BulletVolley2D).leave_escort()
	var speeds: Array = range(8).map(func(i: int) -> float: return snappedf(fired[0].get_bullet_velocity(i).length(), 0.1))
	assert_eq(speeds, [200.0, 66.7, 66.7, 200.0, 200.0, 66.7, 66.7, 200.0], "each its share, around both leaders")


func test_more_escorts_than_a_volley_holds_come_in_several() -> void:
	BulletPatterns2D.set_max_bullets_per_pattern(20)
	var gun := _gun(200.0, 9)
	var ring := _ring(5)
	_escorted(gun, ring)
	var guns := _fired_by(gun)
	var rings := _fired_by(ring)
	gun.shoot_once()
	assert_eq(rings.map(func(v: BulletVolley2D) -> int: return v.get_amount_bullets()), [20, 20, 5])
	var led: Array = []
	for v: BulletVolley2D in rings:
		for i in v.get_amount_bullets():
			led.append(v.bullet_get_leader(i))
	var expected: Array = []
	for k in 45:
		expected.append(k / 5)
	assert_eq(led, expected, "nobody twice, nobody without")
	assert_eq((guns[0] as BulletVolley2D).get_escort_volleys().size(), 3)


func test_escorts_of_escorts() -> void:
	var gun := _gun()
	var ring := _ring(3, 60.0)
	var moons := _ring(2, 15.0)
	_escorted(gun, ring)
	_escorted(ring, moons)
	var rings := _fired_by(ring)
	var small := _fired_by(moons)
	gun.shoot_once()
	assert_eq([rings.size(), small.size()], [1, 1])
	step_factory(30)
	for i in 6:
		assert_almost_eq(small[0].get_bullet_transform(i).origin.distance_to(rings[0].get_bullet_transform(i / 2).origin), 15.0, 0.01)


## What was asked for: an ice shard, five more around it, each of them
## shooting at enemies while it circles the first one it finds.
func test_circling_shards_that_shoot_and_hunt() -> void:
	var gun := _gun(150.0)
	var ring := _ring(5, 40.0)
	var needle := make_spawner(H.make_volley_data(1, 500.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_AIMED, 1)
	needle.helper_aimed_target_group = &"foes"
	var timing := BulletEmitterData2D.new()
	timing.interval_sec = 0.25
	ring.emitter = timing
	ring.emitter_spawner_path = ring.get_path_to(needle)
	ring.emitter_enabled = true
	var e := BulletEscort2D.new()
	e.hunt_group = &"foes"
	e.hunt_range = 150.0
	e.hunt_radius = 70.0
	_escorted(gun, ring, e)
	var foe := make_graze_target(Vector2(300, 60), &"foes")
	var needles := _fired_by(needle)
	var rings := _fired_by(ring)
	assert_true(gun.shoot_once())
	for tick in 150:
		step_factory()
	var v: BulletVolley2D = rings[0]
	for i in 5:
		assert_eq(v.bullet_get_escort_phase(i), BulletEscort2D.PHASE_HUNTING)
		assert_almost_eq(v.get_bullet_transform(i).origin.distance_to(foe.position), 70.0, 0.01)
	assert_eq(needles.size(), 50, "five shards, two and a half seconds, four shots a second")
	for w: BulletVolley2D in needles:
		if w.get_active_bullet_count() == 1:
			var at := w.get_bullet_transform(0).origin
			var way := w.get_bullet_velocity(0)
			assert_lt(absf((foe.position - at).cross(way.normalized())), 1.0, "every needle flies at the foe")


func test_setups_that_cannot_work_say_so_once() -> void:
	var gun := _gun()
	gun.escorts_enabled = true
	var text := "escorts_enabled is on but escorts_spawner_path is empty: the bullets fly without escorts. Point it at a BulletSpawner2D with its shooting off."
	assert_has(gun.get_setup_warnings(), text)
	assert_true(gun.shoot_once())
	expect_warning_sequence(["BulletSpawner2D: " + text])
	gun.shoot_once()
	expect_warning_sequence([])
	gun.escorts_spawner_path = ^"Nobody"
	gun.shoot_once()
	gun.shoot_once()
	expect_warning_sequence(["BulletSpawner2D (%s): escorts_spawner_path does not point at a BulletSpawner2D: the bullets fly without escorts." % gun.name])


func test_a_spawner_never_escorts_itself() -> void:
	var a := _ring(2)
	var b := _ring(2)
	_escorted(a, b)
	_escorted(b, a)
	var fired := _fired_by(b)
	assert_true(a.shoot_once())
	expect_warning_sequence(["BulletSpawner2D (%s): escorts_spawner_path leads back to this spawner (its escorts would get escorts without end): the bullets fly without escorts." % a.name])
	assert_eq(fired, [])
	a.shoot_once()
	expect_warning_sequence([])
	# Also through the other kind of link.
	b.escorts_enabled = false
	b.emitter_spawner_path = b.get_path_to(a)
	b.emitter_enabled = true
	a.escorts_enabled = false
	a.escorts_enabled = true
	a.shoot_once()
	expect_warning_sequence(["BulletSpawner2D (%s): escorts_spawner_path leads back to this spawner (its escorts would get escorts without end): the bullets fly without escorts." % a.name])


func test_shoot_escorts_refuses_what_cannot_lead() -> void:
	var ring := _ring()
	assert_false(ring.shoot_escorts(null))
	expect_error_sequence(["BulletSpawner2D::shoot_escorts: leaders must be a BulletVolley2D with flying bullets, nothing fired."])
	var other: BulletFactory2D = add(BulletFactory2D.new())
	assert_false(ring.shoot_escorts(other.spawn_volley(H.make_volley_data(1))))
	expect_error_sequence(["BulletSpawner2D::shoot_escorts: leaders belongs to another BulletFactory2D than this spawner, nothing fired."])
	var lead := quick_volley(2)
	assert_true(ring.shoot_escorts(lead))
	assert_eq(lead.get_escort_volleys()[0].get_amount_bullets(), 10)
	assert_true(ring.shoot_once(), "an ordinary shot after it is an ordinary shot")
	assert_eq(lead.get_escort_volleys().size(), 1)


func test_handlers_that_take_the_leaders_away() -> void:
	var gun := _gun()
	var ring := _ring()
	_escorted(gun, ring)
	var fired := _fired_by(ring)
	var clear := func(v: BulletVolley2D, _n: int) -> void: v.disable_bullet(0)
	gun.volley_fired.connect(clear)
	assert_true(gun.shoot_once())
	assert_eq(fired.size(), 0, "nobody to escort")
	gun.volley_fired.disconnect(clear)
	ring.pre_shoot.connect(func(_v: BulletVolley2D, _n: int) -> void: gun.clear_active_bullets())
	assert_true(gun.shoot_once())
	await idle(2)
	pass_test("no crash, books checked after the test")


func test_freed_in_the_middle() -> void:
	for who in ["gun", "ring"]:
		var gun := _gun()
		var ring := _ring()
		_escorted(gun, ring)
		var victim: Node = gun if who == "gun" else ring
		ring.volley_fired.connect(func(_v: BulletVolley2D, _n: int) -> void: victim.queue_free())
		assert_true(gun.shoot_once())
		await idle(3)
		assert_false(is_instance_valid(victim))
		assert_gt(factory.get_active_bullet_count(), 0, "their bullets fly on")
		factory.reset()
		await idle(1)


func test_escorts_of_emitted_and_late_shots_and_lists() -> void:
	var gun := _gun()
	var ring := _ring(2)
	_escorted(gun, ring)
	var fired := _fired_by(ring)
	gun.shoot_from(Transform2D(0.0, Vector2(500, 500)))
	gun.shoot_late(0.01)
	gun.set_shooting_enabled(true)
	gun.shoot_interval_sec = 0.1
	await idle(20)
	gun.set_shooting_enabled(false)
	assert_gte(fired.size(), 4)
	for v: BulletVolley2D in fired:
		assert_not_null(v.get_escorted_volley())


func test_a_muzzle_offset_and_despawn_bounds() -> void:
	factory.despawn_bounds_enabled = true
	factory.despawn_bounds_rect = Rect2(-100, -100, 1000, 200)
	var gun := _gun(0.0)
	var ring := _ring(4, 150.0)
	ring.spawn_position_offset = Vector2(0, 30)
	_escorted(gun, ring)
	var fired := _fired_by(ring)
	gun.position = Vector2(0, 95)
	assert_true(gun.shoot_once())
	step_factory(30)
	assert_eq(fired[0].get_active_bullet_count(), 4, "outside the bounds, with their leader")


func test_the_inspector_shows_what_matters() -> void:
	var gun := _gun()
	assert_true(is_editor_visible(gun, "escorts_enabled"))
	assert_false(is_editor_visible(gun, "escorts"))
	gun.escorts_enabled = true
	assert_true(is_editor_visible(gun, "escorts"))
	assert_true(is_editor_visible(gun, "escorts_spawner_path"))
	var e := BulletEscort2D.new()
	assert_false(is_editor_visible(e, "hunt_range"))
	e.hunt_group = &"foes"
	assert_true(is_editor_visible(e, "hunt_range"))
	assert_true(is_editor_visible(e, "leash_range"))
	e.hunt_style = BulletEscort2D.HUNT_DIVE
	assert_true(is_editor_visible(e, "hunt_range"))
	assert_false(is_editor_visible(e, "leash_range"))
	assert_true(is_editor_visible(e, "turn_speed_degrees"))
	e.turn_with_leader = false
	assert_false(is_editor_visible(e, "turn_speed_degrees"))
