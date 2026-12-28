extends BlastTest
## The plugin's physics queries (laser hits and walls, continuous collision,
## sound occlusion) never lose a target behind the plugin's own bullets.
## Godot hands a space query at most 2048 shapes its box touches (a ray: its
## line), picked BEFORE the collision mask, and max_results counts bullet
## areas too: a screen full of bullets used to make lasers miss everything.

const CROWD := 2600 # past Godot's 2048 shapes per query


## `count` still bullets at the given points (cycled), on `layer_bits`,
## hitting nothing.
func _cloud(count: int, points: PackedVector2Array, layer_bits: int) -> BulletVolley2D:
	var d := H.make_still_data(count)
	var poses: Array[Transform2D] = []
	for i in count:
		poses.append(Transform2D(0.0, points[i % points.size()]))
	d.transforms = poses
	d.collision_layer = layer_bits
	d.collision_mask = 0
	return factory.spawn_volley(d)


## Points spread over a square, none closer than `clearance` to its diagonal.
func _spread(side: float, clearance: float, count: int) -> PackedVector2Array:
	var out := PackedVector2Array()
	var i := 0
	while out.size() < count:
		var p := Vector2(fposmod(i * 37.7, side), fposmod(i * 91.3, side))
		i += 1
		if absf(p.x - p.y) > clearance * 1.5:
			out.append(p)
	return out


func _line(from: Vector2, to: Vector2, count: int) -> PackedVector2Array:
	var out := PackedVector2Array()
	for i in count:
		out.append(from.lerp(to, float(i) / float(count)))
	return out


func _fire(data: LaserData2D, angle := 0.0) -> LaserVolley2D:
	var t: Array[Transform2D] = [Transform2D(angle, Vector2.ZERO)]
	return factory.spawn_laser(data, t)


## The names laser_hit reports, in order.
func _laser_hits() -> Array:
	var hits: Array = []
	factory.laser_hit.connect(func(t: Object, _l: LaserVolley2D, _i: int, _p: Vector2) -> void: hits.append(str(t.name)))
	return hits


## A moving wall (AnimatableBody2D): Godot looks at moving bodies last, after
## every bullet.
func _moving_wall(pos: Vector2, size: Vector2, layer_bits: int) -> void:
	var wall := AnimatableBody2D.new()
	wall.position = pos
	wall.collision_layer = layer_bits
	var col := CollisionShape2D.new()
	var box := RectangleShape2D.new()
	box.size = size
	col.shape = box
	wall.add_child(col)
	add(wall)


func _named(node: Node, n: String) -> Node:
	node.name = n
	return node


func test_a_default_laser_hits_through_bullets_on_its_own_layer(count: int = use_parameters([0, 33, 400])) -> void:
	_named(make_area(Vector2(300, 0), Vector2(20, 20), 1), "Enemy")
	if count > 0:
		_cloud(count, _line(Vector2(40, 0), Vector2(390, 0), count), 1) # a bullet's default layer
	await idle(2)
	var hits := _laser_hits()
	var d := H.make_laser()
	d.collision_mask = LaserData2D.new().collision_mask # the default
	_fire(d)
	step_factory(1)
	assert_eq(hits, ["Enemy"], "%d bullets in the beam never use up max_hits_per_beam" % count)


func test_a_diagonal_laser_hits_across_a_screen_full_of_bullets(count: int = use_parameters([0, CROWD, 6000])) -> void:
	_named(make_area(Vector2(200, 200), Vector2(40, 40)), "Near")
	_named(make_wall(Vector2(700, 700), Vector2(40, 40)), "Far")
	if count > 0:
		_cloud(count, _spread(1000.0, 60.0, count), 2)
	await idle(2)
	var hits := _laser_hits()
	_fire(H.make_laser(0.0, 0.0, 1.0, 0.0, 1400.0), PI / 4.0)
	step_factory(1)
	assert_eq(hits, ["Near", "Far"], "bullets on another layer hide nothing (%d of them)" % count)


