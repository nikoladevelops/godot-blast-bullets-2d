extends BlastTest
## The collision debugger (BulletFactory2D.is_debugger_enabled, debugger_*): every hitbox where the
## physics has it, bullets that are out in a color of their own, a mark where a bullet hit, bounced or
## left, lines to where bullets fly and what they chase, and the card that tells everything about the
## bullet under the mouse. It only looks: nothing of it changes a bullet, whatever is freed or switched
## while it draws.

const FLYING := Color(0, 0, 1, 1)
const OUT := Color(0.5, 0.5, 0.5, 0.25)


func _shapes_of(v: BulletVolley2D) -> Dictionary:
	for m: Dictionary in factory.debug_get_debugger_meshes():
		if m["provider"] == v.get_instance_id():
			return m
	return {}


## [transform, color] of one drawn hitbox.
func _shape(v: BulletVolley2D, i: int) -> Array:
	var buf: PackedFloat32Array = (_shapes_of(v)["multimesh"] as MultiMesh).buffer
	var b := i * 12
	return [Transform2D(Vector2(buf[b], buf[b + 4]), Vector2(buf[b + 1], buf[b + 5]), Vector2(buf[b + 3], buf[b + 7])),
			Color(buf[b + 8], buf[b + 9], buf[b + 10], buf[b + 11])]


func _layers() -> Dictionary:
	return factory.debug_get_debugger_layers()


## [kind, text] of every mark, oldest first.
func _marks() -> Array:
	return (_layers()["marks"] as Array).map(func(m: Dictionary) -> Array: return [m["kind"], m["text"]])


## What is written beside the marks.
func _labels() -> Array:
	return (_layers()["labels"] as Array).map(func(l: Dictionary) -> String: return l["text"])


## The card, line by line in one string ("" without one).
func _card() -> String:
	var card: Dictionary = _layers()["card"]
	return "" if card.is_empty() else "\n".join(card["lines"])


## Bullets that stand still in a row, 40 px apart.
func _row(n: int, at := Vector2.ZERO, lifetime := 30.0) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, 0.0, lifetime)
	d.transforms = H.transforms_at(range(n).map(func(i: int) -> Vector2: return at + Vector2(i * 40.0, 0)))
	d.collision_shape = H.make_circle_shape(8.0)
	return d


## Bullets that fly to the right at 600 px/s.
func _shot(from: Vector2) -> BulletVolleyData2D:
	var d := H.make_flight_data(H.transforms_at([from]), 600.0)
	d.collision_shape = H.make_circle_shape(8.0)
	d.collision_mask = 4
	d.monitorable = true # static walls are hit by monitorable bullets only
	return d


func _on() -> void:
	factory.debugger_color = FLYING
	factory.debugger_inactive_color = OUT
	factory.debugger_mark_sec = 1.0
	factory.is_debugger_enabled = true


# ---- Hitboxes ----


func test_a_bullet_that_is_out_never_looks_like_a_flying_one() -> void:
	_on()
	var v := factory.spawn_volley(H.make_volley_data(4, 0.0, 30.0))
	await physics(2)
	v.disable_bullet(1)
	await physics(2)
	assert_eq(_shape(v, 0)[1], FLYING.srgb_to_linear(), "a flying bullet has the debugger's color")
	assert_eq(_shape(v, 1)[1], OUT.srgb_to_linear(), "one that is out has its own")


func test_waiting_bullets_are_drawn_where_they_wait_until_the_checkbox_is_off() -> void:
	_on()
	var v := factory.spawn_volley(_row(3, Vector2(100, 50)))
	await physics(2)
	v.clear_all_bullets()
	await physics(2)
	assert_eq(factory.debug_get_bullets_pool_amount(), 1, "the volley waits in the pool")
	assert_true(_shapes_of(v)["visible"], "its hitboxes are still drawn")
	for i in 3:
		assert_eq(_shape(v, i)[1], OUT.srgb_to_linear(), "bullet %d in the color of waiting ones" % i)
		assert_eq((_shape(v, i)[0] as Transform2D).origin, Vector2(100 + i * 40.0, 50), "bullet %d where it was last" % i)
	factory.debugger_draw_inactive = false
	await physics(2)
	assert_false(_shapes_of(v)["visible"], "the checkbox hides the pool")
	var again := factory.spawn_volley(_row(3))
	await physics(2)
	assert_eq(again, v, "the same volley flies again")
	again.disable_bullet(0)
	await physics(2)
	assert_eq((_shape(v, 0)[0] as Transform2D).get_scale(), Vector2.ZERO, "and hides the bullets that are out of a volley that flies")
	assert_eq(_shape(v, 1)[1], FLYING, "not the flying ones")


