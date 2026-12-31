extends BlastTest
## Y-Sorting against a crowd: what is painted over what when enemies are spawned
## on top of bullets, bullets on top of enemies and of each other, at the same
## height, later, moved, killed and replaced; and that everything that rides on a
## bullet or comes out of it (attachments, effects, bursts, afterglow, lasers,
## pickups) stands in the row it belongs to.

const PLACE := Vector2(300, 200)

var world: Node2D
var probe: YSortProbe


func before_each() -> void:
	await super()
	world = Node2D.new()
	world.y_sort_enabled = true
	add(world)
	probe = YSortProbe.new(factory, world)
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_bullets = true


func after_each() -> void:
	if is_instance_valid(factory):
		factory.y_sort_bullets = false # a freed world is no missing one
	await super()


func _foe(at: Vector2) -> Node2D:
	var foe := Node2D.new()
	foe.position = at
	world.add_child(foe)
	return foe


func _at(points: Array, change := Callable()) -> BulletVolley2D:
	var d := H.make_volley_data(points.size(), 0.0, 60.0)
	d.transforms = H.transforms_at(points)
	if change.is_valid():
		change.call(d)
	return factory.spawn_volley(d)


func _speed(px_per_sec: float) -> Array[BulletSpeedData2D]:
	return [H.make_speed(px_per_sec)]


func _colored(points: Array, color: Color) -> BulletVolley2D:
	return _at(points, func(d: BulletVolleyData2D) -> void:
		d.use_bullet_colors = true
		d.tile_bullet_colors = true
		d.bullet_colors = PackedColorArray([color]))


func _is(who: Node) -> Callable:
	return func(one: Dictionary) -> bool: return is_same(one.who, who)


func _bullet_at(at: Vector2) -> Callable:
	return func(one: Dictionary) -> bool: return one.kind == YSortProbe.Kind.BULLET and (one.at as Vector2).distance_to(at) < 0.01


func _of(kind: int) -> Callable:
	return func(one: Dictionary) -> bool: return one.kind == kind


## The colors of everything at this place, bottom to top.
func _colors_at(at: Vector2) -> Array:
	return probe.painted().filter(_bullet_at(at)).map(func(one: Dictionary) -> Color: return one.color)


# ---- Bullets and enemies ----


## Whatever height an enemy stands at: a bullet on the same spot is over it.
func test_a_bullet_on_the_spot_of_an_enemy_is_over_it() -> void:
	for step: float in [1.0, 8.0, 13.5]:
		factory.y_sort_step = step
		var spots := []
		for i in 80:
			spots.append(Vector2(i * 30, i * 0.37 - 9.0))
		var foes := spots.map(_foe)
		var v := _at(spots)
		await idle(2)
		var painting := probe.painted()
		var under := []
		for i in spots.size():
			if YSortProbe.place_of(painting, _bullet_at(spots[i])) < YSortProbe.place_of(painting, _is(foes[i])):
				under.append(spots[i].y)
		assert_eq(under, [], "rows of %.1f px: heights at which the bullet is hidden by the enemy" % step)
		v.free()
		for foe: Node2D in foes:
			foe.free()


## Nothing is on the wrong side of an enemy by more than a step.
func test_the_order_is_never_off_by_more_than_a_step() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	var spots := []
	for i in 150:
		spots.append(Vector2(i, rng.randf_range(-120, 120)))
	_at(spots)
	var foes := []
	for i in 40:
		foes.append(_foe(Vector2(-i - 1, rng.randf_range(-120, 120))))
	await idle(2)
	var painting := probe.painted()
	var place := {}
	for i in painting.size():
		place[painting[i].who if painting[i].kind == -1 else roundi((painting[i].at as Vector2).x)] = i
	var wrong := []
	for foe: Node2D in foes:
		for i in spots.size():
			var ahead: float = spots[i].y - foe.position.y
			if ahead >= 0.0 and place[i] < place[foe] or ahead < -factory.y_sort_step - 1.0 and place[i] > place[foe]:
				wrong.append([ahead, place[i], place[foe]])
	assert_eq(wrong, [], "150 bullets among 40 enemies")


## The order at one and the same height does not depend on who came first.
func test_enemies_spawned_on_top_of_a_bullet_later_do_not_hide_it() -> void:
	var before := _foe(PLACE)
	_at([PLACE])
	await idle(2)
	var foes := [before]
	for i in 30: # a wave comes out of the ground at the bullet's place
		foes.append(_foe(PLACE))
		await idle(1)
		var painting := probe.painted()
		var bullet := YSortProbe.place_of(painting, _bullet_at(PLACE))
		assert_eq(bullet, foes.size(), "over all %d" % foes.size())
	world.move_child(before, -1) # "bring to front"
	var painting := probe.painted()
	assert_eq(YSortProbe.place_of(painting, _bullet_at(PLACE)), foes.size(), "also over one that was moved to the front")
	before.z_index = 1
	painting = probe.painted()
	assert_gt(YSortProbe.place_of(painting, _is(before)), YSortProbe.place_of(painting, _bullet_at(PLACE)), "a z index goes over everything")