## The bullets are counted once per sweep: the ones a handler spawns later in
## the same sweep, before the lasers tick, count too.
func test_a_laser_hits_across_bullets_spawned_in_the_same_sweep(count: int = use_parameters([0, CROWD, 6000])) -> void:
	_named(make_area(Vector2(200, 200), Vector2(40, 40)), "Near")
	_named(make_wall(Vector2(700, 700), Vector2(40, 40)), "Far")
	var fast := H.make_volley_data(1, 9000.0, 5.0)
	fast.transforms = [Transform2D(0.0, Vector2(-9000, -3000))]
	fast.continuous_collision = true # its query counts first
	factory.spawn_volley(fast)
	var spent := H.make_volley_data(1, 0.0, 0.1)
	spent.transforms = [Transform2D(0.0, Vector2(-3000, 0))]
	spent.is_life_time_over_signal_enabled = true
	factory.spawn_volley(spent)
	var laser := _fire(H.make_laser(0.0, 0.0, 5.0, 0.0, 1400.0), PI) # at nothing
	var hits := _laser_hits()
	var turned := [false]
	factory.life_time_over.connect(func(_v: BulletVolley2D, _indexes: Array) -> void:
		if count > 0:
			_cloud(count, _spread(1000.0, 60.0, count), 2)
		laser.set_beam_angle(0, PI / 4.0)
		turned[0] = true)
	for i in 12:
		await idle(1)
		if turned[0]:
			break
	assert_eq(hits, ["Near", "Far"], "%d new bullets hide nothing" % count)


func test_a_wall_stops_a_beam_behind_a_line_of_bullets(count: int = use_parameters([0, CROWD])) -> void:
	if count > 0:
		_cloud(count, _line(Vector2(20, 0), Vector2(470, 0), count), 2)
	_moving_wall(Vector2(500, 0), Vector2(20, 100), 8)
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 1.0, 0.0, 900.0)
	d.wall_mask = 8
	var l := _fire(d)
	step_factory(1)
	var points: PackedVector2Array = l.get_beam_points(0)
	assert_eq(points.size(), 2, "one straight piece")
	assert_almost_eq(points[1].x, 490.0, 0.01, "cut at the wall's face behind %d bullets" % count)


## Hitboxes that reach far past their centers crowd a line and a box all the same.
func test_a_beam_sees_past_thousands_of_huge_hitboxes() -> void:
	var d := H.make_still_data(CROWD)
	d.transforms = range(CROWD).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(i, 0)))
	d.collision_shape = H.make_circle_shape(900.0)
	d.collision_layer = 2
	d.collision_mask = 0
	factory.spawn_volley(d)
	_moving_wall(Vector2(1300, 0), Vector2(20, 100), 8)
	_moving_wall(Vector2(1200, 0), Vector2(20, 100), 4)
	await idle(2)
	var hits := [0]
	factory.laser_hit.connect(func(_t: Object, _l: LaserVolley2D, _i: int, _p: Vector2) -> void: hits[0] += 1)
	var beam := H.make_laser(0.0, 0.0, 1.0, 0.0, 2600.0)
	beam.wall_mask = 8
	var l := _fire(beam)
	step_factory(1)
	assert_almost_eq(l.get_beam_points(0)[1].x, 1290.0, 0.01, "cut at the wall's face")
	assert_eq(hits[0], 1, "the target in front of it is hit")


func test_a_reflecting_beam_keeps_its_corners_in_a_crowd(count: int = use_parameters([0, CROWD])) -> void:
	if count > 0:
		_cloud(count, _line(Vector2(10, 10), Vector2(470, 470), count), 2)
	_moving_wall(Vector2(500, 0), Vector2(20, 1400), 8)
	_named(make_area(Vector2(290, 690), Vector2(30, 30)), "AfterTheBounce")
	await idle(2)
	var hits := _laser_hits()
	var d := H.make_laser(0.0, 0.0, 1.0, 0.0, 1300.0)
	d.wall_mask = 8
	d.reflections = 1
	var l := _fire(d, PI / 4.0)
	step_factory(1)
	var points: PackedVector2Array = l.get_beam_points(0)
	assert_eq(points.size(), 3, "muzzle, wall, tip")
	assert_almost_eq(points[1], Vector2(490, 490), Vector2(0.05, 0.05), "the corner sits on the wall")
	assert_eq(hits, ["AfterTheBounce"], "the reflected piece hits")