func test_colors_reach_a_frozen_picture_at_once() -> void:
	_on()
	var v := factory.spawn_volley(_row(2))
	v.clear_all_bullets()
	await physics(3)
	factory.debugger_inactive_color = Color(0, 1, 0, 1)
	await physics(2)
	assert_eq(_shape(v, 0)[1], Color(0, 1, 0, 1), "a volley in the pool is drawn again after a change")


## Every hitbox is the one Godot tests: a point just inside its drawn edge is
## in the bullet's shape for the physics server, one just outside is not.
func test_every_hitbox_is_the_physics_servers(which: int = use_parameters([0, 1, 2])) -> void:
	_on()
	factory.collision_culling_enabled = false # a query does not find a bullet that sleeps
	var shape: Shape2D = [H.make_circle_shape(9.0), RectangleShape2D.new(), CapsuleShape2D.new()][which]
	if shape is RectangleShape2D:
		(shape as RectangleShape2D).size = Vector2(30, 12)
	elif shape is CapsuleShape2D:
		(shape as CapsuleShape2D).radius = 6.0
		(shape as CapsuleShape2D).height = 40.0
	var edge: Array = [[Vector2(9, 0), Vector2(0, -9)], [Vector2(15, 6), Vector2(-15, 6)], [Vector2(0, 20), Vector2(6, 10)]][which]
	var d := H.make_flight_data(H.transforms_at(range(5).map(func(i: int) -> Vector2: return Vector2(i * 200.0, 0))), 100.0)
	d.collision_shape = shape
	d.collision_shape_offset = Vector2(7, -3)
	d.collision_layer = 1
	d.all_bullet_rotation_data = [H.make_rotation(3.0)] as Array[BulletRotationData2D]
	d.tile_all_bullet_rotation_data = true
	var v := factory.spawn_volley(d)
	v.set_bullet_scale(2, Vector2(2, 2))
	var space := factory.get_world_2d().direct_space_state
	for k in 3:
		await idle(4)
		assert_eq(factory.debug_get_debugger_meshes().size(), 1, "one drawing per volley")
		assert_eq((_shapes_of(v)["multimesh"] as MultiMesh).instance_count, 5, "every bullet of it")
		var wrong := ""
		for i in 5:
			var drawn := _shape(v, i)
			if drawn[1] != FLYING:
				wrong += "bullet %d has another color; " % i
			for at: Vector2 in edge:
				for near: float in [0.96, 1.04]:
					var query := PhysicsPointQueryParameters2D.new()
					query.position = (drawn[0] as Transform2D) * (at * near)
					query.collide_with_areas = true
					var inside := space.intersect_point(query).any(func(hit: Dictionary) -> bool: return hit["shape"] == i)
					if inside != (near < 1.0):
						wrong += "bullet %d, %s x %s: inside is %s; " % [i, at, near, inside]
		assert_eq(wrong, "", "pass %d" % k)


## How many triangles of a mesh lie over a point.
func _layers_over(mesh: Mesh, at: Vector2) -> int:
	var corners: PackedVector3Array = mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX]
	var n := 0
	for i in range(0, corners.size(), 3):
		if Geometry2D.point_is_inside_triangle(at, _flat(corners[i]), _flat(corners[i + 1]), _flat(corners[i + 2])):
			n += 1
	return n


func _flat(v: Vector3) -> Vector2:
	return Vector2(v.x, v.y)


func test_a_hitbox_has_a_rim_no_glow_shines_through(which: int = use_parameters([0, 1, 2])) -> void:
	_on()
	var shape: Shape2D = [H.make_circle_shape(10.0), RectangleShape2D.new(), CapsuleShape2D.new()][which]
	if shape is RectangleShape2D:
		(shape as RectangleShape2D).size = Vector2(30, 12)
	elif shape is CapsuleShape2D:
		(shape as CapsuleShape2D).radius = 6.0
		(shape as CapsuleShape2D).height = 40.0
	var d := _row(1)
	d.collision_shape = shape
	var v := factory.spawn_volley(d)
	await idle(2)
	var mesh := (_shapes_of(v)["multimesh"] as MultiMesh).mesh
	var edges: Array = [
		[Vector2(9.4, 0.7), Vector2(-0.7, 9.4), Vector2(-6.6, -6.6)],
		[Vector2(14.4, 1), Vector2(3, -5.4), Vector2(-14.4, 5.4)],
		[Vector2(5.4, 3), Vector2(0.4, 19.3), Vector2(-0.4, -19.3)]][which]
	for at: Vector2 in edges:
		assert_eq(_layers_over(mesh, at), 3, "%s: the filling and a rim of two layers" % at)
	assert_eq(_layers_over(mesh, Vector2(0.3, 1.1)), 1, "inside only the filling")
	for at: Vector2 in edges:
		assert_eq(_layers_over(mesh, at * 1.12), 0, "nothing outside of the hitbox")