func test_an_enemy_walking_past_a_bullet_changes_sides_once() -> void:
	_at([PLACE])
	var foe := _foe(PLACE - Vector2(0, 40))
	await idle(2)
	var over := []
	for i in 160:
		foe.position.y += 0.5
		await idle(1)
		var painting := probe.painted()
		var bullet_over := YSortProbe.place_of(painting, _bullet_at(PLACE)) > YSortProbe.place_of(painting, _is(foe))
		if over.is_empty() or over.back() != bullet_over:
			over.append(bullet_over)
	assert_eq(over, [true, false], "behind the bullet, then before it, no flicker in between")


## A bullet that flies on through an enemy's height: the same.
func test_a_bullet_flying_past_an_enemy_changes_sides_once() -> void:
	var d := H.make_volley_data(1, 90.0, 60.0)
	d.transforms = [Transform2D(PI / 2, PLACE - Vector2(0, 40))]
	var v := factory.spawn_volley(d)
	var foe := _foe(PLACE)
	var over := []
	for i in 60:
		await idle(1)
		var painting := probe.painted()
		var bullet_over := YSortProbe.place_of(painting, _bullet_at(v.get_bullet_transform(0).origin)) > YSortProbe.place_of(painting, _is(foe))
		if over.is_empty() or over.back() != bullet_over:
			over.append(bullet_over)
	assert_eq(over, [false, true], "over it once it is before it")


## The enemy dies of the bullet and another one stands there in the same frame.
func test_an_enemy_killed_and_replaced_inside_its_hit() -> void:
	var walls := []
	var spawn := func() -> void:
		var wall := make_wall(PLACE + Vector2(60, 0), Vector2(20, 20))
		wall.reparent(world)
		walls.append(wall)
	spawn.call()
	await idle(2)
	factory.body_entered.connect(func(body: Node2D, _volley: BulletVolley2D, _index: int) -> void:
		body.queue_free()
		spawn.call())
	var v := _at([PLACE, PLACE + Vector2(0, 4)], func(d: BulletVolleyData2D) -> void:
		d.collision_mask = 4
		d.monitorable = true
		d.bullet_max_collision_count = 0
		d.all_bullet_speed_data = _speed(600.0))
	for i in 30:
		await idle(1)
		assert_eq(probe.problems([v]), [], "frame %d" % i)
	assert_gt(walls.size(), 1, "it was hit")


func test_enemies_in_groups_of_their_own() -> void:
	var group := Node2D.new() # a spawner node that sorts its children too
	group.y_sort_enabled = true
	group.position = Vector2(0, 1000)
	world.add_child(group)
	var foe := Node2D.new()
	group.add_child(foe)
	foe.global_position = PLACE
	_at([PLACE - Vector2(0, 20), PLACE, PLACE + Vector2(0, 20)])
	await idle(2)
	var painting := probe.painted()
	var places := [_bullet_at(PLACE - Vector2(0, 20)), _is(foe), _bullet_at(PLACE), _bullet_at(PLACE + Vector2(0, 20))].map(func(pick: Callable) -> int: return YSortProbe.place_of(painting, pick))
	var sorted := places.duplicate()
	sorted.sort()
	assert_eq(places, sorted, "between them, wherever the group stands")


# ---- Bullets and bullets ----


func test_new_bullets_come_on_top_of_old_ones() -> void:
	var colors := [Color.RED, Color.GREEN, Color.BLUE, Color.YELLOW]
	var volleys := colors.map(func(c: Color) -> BulletVolley2D: return _colored([PLACE], c))
	await idle(2)
	assert_eq(_colors_at(PLACE), colors, "the newest on top")
	(volleys[0] as BulletVolley2D).free()
	await idle(2)
	assert_eq(_colors_at(PLACE), colors.slice(1), "one goes, the others stay as they were")
	(volleys[2] as BulletVolley2D).disable_bullet(0)
	await idle(2)
	assert_eq(_colors_at(PLACE), [Color.GREEN, Color.YELLOW], "also when it dies")
	_colored([PLACE], Color.CYAN) # out of the pool, an old node
	await idle(2)
	assert_eq(_colors_at(PLACE), [Color.GREEN, Color.YELLOW, Color.CYAN], "a used volley is a new one too")