func test_a_curvy_body_hits_inside_a_crowd(count: int = use_parameters([0, CROWD])) -> void:
	if count > 0:
		_cloud(count, _line(Vector2(200, -90), Vector2(200, 90), count), 2)
	_named(make_area(Vector2(200, 0), Vector2(20, 200)), "Enemy")
	await idle(2)
	var hits := _laser_hits()
	var d := H.make_laser(0.0, 0.0, 4.0, 0.0, 200.0)
	d.type = LaserData2D.LASER_CURVY
	d.speed = 300.0
	d.wave_amplitude = 30.0
	d.wave_frequency = 2.0
	_fire(d)
	step_factory(60)
	assert_eq(hits, ["Enemy"], "the grouped query sees the target through %d bullets" % count)


func test_a_split_query_still_reports_at_most_max_hits_per_beam() -> void:
	for i in 6:
		make_area(Vector2(100 + 130 * i, 100 + 130 * i), Vector2(30, 30))
	_cloud(CROWD, _spread(1000.0, 60.0, CROWD), 2)
	await idle(2)
	var hits := _laser_hits()
	var d := H.make_laser(0.0, 0.0, 1.0, 0.0, 1400.0)
	d.max_hits_per_beam = 4
	_fire(d, PI / 4.0)
	step_factory(1)
	assert_eq(hits.size(), 4, "max_hits_per_beam of 4 holds however many queries the segment took")


## One 4 px bullet from (0, 0) along +x at 200 px per tick, mask layer 3.
func _fast_shot() -> BulletVolley2D:
	var d := H.make_volley_data(1, 12000.0, 5.0)
	d.transforms = [Transform2D(0.0, Vector2.ZERO)]
	d.collision_shape = H.make_circle_shape(4.0)
	d.set_collision_mask_from_array([3])
	d.bullet_max_collision_count = 1
	d.continuous_collision = true
	for sp in d.all_bullet_speed_data:
		(sp as BulletSpeedData2D).max_speed = 100000.0
	return factory.spawn_volley(d)


func _bullet_hits() -> Array:
	var hits: Array = []
	factory.area_entered.connect(func(target: Object, _v: BulletVolley2D, _i: int) -> void: hits.append(str(target.name)))
	return hits


func test_a_fast_bullet_never_tunnels_behind_other_bullets(crowd: Array = use_parameters([[0, 4], [40, 4], [400, 4], [CROWD, 2]])) -> void:
	_named(make_area(Vector2(300, 0), Vector2(8, 60)), "Thin")
	var count: int = crowd[0]
	if count > 0:
		_cloud(count, _line(Vector2(210, 0), Vector2(390, 0), count), crowd[1])
	await idle(2)
	var hits := _bullet_hits()
	_fast_shot()
	await idle(8)
	assert_eq(hits, ["Thin"], "%d bullets on layer value %d hide nothing" % crowd)


func test_a_fast_bullet_stops_at_the_first_of_many_targets() -> void:
	for i in 60:
		_named(make_area(Vector2(320 + i, 0), Vector2(2, 60)), "Behind%d" % i)
	_named(make_area(Vector2(230, 0), Vector2(4, 60)), "First")
	await idle(2)
	var hits := _bullet_hits()
	_fast_shot()
	await idle(8)
	assert_eq(hits, ["First"], "61 targets in one step: the nearest one stops it")