func test_a_reused_volley_shows_the_shape_it_has_now() -> void:
	_on()
	var v := factory.spawn_volley(_row(2))
	await physics(2)
	v.clear_all_bullets()
	await physics(2)
	var d := _row(2)
	d.collision_shape = H.make_circle_shape(20.0)
	assert_eq(factory.spawn_volley(d), v, "from the pool")
	await physics(2)
	assert_almost_eq((_shapes_of(v)["multimesh"] as MultiMesh).mesh.get_aabb().size.x, 40.0, 0.1, "the new radius")


# ---- Marks ----


func test_a_hit_leaves_a_mark_that_names_the_target() -> void:
	_on()
	handle_events(factory)
	var wall := make_wall(Vector2(100, 0))
	wall.name = "Wall"
	var v := factory.spawn_volley(_shot(Vector2.ZERO))
	for i in 20:
		await idle(1)
		if not _marks().is_empty():
			break
	assert_eq(_marks(), [["hit", "hit Wall"]], "one mark, also when the hit ends the bullet")
	var mark: Dictionary = _layers()["marks"][0]
	assert_eq((mark["transform"] as Transform2D).origin, v.debug_get_bullet_shape_transform(0).origin, "where the bullet was hit")
	assert_eq(mark["size"], Vector2(16, 16), "as big as its hitbox")


func test_a_part_of_a_scene_is_named_with_it() -> void:
	_on()
	handle_events(factory)
	var goblin := Node2D.new()
	goblin.name = "Goblin"
	add(goblin)
	var hurtbox := make_area(Vector2(60, 0))
	hurtbox.name = "Hurtbox"
	hurtbox.reparent(goblin)
	hurtbox.owner = goblin
	factory.spawn_volley(_shot(Vector2.ZERO))
	await idle(12)
	assert_eq(_marks(), [["hit", "hit Goblin/Hurtbox"]], "a hurtbox alone would say nothing")


func test_a_wall_of_the_level_is_not_named_with_the_level() -> void:
	_on()
	handle_events(factory)
	var level := Node2D.new()
	level.name = "Level"
	get_tree().root.add_child(autofree(level))
	var before := get_tree().current_scene
	get_tree().current_scene = level
	var walls := Node2D.new()
	walls.name = "Walls"
	level.add_child(walls)
	for at: Vector2 in [Vector2(60, 0), Vector2(60, 200)]:
		var wall := make_wall(at, Vector2(20, 60))
		wall.name = "Left" if at.y > 0 else "Door"
		wall.reparent(walls if at.y > 0 else level)
		walls.owner = level
		wall.owner = level
		factory.spawn_volley(_shot(Vector2(0, at.y)))
	await idle(12)
	get_tree().current_scene = before
	var said := _marks().map(func(m: Array) -> String: return m[1])
	said.sort()
	assert_eq(said, ["hit Door", "hit Walls/Left"], "what stands around it, never the level")


func test_an_enemy_godot_had_to_name_goes_by_its_scene() -> void:
	_on()
	handle_events(factory)
	var wall := make_wall(Vector2(60, 0))
	assert_string_contains(String(wall.name), "@") # like every spawned enemy after the first
	wall.scene_file_path = "res://enemies/goblin.tscn"
	factory.spawn_volley(_shot(Vector2.ZERO))
	await idle(12)
	assert_eq(_marks(), [["hit", "hit goblin"]])