func test_bullets_of_a_volley_keep_their_order_when_others_die() -> void:
	var colors := PackedColorArray()
	for i in 12:
		colors.append(Color.from_hsv(i / 12.0, 1, 1))
	var spots := []
	spots.resize(12)
	spots.fill(PLACE)
	var v := _at(spots, func(d: BulletVolleyData2D) -> void:
		d.use_bullet_colors = true
		d.bullet_colors = colors)
	await idle(2)
	var left := Array(colors).map(func(c: Color) -> Color: return c.srgb_to_linear()) # HDR 2D is on
	var drawn := left.duplicate()
	assert_eq(_colors_at(PLACE), left, "by their index")
	for i: int in [0, 5, 3, 11]:
		v.disable_bullet(i)
		left.erase(drawn[i])
		await idle(1)
		assert_eq(_colors_at(PLACE), left, "bullet %d is gone" % i)
	v.enable_bullet(3)
	left.insert(2, drawn[3])
	await idle(2)
	assert_eq(_colors_at(PLACE), left, "one is back in its place")


func test_a_pile_of_bullets_and_enemies() -> void:
	var foes := []
	for i in 40:
		foes.append(_foe(PLACE + Vector2(0, i % 5)))
		_at([PLACE + Vector2(0, i % 5), PLACE + Vector2(0, (i + 2) % 5)], func(d: BulletVolleyData2D) -> void:
			d.texture = H.make_texture(4 + i % 3))
	await idle(2)
	var painting := probe.painted()
	assert_eq(painting.size(), 120, "everyone is there")
	for height in 5:
		var highest_foe := -1
		var lowest_bullet := painting.size()
		for i in painting.size():
			if is_equal_approx((painting[i].at as Vector2).y, PLACE.y + height):
				if painting[i].kind == -1:
					highest_foe = maxi(highest_foe, i)
				else:
					lowest_bullet = mini(lowest_bullet, i)
		assert_gt(lowest_bullet, highest_foe, "every bullet over every enemy at its height (%d)" % height)


# ---- What rides on a bullet ----


func _riding(points: Array, change := Callable()) -> BulletVolley2D:
	return _at(points, func(d: BulletVolleyData2D) -> void:
		d.shared_bullet_attachment = make_probe_scene()
		if change.is_valid():
			change.call(d))


## NAN: like any other node.
func _sorted_at(node: BulletAttachment2D) -> float:
	factory.debug_get_y_sort_stats() # drawn like the next frame would
	return node.debug_get_y_sort_y()


func _seat_problems(v: BulletVolley2D, step := 8.0) -> Array:
	var out := []
	for i in v.get_amount_bullets():
		var node := v.bullet_get_attachment(i)
		if node == null or not v.is_bullet_status_enabled(i):
			continue
		var height := probe.height_of(v.get_bullet_drawn_transform(i).origin) + v.y_sort_offset + float(node.y_sort_offset)
		if not YSortProbe.fits(_sorted_at(node), height, step):
			out.append("the attachment of bullet %d is sorted at %.2f, not %.2f" % [i, _sorted_at(node), height])
	return out


func test_attachments_stand_in_the_row_of_their_bullet() -> void:
	var v := _riding([PLACE, PLACE + Vector2(0, 100)], func(d: BulletVolleyData2D) -> void:
		d.shared_bullet_attachment_offset = Vector2(0, -30)
		d.all_bullet_speed_data = _speed(300.0))
	v.set_bullet_direction(1, Vector2.UP)
	var foe := _foe(PLACE + Vector2(0, 1))
	for i in 40:
		await idle(1)
		assert_eq(_seat_problems(v), [], "frame %d" % i)
	v.teleport_bullet(0, PLACE)
	await idle(2)
	var painting := probe.painted()
	var here := YSortProbe.place_of(painting, _is(v.bullet_get_attachment(0)))
	assert_gt(here, YSortProbe.place_of(painting, _bullet_at(v.get_bullet_transform(0).origin)), "over its bullet")
	assert_gt(here, YSortProbe.place_of(painting, _is(foe)), "and over the enemy it is at, though it hangs 30 px above")
	v.bullet_get_attachment(0).y_sort_offset = -60.0
	await idle(1)
	assert_eq(_seat_problems(v), [], "moved back by its own offset")
	assert_lt(YSortProbe.place_of(probe.painted(), _is(v.bullet_get_attachment(0))), YSortProbe.place_of(probe.painted(), _is(foe)), "behind the enemy now")
	v.bullet_get_attachment(0).y_sort_offset = NAN
	expect_error_sequence(["BulletAttachment2D: y_sort_offset must be finite, keeping the old value."])