func test_a_beam_tip_on_a_target_shows_its_impact_in_a_crowd(count: int = use_parameters([0, 400])) -> void:
	make_area(Vector2(400, 0), Vector2(40, 40), 1)
	if count > 0:
		_cloud(count, _line(Vector2(380, 0), Vector2(410, 0), count), 1)
	await idle(2)
	var d := H.make_laser()
	d.collision_mask = 1
	var l := _fire(d)
	step_factory(1)
	assert_true(l.is_beam_tip_hitting(0), "the tip rests on the target among %d bullets" % count)


func test_a_wall_muffles_a_sound_behind_a_line_of_bullets(count: int = use_parameters([0, CROWD])) -> void:
	godot_listener_at(Vector2.ZERO)
	if count > 0:
		_cloud(count, _line(Vector2(10, 0), Vector2(430, 0), count), 2)
	_moving_wall(Vector2(450, 0), Vector2(20, 400), 4)
	await physics(2)
	var s := H.make_sound(BulletSoundData2D.SOUND_ON_SHOT)
	s.volume_db = -6.0
	s.occlusion_mask = 4
	s.occlusion_db = 6.0
	assert_true(factory.play_sound(s, Vector2(500, 0)), "offer accepted")
	await physics(2)
	assert_almost_eq(float((busy_voices()[0] as Dictionary)["volume_db"]), -12.0, 0.05, "muffled behind %d bullets" % count)
	factory.stop_sounds()
	await idle(1)


## Bullets as large as a map (`reach` px) or with a few of them light years
## away: no cut makes a query meet fewer of them, so none is looked for (a beam
## was once cut into billions of 16 px pieces).
func _hopeless_crowd(kind: String) -> void:
	var data := H.make_still_data(1500)
	var poses: Array[Transform2D] = []
	for i in 1500:
		poses.append(Transform2D(0.0, Vector2(fposmod(i * 7.3, 300.0), fposmod(i * 3.7, 300.0) - 150.0)))
	data.collision_layer = 1
	data.collision_mask = 0
	if kind == "huge":
		var shape := CircleShape2D.new()
		shape.radius = 1.0e9
		data.collision_shape = shape
		for i in range(0, 1500, 2):
			poses[i].origin.y = 1.0e9 # these end right along the x axis
	data.transforms = poses
	factory.spawn_volley(data)
	if kind == "far":
		var points := PackedVector2Array()
		for i in 5000:
			points.append(Vector2.from_angle(i * 0.7) * i * 2.0e8)
		_cloud(5000, points, 1)


func test_a_crowd_no_cut_can_thin_out_never_freezes_a_laser(kind: String = use_parameters(["huge", "far"])) -> void:
	make_wall(Vector2(1.0e6, 0), Vector2(20, 400), 16)
	_named(make_area(Vector2(200, 0), Vector2(20, 60)), "Enemy")
	_hopeless_crowd(kind)
	await idle(2)
	var hits := _laser_hits()
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 1.0e7)
	d.collision_mask = 4
	d.wall_mask = 16
	var laser := _fire(d)
	var start := work_msec()
	step_factory(3)
	assert_lt(work_msec() - start, time_budget_ms(300), "three ticks of a beam 10000 screens long")
	assert_eq(hits, ["Enemy"], "and it hits what stands on it")
	assert_almost_eq(laser.get_beam_points(0)[-1].x, 1.0e6 - 10.0, 1.0, "up to the wall")


func test_a_crowd_no_cut_can_thin_out_never_freezes_a_chain(kind: String = use_parameters(["huge", "far"])) -> void:
	_named(make_area(Vector2(200, 0), Vector2(20, 60)), "A")
	_named(make_area(Vector2(200, 5000), Vector2(20, 60)), "B")
	_hopeless_crowd(kind)
	await idle(2)
	var hits := _laser_hits()
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 400.0)
	d.chain_jumps = 1
	d.chain_range = 1.0e6
	_fire(d)
	var start := work_msec()
	step_factory(2)
	assert_lt(work_msec() - start, time_budget_ms(300), "a jump over a range of 1000 screens")
	assert_eq(hits, ["A", "B"], "to the next target")