func test_a_label_always_fits_on_the_screen() -> void:
	_on()
	factory.debugger_draw_labels = true
	var window := SubViewport.new() # the headless window has 64 pixels
	window.size = Vector2i(1280, 720)
	add(window)
	factory.reparent(window)
	for x: float in [0.02, 0.5, 0.98]:
		var v := factory.spawn_volley(_row(1, Vector2(1280.0 * x, 360)))
		v.clear_bullet(0)
	await idle(2)
	var rooms: Array = (_layers()["labels"] as Array).map(func(l: Dictionary) -> Rect2: return l["room"])
	assert_eq(rooms.size(), 3)
	for room: Rect2 in rooms:
		assert_true(Rect2(0, 0, 1280, 720).encloses(room), "inside: %s" % room)


func test_a_bounce_is_marked_where_the_two_touched() -> void:
	_on()
	handle_events(factory)
	var wall := make_wall(Vector2(100, 0))
	wall.name = "Wall"
	var d := _shot(Vector2.ZERO)
	d.bounce_mask = 4
	d.bounce_mode = 1
	var v := factory.spawn_volley(d)
	for i in 20:
		await idle(1)
		if not _marks().is_empty():
			break
	assert_eq(_marks(), [["bounce", "bounced off Wall"]], "a bounce is no hit")
	var at: Vector2 = (_layers()["marks"][0]["transform"] as Transform2D).origin
	assert_between(at.x, 82.0, 92.0, "at the wall (its face is at x = 90)")
	assert_lt(v.get_bullet_velocity(0).x, 0.0, "the bullet flies back")


## How a bullet leaves is what its mark says.
func test_every_way_out_leaves_its_mark(how: String = use_parameters(["expired", "left the bounds", "cleared", "disabled", "split", "became a pickup", "collected"])) -> void:
	_on()
	handle_events(factory)
	var v: BulletVolley2D
	match how:
		"expired":
			v = factory.spawn_volley(_row(1, Vector2(50, 0), 0.1))
			await idle(8)
		"left the bounds":
			factory.despawn_bounds_rect = Rect2(-50, -50, 200, 100)
			factory.despawn_bounds_enabled = true
			v = factory.spawn_volley(_shot(Vector2(100, 0)))
			await idle(12)
		"cleared":
			v = factory.spawn_volley(_row(1))
			factory.clear_bullets_in_circle(Vector2.ZERO, 50.0)
		"disabled":
			v = factory.spawn_volley(_row(1))
			v.disable_bullet(0)
		"split":
			var stage := BulletSplitStage2D.new()
			stage.count = 3
			var split := BulletSplitData2D.new()
			split.stages = [stage]
			v = factory.spawn_volley(_row(1))
			v.split_set_data(split, _row(1))
			assert_true(v.split_bullet(0), "splits")
		"became a pickup", "collected":
			var pickup := BulletPickupData2D.new()
			v = factory.spawn_volley(_row(1))
			assert_eq(factory.convert_all_bullets_to_pickups(pickup, make_foe(Vector2(20, 0))).size(), 1, "converted")
			if how == "collected":
				for i in 240:
					await idle(1)
					if _marks().has(["gone", how]):
						break
	assert_true(_marks().has(["gone", how]), "marked: %s" % [_marks()])
	assert_false(_marks().any(func(m: Array) -> bool: return m[0] == "hit"), "nothing was hit")


func test_clashes_mark_both_bullets_and_a_shield_marks_what_it_met(response: int = use_parameters([BulletClash2D.CLASH_DESTROY, BulletClash2D.CLASH_REPORT])) -> void:
	_on()
	handle_events(factory)
	var clash := BulletClash2D.new()
	clash.response = response
	for side: float in [-1.0, 1.0]:
		var d := _shot(Vector2(side * 100.0, 0))
		d.transforms = [Transform2D(0.0 if side < 0 else PI, Vector2(side * 100.0, 0))]
		d.collision_mask = 0
		(factory.spawn_volley(d) as BulletVolley2D).clash_join(clash)
	await idle(20)
	assert_eq(_marks(), [["hit", "clashed with a bullet"], ["hit", "clashed with a bullet"]], "one each, and none for leaving")
	for m: Dictionary in _layers()["marks"]:
		assert_almost_eq(absf((m["transform"] as Transform2D).origin.x), 8.0, 0.5, "where they met, not where they had flown to")
	factory.debugger_mark_sec = 0.0
	factory.debugger_mark_sec = 1.0
	var v := factory.spawn_volley(_row(1, Vector2(0, 100)))
	v.clash_join(clash)
	assert_eq(factory.clash_bullets_in_circle(Vector2(0, 100), 30.0, clash), 1, "met")
	assert_eq(_marks(), [["hit", "clashed"]], "a shield's clash")