func test_attachments_come_and_go_with_the_pool() -> void:
	var scene := make_probe_scene()
	for life in 4:
		var v := _at([PLACE + Vector2(0, life * 50), PLACE - Vector2(0, life * 50)], func(d: BulletVolleyData2D) -> void:
			d.shared_bullet_attachment = scene)
		await idle(2)
		assert_eq(_seat_problems(v), [], "life %d" % life)
		assert_eq(probe.painted().filter(_of(YSortProbe.Kind.ATTACHMENT)).size(), 2, "both are there")
		factory.clear_active_bullets()
		await idle(2)


func test_an_attachment_taken_off_is_an_ordinary_node_again() -> void:
	var v := _riding([PLACE, PLACE + Vector2(0, 50)])
	v.is_attachments_auto_pooling_enabled = false
	await idle(2)
	var node := v.bullet_get_attachment(0)
	v.bullet_set_attachment_to_null(0)
	await idle(2)
	if is_instance_valid(node):
		assert_true(is_nan(_sorted_at(node)), "sorted no more")
	assert_eq(_seat_problems(v), [], "the other one still is")
	factory.y_sort_bullets = false
	await idle(2)
	assert_true(is_nan(_sorted_at(v.bullet_get_attachment(1))), "nor is any with the switch off")
	factory.y_sort_bullets = true
	await idle(2)
	assert_eq(_seat_problems(v), [], "on again")


## A script may do anything with the node that rides on a bullet.
func test_an_attachment_a_script_moves_around() -> void:
	var v := _riding([PLACE, PLACE + Vector2(0, 50), PLACE + Vector2(0, 90)])
	await idle(2)
	var boat := Node2D.new()
	boat.position = Vector2(40, 40)
	add(boat)
	var node := v.bullet_get_attachment(0)
	node.reparent(boat)
	await idle(2)
	assert_true(is_nan(_sorted_at(node)), "a child of another node is drawn with that node")
	node.reparent(factory.get_node(^"BulletAttachmentsContainer"))
	await idle(2)
	assert_eq(_seat_problems(v), [], "back where it was")
	v.bullet_get_attachment(1).top_level = true
	await idle(2)
	assert_true(is_nan(_sorted_at(v.bullet_get_attachment(1))), "one that stands alone does")
	v.bullet_get_attachment(1).top_level = false
	await idle(2)
	assert_eq(_seat_problems(v), [], "and joins them again")
	v.bullet_get_attachment(2).free()
	await idle(2)
	assert_eq(probe.painted().filter(_of(YSortProbe.Kind.ATTACHMENT)).size(), 2, "one is gone")
	world.free()
	await idle(2)
	expect_warning_sequence(["BulletFactory2D: y_sort_bullets is on but y_sort_root ("])
	assert_true(is_nan(_sorted_at(v.bullet_get_attachment(0))), "nowhere to sort")


# ---- What comes out of a bullet ----


func _spark(z := 1) -> EffectLayerData2D:
	var layer := H.make_effect_layer(EffectLayerData2D.EFFECT_ON_CLEAR, 3)
	layer.z_index = z
	return layer


func test_effects_stand_where_they_were_thrown() -> void:
	var layer := _spark()
	layer.offset = Vector2(0, -50)
	var foe := _foe(PLACE)
	var v := _at([PLACE, PLACE + Vector2(0, 33)], func(d: BulletVolleyData2D) -> void:
		d.effect_layers = [layer] as Array[EffectLayerData2D]
		d.y_sort_offset = 5.0)
	await idle(2)
	v.clear_bullet(0)
	v.clear_bullet(1)
	await idle(2)
	var sparks := probe.drawn(YSortProbe.Kind.EFFECT)
	assert_eq(sparks.map(func(one: Array) -> Vector2: return (one[0] as Transform2D).origin), [PLACE - Vector2(0, 50), PLACE - Vector2(0, 17)], "drawn at the layer's offset")
	for i in 2:
		assert_true(YSortProbe.fits(sparks[i][1], PLACE.y + i * 33 + 5.0, 8.0), "sorted at the bullet: %.1f" % sparks[i][1])
		assert_eq(sparks[i][3].z_index, 0, "its z index counts within its row")
	assert_gt(YSortProbe.place_of(probe.painted(), _of(YSortProbe.Kind.EFFECT)), YSortProbe.place_of(probe.painted(), _is(foe)), "over the enemy it hit")
	_foe(PLACE + Vector2(0, 20))
	var painting := probe.painted()
	assert_lt(YSortProbe.place_of(painting, _of(YSortProbe.Kind.EFFECT)), painting.size() - 2, "behind who stands before it")
	await idle(30)
	assert_eq(probe.drawn(YSortProbe.Kind.EFFECT), [], "it is over")