func test_labels_of_the_same_words_share_one() -> void:
	_on()
	var v := factory.spawn_volley(_row(6, Vector2(100, 100)))
	for i in 3:
		v.clear_bullet(i)
	v.disable_bullet(3)
	await idle(2)
	assert_eq(_layers()["labels"], [], "only marks, until the words are asked for")
	factory.debugger_draw_labels = true
	await idle(2)
	var labels := _labels()
	labels.sort()
	assert_eq(labels, ["cleared x3", "disabled"], "three side by side say it once")
	var many := factory.spawn_volley(_row(30, Vector2(60, 300)))
	for i in 29:
		many.clear_bullet(i)
	await idle(2)
	var said := 0
	labels = _labels()
	for label: String in labels:
		if label.begins_with("cleared"):
			said += int(label.get_slice(" x", 1)) if " x" in label else 1
	assert_eq(said, 32, "nobody is forgotten, however far apart: %s" % [labels])
	assert_lt(labels.size(), 20, "and most share one")


func test_a_laser_marks_what_it_hits() -> void:
	_on()
	handle_events(factory)
	var wall := make_wall(Vector2(200, 0), Vector2(20, 100))
	wall.name = "Wall"
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 1.0, 0.0, 400.0)
	d.collision_mask = 4
	d.width = 12.0
	factory.spawn_laser(d, H.transforms_at([Vector2.ZERO]))
	await idle(3)
	assert_eq(_marks(), [["hit", "laser hit Wall"]], "once, when it hits")
	assert_almost_eq((_layers()["marks"][0]["size"] as Vector2).x, 12.0, 0.01, "as wide as the beam")


func test_marks_fade_in_the_time_of_the_bullets() -> void:
	_on()
	var v := factory.spawn_volley(_row(4))
	v.clear_bullet(0)
	await idle(31)
	assert_almost_eq(float(_layers()["marks"][0]["left_sec"]), 0.5, 0.03, "half of the second is over")
	factory.time_scale = 0.0
	await idle(80)
	assert_eq(_marks().size(), 1, "a frozen world keeps its marks")
	factory.time_scale = 1.0
	factory.is_factory_processing_bullets = false
	await idle(80)
	assert_eq(_marks().size(), 1, "so does a paused factory")
	factory.is_factory_processing_bullets = true
	get_tree().paused = true
	for i in 80:
		await get_tree().process_frame
	assert_eq(_marks().size(), 1, "and a paused game")
	get_tree().paused = false
	await idle(35)
	assert_eq(_marks(), [], "then it is gone")
	factory.debugger_mark_sec = 0.0
	v.clear_bullet(1)
	assert_eq(_marks(), [], "0 seconds: no marks at all")


func test_nothing_is_kept_while_it_is_off() -> void:
	handle_events(factory)
	var v := factory.spawn_volley(_row(4))
	v.clear_bullet(0)
	await idle(3)
	assert_eq(factory.debug_get_debugger_meshes(), [], "no hitboxes")
	assert_eq(_marks(), [], "no marks")
	_on()
	factory.debugger_draw_stats = true
	factory.debugger_motion_sec = 1.0
	mouse_to(Vector2(40, 0))
	v.clear_bullet(3)
	await idle(3)
	assert_eq(_marks().size(), 1, "on: a mark")
	assert_ne(_card(), "", "on: a card")
	factory.is_debugger_enabled = false
	assert_eq(factory.debug_get_debugger_meshes(), [], "off again: nothing is left")
	assert_eq(_layers(), {"marks": [], "labels": [], "motion": PackedVector2Array(), "targets": PackedVector2Array(), "card": {}, "stats": PackedStringArray()}, "of any layer")


# ---- Lines and numbers ----


func test_lines_show_where_bullets_fly_and_what_they_chase() -> void:
	_on()
	factory.debugger_motion_sec = 0.5
	factory.debugger_draw_targets = true
	var foe := make_foe(Vector2(300, 80))
	var d := H.make_flight_data(H.transforms_at([Vector2.ZERO, Vector2(0, 40)]), 100.0)
	var v := factory.spawn_volley(d)
	await idle(2)
	assert_eq(_layers()["targets"], PackedVector2Array(), "nobody to chase, no line")
	v.bullet_homing_push_back_node2d_target(1, foe)
	await idle(2)
	var motion: PackedVector2Array = _layers()["motion"]
	assert_eq(motion.size(), 4, "a line per bullet")
	assert_almost_eq(motion[1] - motion[0], Vector2(50, 0), Vector2(0.01, 0.01), "as far as it flies in half a second")
	assert_eq(motion[0], v.debug_get_bullet_shape_transform(0).origin, "from its hitbox")
	var chased: PackedVector2Array = _layers()["targets"]
	assert_eq(chased.size(), 2, "one bullet chases")
	assert_eq(chased[1], foe.global_position, "its target")
	v.disable_bullet(1)
	await idle(2)
	assert_eq(_layers()["motion"].size(), 2, "a bullet that is out has no line")
	assert_eq(_layers()["targets"].size(), 0, "and chases nobody")


func test_the_numbers_count_what_there_is() -> void:
	_on()
	factory.debugger_draw_stats = true
	var v := factory.spawn_volley(_row(5))
	factory.spawn_volley(_row(3))
	v.clear_all_bullets()
	await idle(20)
	var stats := "\n".join(_layers()["stats"])
	assert_string_contains(stats, "3 bullets flying in 1 volley\n")
	assert_string_contains(stats, "waiting in the pool: 1 volley\n")
	factory.debugger_draw_stats = false
	await idle(2)
	assert_eq(_layers()["stats"], PackedStringArray(), "switched off")


# ---- The card ----


func test_the_mouse_opens_the_card_of_a_bullet() -> void:
	_on()
	var v := factory.spawn_volley(_row(3, Vector2(200, 100)))
	mouse_to(Vector2(600, 600))
	await idle(2)
	assert_eq(_card(), "", "the mouse is on nothing")
	mouse_to(Vector2(243, 104))
	await idle(2)
	var card: Dictionary = _layers()["card"]
	assert_eq([card["volley"], card["bullet"]], [v.get_instance_id(), 1], "the bullet under it")
	assert_string_contains(_card(), "Bullet 1 of 3, flying")
	assert_string_contains(_card(), "place: (240.0, 100.0)")
	assert_string_contains(_card(), "hitbox: circle, radius 8.0 px")
	assert_true((card["card"] as Rect2).has_area(), "drawn")
	factory.debugger_inspect_at_mouse = false
	await idle(2)
	assert_eq(_card(), "", "switched off")


func test_the_card_stays_with_its_bullet_and_says_how_it_ended() -> void:
	_on()
	handle_events(factory)
	var wall := make_wall(Vector2(400, 0))
	wall.name = "Wall"
	mouse_to(Vector2(20, 0))
	var v := factory.spawn_volley(_shot(Vector2.ZERO))
	await idle(4)
	assert_string_contains(_card(), "Bullet 0 of 1, flying")
	await idle(20)
	assert_gt(v.debug_get_bullet_shape_transform(0).origin.x, 200.0, "far from the mouse")
	assert_string_contains(_card(), "Bullet 0 of 1, flying")
	var path: PackedVector2Array = _layers()["card"]["path"]
	assert_gt(path.size(), 15, "the way it flew")
	assert_almost_eq(path[-1] - path[-2], Vector2(10, 0), Vector2(0.01, 0.01), "tick by tick")
	await idle(20)
	assert_true(_layers()["card"]["gone"], "it hit the wall")
	assert_eq(Array(_layers()["card"]["events"]), ["hit Wall"], "and the card says so")
	await idle(140)
	assert_eq(_card(), "", "a while later it closes")


func test_a_bullet_in_the_pool_has_a_card_too() -> void:
	_on()
	var v := factory.spawn_volley(_row(2, Vector2(100, 0)))
	v.clear_all_bullets()
	await idle(100) # its marks are gone, it is not
	mouse_to(Vector2(140, 0))
	await idle(2)
	assert_string_contains(_card(), "Bullet 1 of 2, waiting in the pool")
	assert_eq(Array(_layers()["card"]["events"]), ["cleared"], "and what brought it there")
	factory.debugger_draw_inactive = false
	await idle(2)
	assert_eq(_card(), "", "hidden ones have none")


func test_a_flying_bullet_comes_before_one_that_waits() -> void:
	_on()
	var waits := factory.spawn_volley(_row(1))
	waits.clear_all_bullets()
	var flies := factory.spawn_volley(_row(2, Vector2(5, 0)))
	mouse_to(Vector2.ZERO)
	await idle(3)
	assert_eq(_layers()["card"]["volley"], flies.get_instance_id(), "though the other is nearer")