func test_effects_a_script_plays() -> void:
	var layer := _spark(-2)
	layer.y_sort_offset = 30.0
	var handle := factory.spawn_layer_effect(layer, Transform2D(0.5, PLACE), 2.0, Color(1, 0.5, 1, 0.5))
	assert_gte(handle, 0)
	await idle(1)
	var sparks := probe.drawn(YSortProbe.Kind.EFFECT)
	assert_eq(sparks.size(), 1, "without any bullet around")
	assert_true(YSortProbe.fits(sparks[0][1], PLACE.y + 30.0, 8.0), "at the layer's own offset")
	assert_almost_eq((sparks[0][0] as Transform2D).get_scale().x, 2.0, 0.001, "as big as asked")
	assert_almost_eq((sparks[0][2] as Color).a, 0.5, 0.001, "and tinted")
	layer.z_as_relative = false
	layer.z_index = 7
	factory.spawn_layer_effect(layer, Transform2D(0.0, PLACE))
	await idle(1)
	assert_true(probe.drawn(YSortProbe.Kind.EFFECT).any(func(one: Array) -> bool: return one[3].z_index == 7), "an absolute z index is one")
	layer.y_sort_offset = INF
	expect_error_sequence(["EffectLayerData2D: y_sort_offset must be finite, keeping the old value."])
	factory.y_sort_bullets = false
	await idle(1)
	assert_eq(probe.drawn(YSortProbe.Kind.EFFECT), [])


func test_a_hundred_hits_on_one_spot() -> void:
	var layer := _spark()
	layer.trigger = EffectLayerData2D.EFFECT_ON_ANY_HIT
	handle_events(factory)
	make_wall(PLACE + Vector2(100, 0))
	var spots := []
	for i in 100:
		spots.append(PLACE + Vector2(0, i % 7))
	_at(spots, func(d: BulletVolleyData2D) -> void:
		d.collision_mask = 4
		d.monitorable = true
		d.all_bullet_speed_data = _speed(1200.0)
		d.effect_layers = [layer] as Array[EffectLayerData2D])
	var most := 0
	for i in 40:
		await idle(1)
		var sparks := probe.drawn(YSortProbe.Kind.EFFECT)
		assert_eq(sparks.size(), factory.get_active_effect_count(), "frame %d: every effect is drawn once" % i)
		most = maxi(most, sparks.size())
	assert_gt(most, 50, "they went off together")


func test_bursts_and_afterglow() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
	look.afterglow = true
	for burst: LookBurst2D in look.bursts:
		burst.y_sort_offset = 12.0
		burst.triggers = 1 << EffectLayerData2D.EFFECT_ON_CLEAR
	var foe := _foe(PLACE)
	var v := _at([PLACE, PLACE + Vector2(0, 60)], func(d: BulletVolleyData2D) -> void: d.look = look)
	await idle(3)
	v.clear_bullet(0)
	await idle(2)
	var ghosts := probe.drawn(YSortProbe.Kind.BURST)
	assert_gt(ghosts.size(), 0, "something is left in the air")
	for offset: float in [0.0, 12.0]: # its afterglow at its own height, its bursts at theirs
		assert_true(ghosts.any(func(one: Array) -> bool: return YSortProbe.fits(one[1], PLACE.y + offset, 8.0)), "one at +%d" % offset)
	for one: Array in ghosts:
		var at := (one[0] as Transform2D).origin
		assert_almost_eq(at, PLACE, Vector2.ONE, "where the bullet was")
		assert_true(YSortProbe.fits(one[1], PLACE.y, 8.0) or YSortProbe.fits(one[1], PLACE.y + 12.0, 8.0), "in its row: %.1f" % one[1])
	assert_gt(YSortProbe.place_of(probe.painted(), _of(YSortProbe.Kind.BURST)), YSortProbe.place_of(probe.painted(), _is(foe)), "over the enemy")
	assert_eq(ghosts.size(), int(factory.debug_get_look_stats().ghosts), "each of them once")
	for i in 400:
		if probe.drawn(YSortProbe.Kind.BURST).is_empty():
			break
		await idle(1)
	assert_eq(probe.drawn(YSortProbe.Kind.BURST), [], "until it has burned out")
	factory.play_burst(look.bursts[0], PLACE + Vector2(0, 300))
	await idle(1)
	assert_eq(probe.drawn(YSortProbe.Kind.BURST).size(), 1, "one a script throws")
	assert_true(YSortProbe.fits(probe.drawn(YSortProbe.Kind.BURST)[0][1], PLACE.y + 312, 8.0), "at the burst's own offset")