func test_the_card_works_while_the_game_is_paused() -> void:
	_on()
	factory.spawn_volley(_row(2, Vector2(100, 0)))
	await idle(2)
	get_tree().paused = true
	mouse_to(Vector2(100, 0))
	for i in 3:
		await get_tree().process_frame
	assert_string_contains(_card(), "Bullet 0 of 2, flying")
	mouse_to(Vector2(140, 0))
	for i in 3:
		await get_tree().process_frame
	assert_string_contains(_card(), "Bullet 1 of 2, flying")
	get_tree().paused = false


func test_a_script_follows_a_bullet_through_its_lives() -> void:
	var v := factory.spawn_volley(_row(2))
	factory.debug_follow_bullet(v, 1)
	expect_error_sequence(["debug_follow_bullet: the debugger is off, switch is_debugger_enabled on first."])
	_on()
	factory.debug_follow_bullet(v, 2)
	expect_error_sequence(["debug_follow_bullet: bullet_index 2 is out of range (0 to 1)."])
	factory.debug_follow_bullet(self, 0)
	expect_errors_containing("debug_follow_bullet: volley must be a BulletVolley2D", 1)
	factory.debug_follow_bullet(v, 1)
	mouse_to(Vector2.ZERO)
	await idle(3)
	assert_eq(_layers()["card"]["bullet"], 1, "the mouse does not take the card away")
	v.clear_all_bullets()
	await idle(3)
	assert_true(_layers()["card"]["gone"], "it is gone")
	await idle(150)
	assert_true(_layers()["card"]["gone"], "and stays on the screen")
	factory.debug_follow_bullet(v, 1)
	await idle(2)
	assert_string_contains(_card(), "waiting in the pool")
	assert_eq(factory.spawn_volley(_row(2)), v, "fired again")
	await idle(2)
	assert_string_contains(_card(), "Bullet 1 of 2, flying")
	factory.find_child("BulletVolleysDebugger", true, false).free()
	factory.debug_follow_bullet(v, 0)
	await idle(2)
	assert_string_contains(_card(), "Bullet 0 of 2, flying") # a freed debugger is made anew
	factory.debug_follow_bullet(null)
	mouse_to(Vector2(900, 900))
	await idle(2)
	assert_eq(_card(), "", "nobody is followed")


func test_a_bullet_describes_itself() -> void:
	var foe := make_foe(Vector2(300, 0))
	foe.name = "Goblin"
	var gun := make_spawner(_row(1), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 3)
	gun.name = "Gun"
	var d := H.make_flight_data(H.transforms_at([Vector2.ZERO]), 200.0, 4.0)
	d.collision_shape = H.make_circle_shape(8.0)
	d.collision_mask = 5
	d.bullet_max_collision_count = 3
	d.bounce_mask = 1
	d.bounce_max_count = 2
	gun.spawn_data = d
	assert_true(gun.shoot_once(), "fired")
	await idle(2)
	var v := gun.get_live_volleys()[0] as BulletVolley2D
	v.bullet_homing_push_back_node2d_target(0, foe)
	v.bullet_set_custom_data(0, BulletFlock2D.new())
	factory.time_scale = 0.5
	factory.collision_culling_enabled = false
	var facts := v.debug_describe_bullet(0)
	assert_eq(facts["Bullet"], "0 of 3, flying")
	assert_eq(facts["fired by"], "Gun")
	assert_string_contains(facts["speed"], "200 px/s towards ")
	assert_eq(facts["time runs"], "x0.5")
	assert_string_contains(facts["age"], " s left")
	assert_eq(facts["hits"], "0 of 3")
	assert_eq(facts["bounces"], "0 of 2")
	assert_string_contains(facts["hits layers"], "1")
	assert_string_contains(facts["homes on"], "Goblin, ")
	assert_eq(facts["custom data"], "BulletFlock2D")
	assert_false(facts.has("formation"), "what does not apply is left out")
	assert_eq(v.debug_describe_bullet(7), {}, "no such bullet")
	expect_error_sequence(["Invalid bullet index in debug_describe_bullet: 7 (amount_bullets: 3)"])


# ---- It only looks ----


## Whatever a handler does to the debugger or to what it draws, it goes on.
func test_a_bullet_the_physics_need_not_see_says_so() -> void:
	_on()
	factory.collision_culling_enabled = true
	factory.collision_culling_min_bullets = 1
	var v := factory.spawn_volley(_row(4))
	await idle(3)
	assert_eq(v.debug_describe_bullet(0)["Bullet"], "0 of 4, flying, nothing to hit nearby")
	assert_eq(_shape(v, 0)[1], FLYING, "drawn like any flying one: it would hit what came near")