func test_pickups_have_an_offset_too() -> void:
	var pickup := BulletPickupData2D.new()
	pickup.y_sort_offset = 25.0
	pickup.texture = H.make_texture(6)
	pickup.motion_mode = BulletPickupData2D.MOTION_CUSTOM
	_at([PLACE])
	await idle(2)
	factory.convert_all_bullets_to_pickups(pickup, _foe(PLACE + Vector2(2000, 0)))
	await idle(2)
	var gems := probe.drawn()
	assert_eq(gems.size(), 1)
	assert_true(YSortProbe.fits(gems[0][1], probe.height_of((gems[0][0] as Transform2D).origin) + 25.0, 8.0), "sorted at %.1f" % gems[0][1])
	pickup.y_sort_offset = NAN
	expect_error_sequence(["BulletPickupData2D: y_sort_offset must be finite, keeping the old value."])


# ---- Lasers ----


func _beam(at: Vector2, angle: float, change := Callable()) -> LaserVolley2D:
	var d := H.make_laser(0.0, 0.0, 5.0, 0.2, 300.0)
	d.width = 10.0
	if change.is_valid():
		change.call(d)
	return factory.spawn_laser(d, [Transform2D(angle, at)])


func _area(mesh: Dictionary) -> float:
	var total := 0.0
	for k in range(0, mesh.indices.size(), 3):
		var a: Vector2 = mesh.points[mesh.indices[k]]
		var b: Vector2 = mesh.points[mesh.indices[k + 1]]
		var c: Vector2 = mesh.points[mesh.indices[k + 2]]
		total += absf((b - a).cross(c - a)) * 0.5
	return total


func test_a_beam_down_the_screen_is_cut_into_rows() -> void:
	var laser := _beam(PLACE, PI / 2)
	var foe := _foe(PLACE + Vector2(0, 150))
	await idle(2)
	var rows := probe.rows(YSortProbe.Kind.LASER)
	assert_between(rows.size(), 37, 39, "300 px in rows of 8")
	var area := 0.0
	for row: Dictionary in rows:
		area += _area(row.triangles)
		for at: Vector2 in row.triangles.points:
			assert_between(at.y, float(row.y) - 8.01, float(row.y) + 0.01, "each piece within its row")
	assert_almost_eq(area, _area(laser.debug_get_body_mesh(1.0)), 0.5, "all of it, nothing twice")
	var painting := probe.painted()
	var here := YSortProbe.place_of(painting, _is(foe))
	assert_true(painting.slice(0, here).all(func(one: Dictionary) -> bool: return one.y <= PLACE.y + 150), "behind the enemy above it")
	var behind := rows.filter(func(row: Dictionary) -> bool: return float(row.y) < foe.position.y).size()
	assert_between(behind, 18, 19, "half of it is behind the enemy, half before")


func test_a_beam_across_the_screen_is_one_row() -> void:
	var laser := _beam(PLACE, 0.0)
	await idle(2)
	var rows := probe.rows(YSortProbe.Kind.LASER)
	assert_eq(rows.size(), 1, "at one height")
	assert_true(YSortProbe.fits(rows[0].y, PLACE.y, 8.0))
	laser.end_laser()
	await idle(3)
	assert_eq(probe.rows(YSortProbe.Kind.LASER).size(), 1, "while it fades")
	await idle(30)
	assert_eq(probe.rows(YSortProbe.Kind.LASER).size(), 0, "gone")
	_beam(PLACE, 1.0, func(d: LaserData2D) -> void: d.y_sort_offset = 500.0)
	await idle(2)
	assert_gt(float(probe.rows(YSortProbe.Kind.LASER)[0].y), PLACE.y + 499.0, "the offset of the next one out of the pool")


func test_everything_of_a_laser_is_sorted() -> void:
	var look := LaserSpriteLook2D.new()
	look.frames = H.make_effect_frames(2)
	look.z_index = 3
	var laser := _beam(PLACE, PI / 2, func(d: LaserData2D) -> void:
		d.charge_sec = 0.5
		d.warning_width = 2.0
		d.charge_look = look
		d.muzzle_look = look
		d.tip_look = look
		d.lightning = LaserLightning2D.new())
	await idle(3)
	assert_gt(probe.rows(YSortProbe.Kind.LASER).size(), 30, "its warning line")
	assert_eq(probe.rows(YSortProbe.Kind.LASER_SPRITE + LaserData2D.LOOK_CHARGE).size(), 1, "what it charges with")
	for i in 60:
		if laser.get_phase() == LaserVolley2D.PHASE_ACTIVE:
			break
		await idle(1)
	await idle(2)
	assert_gt(probe.rows(YSortProbe.Kind.LASER_ARC).size(), 30, "its arc")
	assert_gt(probe.rows(YSortProbe.Kind.LASER_GLOW).size(), 30, "and glow")
	var muzzle := probe.rows(YSortProbe.Kind.LASER_SPRITE + LaserData2D.LOOK_MUZZLE)
	var tip := probe.rows(YSortProbe.Kind.LASER_SPRITE + LaserData2D.LOOK_TIP)
	assert_true(YSortProbe.fits(muzzle[0].y, PLACE.y, 8.0), "the muzzle at %.1f" % muzzle[0].y)
	assert_true(YSortProbe.fits(tip[0].y, PLACE.y + 300, 8.0), "the tip at %.1f" % tip[0].y)
	assert_eq(tip[0].z_index, 0, "its z index counts within its row")
	laser.visible = false
	await idle(2)
	assert_eq(factory.debug_get_y_sort_rows().size(), 0, "hidden by a script")
	laser.visible = true
	await idle(2)
	assert_gt(probe.rows(YSortProbe.Kind.LASER_ARC).size(), 30, "shown again")
	factory.y_sort_bullets = false
	await idle(2)
	assert_eq(factory.debug_get_y_sort_rows().size(), 0, "off: it draws itself")


## A curvy laser and a sweeping one, every frame: no triangle leaves its row.
func test_lasers_that_move_are_cut_anew() -> void:
	for type: int in [LaserData2D.LASER_CURVY, LaserData2D.LASER_BEAM, LaserData2D.LASER_BOLT]:
		var laser := _beam(PLACE, 1.2, func(d: LaserData2D) -> void:
			d.type = type
			d.speed = 500.0
			d.wave_amplitude = 40.0
			d.wave_frequency = 2.0
			d.sweep_speed_degrees = 200.0)
		for i in 40:
			await idle(1)
			var area := 0.0
			for row: Dictionary in probe.rows(YSortProbe.Kind.LASER):
				area += _area(row.triangles)
			var whole := _area(laser.debug_get_body_mesh(1.0))
			assert_almost_eq(area, whole, 1.0 + whole * 0.02, "type %d frame %d: all of it" % [type, i])
		factory.clear_active_lasers()
		await idle(20) # they fade


## A laser may be as long as its data says, and stand anywhere.
func test_absurd_beams_and_bullets() -> void:
	_beam(Vector2(0, -1e6), PI / 2, func(d: LaserData2D) -> void: d.length = 1e7)
	_beam(Vector2(1e20, 1e20), 0.3, func(d: LaserData2D) -> void: d.length = 1e9)
	var v := _at([PLACE])
	v.teleport_bullet(0, Vector2(1e30, 1e30))
	var began := work_msec()
	await idle(3)
	assert_lt(work_msec() - began, time_budget_ms(1500), "no endless cutting")
	for row: Dictionary in factory.debug_get_y_sort_rows():
		if row.kind == YSortProbe.Kind.LASER:
			for at: Vector2 in row.triangles.points:
				if not at.is_finite():
					fail_test("a point the renderer must never get: %s" % at)
					return


# ---- The world around them ----


## A level that moves (a boat, a scrolling node): the bullets are the world's.
func test_the_sorted_node_moves_after_the_step() -> void:
	var v := _at([PLACE])
	await idle(2)
	for i in 5:
		world.position += Vector2(13, 7) # in a script's _process, after the bullets' step
		world.rotation += 0.05
		RenderingServer.frame_pre_draw.emit() # headless Godot draws no frame
		assert_eq(probe.problems([v]), [], "the bullet stays where it is, frame %d" % i)


## The shader of a look draws a bullet on its way from the last step: that place
## counts, 20 px above the bullet's own here.
func test_a_dressed_bullet_is_sorted_where_it_is_drawn() -> void:
	get_tree().physics_interpolation = true
	factory.y_sort_step = 1.0
	var v := _at([PLACE, PLACE + Vector2(60, 5)], func(d: BulletVolleyData2D) -> void:
		d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
		d.transforms = d.transforms.map(func(at: Transform2D) -> Transform2D: return Transform2D(PI / 2, at.origin))
		d.all_bullet_speed_data = _speed(1200.0))
	for i in 8:
		await get_tree().create_timer(0.0).timeout
		assert_eq(probe.problems([v], 1.0), [], "frame %d" % i)
	assert_gt(factory.debug_get_look_stats().back, 0.5, "drawn behind their places")
	get_tree().physics_interpolation = false