func test_handlers_may_switch_free_and_reset_while_it_draws() -> void:
	_on()
	factory.debugger_draw_labels = true
	factory.debugger_draw_stats = true
	factory.debugger_motion_sec = 0.2
	factory.debugger_draw_targets = true
	make_wall(Vector2(60, 0))
	mouse_to(Vector2(10, 0))
	var did := []
	factory.body_entered.connect(func(_body: Node, v: BulletVolley2D, _i: int) -> void:
		match did.size():
			0: factory.is_debugger_enabled = false
			1: factory.is_debugger_enabled = true
			2: v.queue_free()
			3: factory.find_child("BulletVolleysDebugger", true, false).queue_free()
			4: factory.reset_deferred()
			5: factory.debug_follow_bullet(v, 0)
			6: factory.debugger_mark_sec = 0.0
		did.append(true))
	for k in 8:
		factory.spawn_volley(_shot(Vector2.ZERO))
		await idle(10)
	assert_eq(did.size(), 8, "every hit was handled")
	assert_true(factory.is_debugger_enabled, "still on")
	factory.debugger_mark_sec = 1.0
	factory.spawn_volley(_shot(Vector2.ZERO))
	await idle(8)
	assert_eq(_marks().size(), 1, "and still marking")


func test_it_moves_to_the_canvas_of_its_factory() -> void:
	_on()
	var v := factory.spawn_volley(_row(2))
	await idle(2)
	var layer := CanvasLayer.new()
	add(layer)
	factory.reparent(layer)
	await idle(3)
	assert_true(_shapes_of(v)["visible"], "drawn there")
	assert_eq(_shape(v, 0)[1], FLYING)
	assert_eq(factory.debug_get_debugger_meshes().size(), 1, "once")
	assert_eq(_shapes_of(v)["canvas"], factory.get_canvas(), "on the layer's canvas")
	assert_ne(factory.get_canvas(), get_tree().root.world_2d.canvas, "another one than before")


func test_the_settings_refuse_what_cannot_be_drawn() -> void:
	factory.debugger_mark_sec = -1.0
	factory.debugger_motion_sec = INF
	factory.debugger_text_size = 0
	factory.debugger_hit_color = Color(NAN, 0, 0)
	factory.debugger_z_index = 5000
	expect_error_sequence([
		"BulletFactory2D: debugger_mark_sec must be a finite number >= 0, keeping the old value.",
		"BulletFactory2D: debugger_motion_sec must be a finite number >= 0, keeping the old value.",
		"BulletFactory2D: debugger_text_size must be between 4 and 512, keeping the old value.",
		"BulletFactory2D: debugger_hit_color must be a finite color, keeping the old value.",
		"BulletFactory2D: debugger_z_index must be between -4096 and 4096, keeping the old value.",
	])
	assert_eq([factory.debugger_mark_sec, factory.debugger_motion_sec, factory.debugger_text_size, factory.debugger_z_index], [0.6, 0.0, 14, 999], "the defaults stand")
	assert_true(factory.debugger_draw_inactive, "waiting bullets are drawn by default")
	assert_true(factory.debugger_inspect_at_mouse, "the card opens by default")


## A bullet is hit by the same things at the same time with and without it.
func test_it_changes_nothing() -> void:
	var seen := []
	for on: bool in [false, true]:
		if on:
			_on()
			factory.debugger_draw_labels = true
			factory.debugger_draw_stats = true
			factory.debugger_motion_sec = 0.3
		var hits := []
		var wall := make_wall(Vector2(150, 0), Vector2(20, 60))
		var note := func(_b: Node, v: BulletVolley2D, i: int) -> void: hits.append([hits.size(), i, v.get_bullet_transform(i)])
		factory.body_entered.connect(note)
		var d := H.make_flight_data(H.transforms_at([Vector2.ZERO, Vector2(0, 20), Vector2(0, 100)]), 333.0, 1.0)
		d.collision_mask = 4
		d.monitorable = true
		var v := factory.spawn_volley(d)
		await idle(40)
		hits.append(origins(v))
		seen.append(hits)
		await idle(60)
		factory.body_entered.disconnect(note)
		wall.free()
	assert_eq(seen[1], seen[0], "same hits, same places")
	assert_gt((seen[0] as Array).size(), 2, "there were hits")