## Any number of steps, spawns and edits between two frames are one drawing, a
## frame in which nothing changed is none.
func test_drawn_once_per_frame() -> void:
	var drawings := func() -> int: return factory.debug_get_y_sort_stats().drawings
	var v := _at([PLACE], func(d: BulletVolleyData2D) -> void: d.all_bullet_speed_data = _speed(100.0))
	var before: int = drawings.call()
	for i in 8:
		step_factory(1)
		_at([PLACE + Vector2(0, i)])
		v.modulate.a = 0.5
	RenderingServer.frame_pre_draw.emit()
	assert_eq(drawings.call(), before + 1, "eight steps, one drawing")
	for i in 5: # a faster screen than the world's clock
		RenderingServer.frame_pre_draw.emit()
	assert_eq(drawings.call(), before + 1, "nothing new to show")
	step_factory(1)
	RenderingServer.frame_pre_draw.emit()
	assert_eq(drawings.call(), before + 2, "the next step")
	factory.y_sort_bullets = false
	assert_false(RenderingServer.frame_pre_draw.get_connections().any(func(c: Dictionary) -> bool: return (c.callable as Callable).get_object() == factory), "off: Godot never calls")


func test_a_spawner_that_is_an_enemy_of_the_world() -> void:
	var sp := make_spawner(H.make_volley_data(6, 100.0, 2.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 6)
	sp.reparent(world)
	sp.global_position = PLACE
	assert_true(sp.shoot_once())
	await idle(3)
	assert_eq(probe.drawn().size(), 6)
	assert_eq(probe.problems(sp.get_live_volleys()), [], "around it")


## Everything at once, coming and going: no picture is ever off.
func test_fuzz_a_battle(battle: int = use_parameters(range(int(OS.get_environment("Y_SORT_SEEDS")) if OS.has_environment("Y_SORT_SEEDS") else 8))) -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 4000 + battle
	factory.y_sort_step = [8.0, 1.0, 20.0][battle % 3]
	get_tree().physics_interpolation = battle % 2 == 1
	var scene := make_probe_scene()
	var spark := _spark()
	spark.trigger = EffectLayerData2D.EFFECT_ON_CLEAR
	var trail := H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 2)
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_FROST_ORB)
	look.afterglow = true
	var foes := []
	var any := func() -> Vector2: return Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))
	for turn in 60:
		match rng.randi() % 10:
			0, 1:
				foes.append(_foe(any.call()))
			2:
				if not foes.is_empty():
					(foes.pop_at(rng.randi() % foes.size()) as Node2D).free()
			3, 4:
				var spots := []
				for i in rng.randi_range(1, 20):
					spots.append(foes.pick_random().position if not foes.is_empty() and rng.randf() < 0.5 else any.call())
				_at(spots, func(d: BulletVolleyData2D) -> void:
					d.all_bullet_speed_data = _speed(rng.randf_range(0, 800))
					d.max_life_time = rng.randf_range(0.1, 2.0)
					d.y_sort_offset = rng.randf_range(-20, 20)
					if rng.randf() < 0.4:
						d.shared_bullet_attachment = scene
					if rng.randf() < 0.4:
						d.effect_layers = [spark, trail] as Array[EffectLayerData2D]
					if rng.randf() < 0.3:
						d.look = look)
			5:
				_beam(any.call(), rng.randf() * TAU, func(d: LaserData2D) -> void:
					d.active_sec = rng.randf_range(0.05, 0.5)
					if rng.randf() < 0.5:
						d.lightning = LaserLightning2D.new())
			6:
				factory.clear_active_bullets()
			7:
				world.position = any.call() * 0.2
				world.rotation = rng.randf_range(-0.5, 0.5)
			8:
				factory.y_sort_bullets = not factory.y_sort_bullets
				await idle(1)
				factory.y_sort_bullets = true
			9:
				factory.reset()
		for i in rng.randi_range(1, 4):
			await get_tree().create_timer(0.0).timeout
		var volleys := factory.get_active_volleys()
		var wrong := probe.problems(volleys, factory.y_sort_step)
		for v: BulletVolley2D in volleys:
			wrong.append_array(_seat_problems(v, factory.y_sort_step))
		if probe.drawn(YSortProbe.Kind.EFFECT).size() != factory.get_active_effect_count():
			wrong.append("%d effects drawn, %d play" % [probe.drawn(YSortProbe.Kind.EFFECT).size(), factory.get_active_effect_count()])
		assert_eq(wrong.slice(0, 3), [], "battle %d turn %d" % [battle, turn])
		if not wrong.is_empty():
			break
	get_tree().physics_interpolation = false
	for foe: Node2D in foes:
		foe.free()
