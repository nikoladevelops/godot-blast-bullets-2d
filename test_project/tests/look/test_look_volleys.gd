extends BlastTest
## What a volley with a BulletLook2D hands the graphics card, read back from
## its MultiMesh: the pose in bullet sizes, the way of the last tick in the two
## floats Godot leaves unused, and velocity (or its path: test_look_paths.gd),
## clock and seed in INSTANCE_CUSTOM. Also the format's life: colors, the pool, set_look in
## flight, interpolation, teleports, wakes, live edits.

const DT := 1.0 / 60.0
const TOLERANCE := 0.001


func _look(preset := BulletLook2D.PRESET_ICE_SHARD) -> BulletLook2D:
	return BulletLook2D.create_preset(preset)


## A look that leaves nothing behind: the shader gets the velocity itself.
func _bodies() -> BulletLook2D:
	var look := BulletLook2D.new()
	look.layers = [LookBody2D.new(), LookSatellites2D.new()]
	return look


func _data(n := 4, speed := 300.0, look: BulletLook2D = null) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, speed, 30.0)
	d.texture_size = Vector2(32, 20)
	d.look = look if look != null else _look()
	return d


## The Compatibility renderer keeps INSTANCE_CUSTOM as half floats.
static func _half(x: float) -> float:
	var bytes := PackedByteArray([0, 0])
	bytes.encode_half(0, x)
	return bytes.decode_half(0)


## Bullet i as the shader reads it.
static func _drawn(v: BulletVolley2D, i: int) -> Dictionary:
	var buf := v.multimesh.buffer
	var stride := buf.size() / v.get_amount_bullets()
	var b := i * stride
	var c := b + stride - 4
	var w := absf(_half(buf[c + 3]))
	var z := absf(_half(buf[c + 2]))
	var twos := 0
	while z >= 2.0:
		z /= 2.0
		twos += 1
	return {
		"x": Vector2(buf[b], buf[b + 4]), "y": Vector2(buf[b + 1], buf[b + 5]), "origin": Vector2(buf[b + 3], buf[b + 7]),
		"step": Vector2(buf[b + 2], buf[b + 6]), "wake": Vector2(buf[c], buf[c + 1]),
		"clock": fmod(w - 1.0, 32.0) + z - 1.0, "is_old": buf[c + 3] < 0.0,
		"seed": (int(w - 1.0) / 32) % 16 + (16 if buf[c + 2] < 0.0 else 0) + twos * 32,
		"color": Color(buf[b + 8], buf[b + 9], buf[b + 10], buf[b + 11]) if stride == 16 else Color.WHITE,
	}


func test_a_dressed_volley_is_drawn_by_its_look() -> void:
	var d := _data()
	d.mesh = QuadMesh.new()
	d.material = CanvasItemMaterial.new()
	var v := factory.spawn_volley(d)
	assert_true(v.multimesh.use_custom_data, "the shader's numbers")
	assert_false(v.multimesh.use_colors, "no colors asked for")
	assert_eq(v.multimesh.buffer.size(), 4 * 12, "eight floats and four of the look")
	assert_true(v.multimesh.mesh is ArrayMesh, "the look's own quads, not the data's mesh")
	assert_true(v.material is ShaderMaterial, "the look's shader, not the data's material")
	assert_eq(v.get_look(), d.look, "readable")
	assert_eq(v.debug_check_invariants(), "", "books")


func test_every_number_the_shader_gets_is_the_bullets() -> void:
	var d := _data(3, 300.0, _bodies())
	d.transforms = [Transform2D(0.0, Vector2(10, 20)), Transform2D(0.7, Vector2(50, -20)), Transform2D(-2.0, Vector2(-80, 5))]
	var v := factory.spawn_volley(d)
	for i in 3: # before its first tick: standing at the muzzle, ready to fly
		var at_muzzle := _drawn(v, i)
		assert_almost_eq(at_muzzle.origin, v.get_bullet_transform(i).origin, Vector2(TOLERANCE, TOLERANCE), "%d: at the muzzle" % i)
		assert_eq(at_muzzle.step, Vector2.ZERO, "%d: came from nowhere" % i)
		assert_almost_eq(at_muzzle.wake, v.get_bullet_velocity(i), Vector2(0.01, 0.01), "%d: knows where it will fly" % i)
		assert_eq(at_muzzle.clock, 0.0, "%d: just fired" % i)
	step_factory(6)
	for i in 3:
		var pose := v.get_bullet_transform(i)
		var drawn := _drawn(v, i)
		assert_almost_eq(drawn.origin, pose.origin, Vector2(0.01, 0.01), "%d: where it is" % i)
		assert_almost_eq(drawn.x, pose.x * 32.0, Vector2(0.01, 0.01), "%d: as long as the bullet" % i)
		assert_almost_eq(drawn.y, pose.y * 20.0, Vector2(0.01, 0.01), "%d: as wide as the bullet" % i)
		assert_almost_eq(drawn.step, v.get_bullet_velocity(i) * DT, Vector2(0.01, 0.01), "%d: the way of its last tick" % i)
		assert_almost_eq(drawn.wake, v.get_bullet_velocity(i), Vector2(0.1, 0.1), "%d: a steady flight" % i)
		assert_almost_eq(drawn.clock, 6.0 * DT, TOLERANCE, "%d: six ticks old" % i)
		assert_eq(drawn.seed, v.debug_get_bullet_look_info(i)["seed"], "%d: its dice" % i)


## Its number in the MultiMesh is no property of a bullet: y-sorted, it is drawn
## in another row all the time, and its flames must not jump.
func test_a_bullet_keeps_its_own_dice() -> void:
	var d := _data(200, 0.0)
	d.max_life_time = 100.0
	var v := factory.spawn_volley(d)
	var first := range(200).map(func(i: int) -> int: return _drawn(v, i).seed)
	var seen := {}
	for dice: int in first:
		seen[dice] = true
		assert_between(dice, 0, 511, "in range")
	assert_gt(seen.size(), 120, "a crowd without twins")
	for turn in 60: # past the end of the clock, at every part of a second
		step_factory(1, 0.5999)
		if range(200).map(func(i: int) -> int: return _drawn(v, i).seed) != first:
			assert_true(false, "other dice after %.4f s" % (0.5999 * (turn + 1)))
			break
	for preset in [BulletLook2D.PRESET_FIREBALL, BulletLook2D.PRESET_FROST_ORB, BulletLook2D.PRESET_ICE_SHARD]:
		var code := (factory.spawn_volley(_data(1, 0.0, _look(preset))).material as ShaderMaterial).shader.code
		assert_false(code.contains("INSTANCE_ID"), "never by the number")


func test_the_clock_starts_over_and_the_bullet_stays_old() -> void:
	var d := _data(1, 0.0)
	d.max_life_time = 100.0
	var v := factory.spawn_volley(d)
	for i in 127:
		step_factory(1, 0.25)
	assert_false(_drawn(v, 0).is_old, "31.75 s")
	step_factory(2, 0.25)
	assert_true(_drawn(v, 0).is_old, "older than the clock is long: its particles stay in the air")
	assert_almost_eq(_drawn(v, 0).clock, 0.25, TOLERANCE, "and the clock runs on")


func test_colors_and_looks_share_a_buffer() -> void:
	var d := _data(3)
	d.use_bullet_colors = true
	d.bullet_colors = [Color.RED, Color.GREEN, Color.BLUE]
	var v := factory.spawn_volley(d)
	assert_eq(v.multimesh.buffer.size(), 3 * 16, "transform, color, look")
	step_factory(2)
	assert_eq([_drawn(v, 0).color, _drawn(v, 1).color, _drawn(v, 2).color], [Color.RED, Color.GREEN, Color.BLUE], "each its own")
	v.set_bullet_color(1, Color.WHITE)
	await idle(1)
	assert_eq(_drawn(v, 1).color, Color.WHITE, "changed in flight")
	assert_almost_eq(_drawn(v, 1).x, Vector2(32, 0), Vector2(0.01, 0.01), "and still drawn")


func test_a_look_is_put_on_changed_and_taken_off_in_flight() -> void:
	var d := _data(3)
	d.look = null
	d.use_bullet_colors = true
	d.bullet_colors = [Color.RED, Color.GREEN, Color.BLUE]
	var v := factory.spawn_volley(d)
	step_factory(3)
	var fire := _look(BulletLook2D.PRESET_FIREBALL)
	for look: BulletLook2D in [fire, _look(BulletLook2D.PRESET_SMOKE), null, fire]:
		var before := v.get_bullet_transform(1).origin
		v.set_look(look)
		assert_eq(v.get_look(), look, "worn")
		assert_eq(v.debug_check_invariants(), "", "books after the change")
		assert_eq(v.multimesh.use_custom_data, look != null, "the format follows")
		assert_eq(v.multimesh.buffer.size(), 3 * (16 if look != null else 12), "the buffer follows")
		assert_almost_eq(_drawn(v, 1).origin, before, Vector2(0.01, 0.01), "drawn at once, in its place")
		if look == null:
			assert_true(v.multimesh.mesh is QuadMesh, "the plain picture again")
			assert_null(v.material, "without the look's shader")
			var buf := v.multimesh.buffer
			assert_eq(Color(buf[20], buf[21], buf[22], buf[23]), Color.GREEN, "the colors moved over")
		else:
			assert_eq(_drawn(v, 1).color, Color.GREEN, "the colors moved over")
		step_factory(2)
		assert_almost_eq(_drawn(v, 1).origin, v.get_bullet_transform(1).origin, Vector2(0.01, 0.01), "and it flies on")
	assert_eq(v.get_active_bullet_count(), 3, "nobody was lost")
	expect_no_errors()


func test_a_frozen_bullet_stays_hidden_when_the_look_changes() -> void:
	var v := factory.spawn_volley(_data(3))
	step_factory(2)
	v.disable_bullet(1)
	v.set_look(_look(BulletLook2D.PRESET_ORB))
	assert_eq(_drawn(v, 1).x, Vector2.ZERO, "still hidden")
	step_factory(10)
	v.enable_bullet(1)
	await idle(1)
	var woken := _drawn(v, 1)
	assert_almost_eq(woken.x, Vector2(32, 0), Vector2(0.01, 0.01), "back")
	assert_lt(woken.clock, 0.05, "as a fresh bullet: its trail starts here")
	assert_lt(woken.step.length(), 6.0, "without a streak from where it froze")


func test_dressed_volleys_have_their_own_pool_bucket() -> void:
	var first := factory.spawn_volley(_data(3))
	step_factory(3)
	first.clear_all_bullets()
	assert_true(first.is_pooled(), "parked in the pool")
	assert_null(first.get_look(), "without its look")
	assert_eq(first.debug_check_invariants(), "", "clean")
	var plain := _data(3)
	plain.look = null
	assert_ne(factory.spawn_volley(plain), first, "a plain shot needs another format")
	var again := factory.spawn_volley(_data(3, 300.0, _look(BulletLook2D.PRESET_MAGMA)))
	assert_eq(again, first, "another look takes it")
	assert_eq(_drawn(again, 2).clock, 0.0, "its clock starts over")
	assert_eq(_drawn(again, 2).step, Vector2.ZERO, "nothing of the old flight is left")
	assert_almost_eq(_drawn(again, 2).origin, Vector2(48, 0), Vector2(TOLERANCE, TOLERANCE), "in its new place")


func test_a_volley_dressed_in_flight_goes_back_where_it_came_from() -> void:
	var plain := _data(3)
	plain.look = null
	for dressed: BulletVolleyData2D in [plain, _data(3)]:
		factory.free_bullets_pool()
		for shot in 4:
			factory.debug_reset_pool_stats()
			var v := factory.spawn_volley(dressed)
			step_factory(2)
			v.set_look(_look(BulletLook2D.PRESET_FIREBALL) if dressed == plain else null)
			step_factory(2)
			v.clear_all_bullets()
			assert_eq(v.debug_check_invariants(), "", "books in the pool")
			assert_eq(factory.debug_get_pool_hit_stats()["misses"], 1 if shot == 0 else 0, "shot %d comes from the pool" % shot)
		assert_eq(factory.debug_get_bullets_pool_amount(), 1, "one volley was enough")


func test_pools_are_filled_for_looks() -> void:
	var d := _data(5)
	var key: VolleyPoolKey2D = factory.debug_expected_pool_key(d)
	assert_true(key.use_look, "the key says it")
	factory.populate_bullets_pool(key, d, 3)
	assert_eq(factory.debug_get_bullets_pool_amount(), 3, "warm")
	factory.debug_reset_pool_stats()
	factory.spawn_volley(d)
	assert_eq(factory.debug_get_pool_hit_stats()["misses"], 0, "and used")
	key.use_look = false
	factory.populate_bullets_pool(key, d, 1)
	expect_error_sequence(["populate_bullets_pool key mismatch: the spawn data has a look but the key has use_look off. No instances were created."])


func test_volleys_with_one_look_share_what_draws_them() -> void:
	var look := _look()
	var a := factory.spawn_volley(_data(2, 300.0, look))
	var b := factory.spawn_volley(_data(7, 100.0, look))
	assert_eq(a.material, b.material, "one material")
	assert_eq(a.multimesh.mesh, b.multimesh.mesh, "one mesh")
	assert_eq(factory.debug_get_look_stats()["looks"], 1, "one look")
	factory.spawn_volley(_data(2))
	assert_eq(factory.debug_get_look_stats()["looks"], 2, "the same preset made twice is two looks")


func test_a_live_edit_reaches_bullets_in_flight() -> void:
	var look := _look(BulletLook2D.PRESET_ORB)
	var v := factory.spawn_volley(_data(2, 300.0, look))
	var mesh: Mesh = v.multimesh.mesh
	var one := (mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX] as PackedVector2Array).size()
	var sparks := LookParticles2D.new()
	sparks.count = 10
	look.layers = look.layers + [sparks]
	step_factory(1)
	assert_eq(v.multimesh.mesh, mesh, "the same mesh object")
	assert_eq((mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX] as PackedVector2Array).size(), one + 40, "with ten quads more")
	sparks.count = 3
	step_factory(1)
	assert_eq((mesh.surface_get_arrays(0)[Mesh.ARRAY_VERTEX] as PackedVector2Array).size(), one + 12, "a layer's own edit counts too")


func test_a_bullet_without_art_is_as_big_as_its_hitbox() -> void:
	var d := _data(1)
	d.sprite_frames = null
	d.texture_size = Vector2.ZERO
	var circle := H.make_circle_shape(9.0)
	var box := RectangleShape2D.new()
	box.size = Vector2(40, 12)
	var capsule := CapsuleShape2D.new()
	capsule.radius = 5.0
	capsule.height = 30.0
	for pair in [[circle, Vector2(18, 18)], [box, Vector2(40, 12)], [capsule, Vector2(10, 30)]]:
		d.collision_shape = pair[0]
		var drawn := _drawn(factory.spawn_volley(d), 0)
		assert_almost_eq(Vector2(drawn.x.length(), drawn.y.length()), pair[1], Vector2(0.01, 0.01), "%s" % pair[0])
	expect_warning_sequence([], "a look is something to see")


func test_a_teleport_leaves_no_streak() -> void:
	var v := factory.spawn_volley(_data(2))
	step_factory(5)
	v.teleport_bullet(0, Vector2(900, 500))
	await idle(1)
	var there := _drawn(v, 0)
	assert_almost_eq(there.origin, v.get_bullet_transform(0).origin, Vector2(6, 6), "drawn in its new place")
	assert_lt(there.step.length(), 6.0, "nothing led there")
	step_factory(1)
	assert_lt(_drawn(v, 0).wake.length(), 400.0, "and its velocity never jumped")


func test_a_frozen_world_keeps_every_bullet_pointing_where_it_flew() -> void:
	var v := factory.spawn_volley(_data(1))
	step_factory(5)
	var before := _drawn(v, 0)
	factory.time_scale = 0.0
	step_factory(3)
	var held: Dictionary = _drawn(v, 0)
	assert_eq(held.origin, before.origin, "it stands")
	assert_eq(held.clock, before.clock, "so does its clock")
	assert_eq(held.wake, before.wake, "it keeps its velocity")
	assert_lt(held.step.length(), 0.01, "it does not glide")
	assert_gt(held.step.length(), 0.0, "but knows its front")
	assert_almost_eq(held.step.angle(), before.step.angle(), 0.001, "the same one")


func test_interpolated_looks_glide_in_the_shader() -> void:
	factory.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	var d := _data(2)
	d.all_bullet_rotation_data = [H.make_rotation(3.0), H.make_rotation(0.0)]
	var v := factory.spawn_volley(d)
	step_factory(4)
	await idle(1)
	await get_tree().create_timer(0.0).timeout # after this frame was drawn
	var straight := _drawn(v, 1)
	assert_almost_eq(straight.origin, v.get_bullet_transform(1).origin, Vector2(0.01, 0.01), "the end of the step: `back` does the rest")
	assert_almost_eq(straight.step, v.get_bullet_velocity(1) * DT, Vector2(0.02, 0.02), "and the way back")
	var turned := _drawn(v, 0)
	assert_almost_eq(turned.origin, v.get_bullet_transform(0).origin, Vector2(0.01, 0.01), "a spinning one glides the same way")
	var angle := absf(angle_difference(turned.x.angle(), v.get_bullet_transform(0).get_rotation()))
	assert_almost_eq(angle, 3.0 * DT, 0.002, "its turn is drawn between the ticks (headless: at the start of one)")


func test_a_moved_factory_draws_its_looks_in_place() -> void:
	factory.position = Vector2(100, 50)
	factory.rotation = 0.6
	factory.scale = Vector2(2.0, 1.5)
	var v := factory.spawn_volley(_data(3))
	step_factory(4)
	var node := v.get_global_transform()
	for i in 3:
		var drawn := _drawn(v, i)
		var pose := v.get_bullet_transform(i)
		assert_almost_eq(node * (drawn.origin as Vector2), pose.origin, Vector2(0.05, 0.05), "place %d" % i)
		assert_almost_eq(node.basis_xform(drawn.x), pose.x * 32.0, Vector2(0.05, 0.05), "axes %d" % i)
		assert_almost_eq(node.basis_xform(drawn.step), v.get_bullet_velocity(i) * DT, Vector2(0.05, 0.05), "way %d" % i)


func test_split_children_and_pickups_wear_the_look() -> void:
	var d := _data(2)
	var v := factory.spawn_volley(d)
	var split := BulletSplitData2D.new()
	var stage := BulletSplitStage2D.new()
	stage.count = 3
	split.stages = [stage]
	v.split_set_data(split, d)
	step_factory(2)
	v.split_bullet(0)
	step_factory(2)
	var children := factory.get_active_volleys().filter(func(x: BulletVolley2D) -> bool: return x != v)
	assert_eq(children.size(), 1, "one burst of children")
	assert_eq((children[0] as BulletVolley2D).get_look(), d.look, "in their parent's look")
	var gem := BulletPickupData2D.new()
	gem.look = _look(BulletLook2D.PRESET_HOLY_STAR)
	var target := make_foe(Vector2(0, 300))
	factory.convert_bullets_in_circle_to_pickups(Vector2.ZERO, 5000.0, gem, target)
	var worn := {}
	for x: BulletVolley2D in factory.get_active_volleys():
		worn[x.get_look()] = true
	assert_eq(worn.keys(), [gem.look], "every pickup sparkles")


func test_a_pooled_handle_refuses_a_look() -> void:
	var v := factory.spawn_volley(_data(1))
	v.clear_all_bullets()
	v.set_look(_look())
	expect_errors_containing("set_look", 1)
	assert_null(v.get_look(), "nothing worn")


func test_every_preset_flies_and_ends_without_a_word() -> void:
	for preset in range(1, BulletLook2D.get_preset_names().size()):
		var look := _look(preset)
		assert_eq(look.get_matching_preset(), preset, "%s knows itself" % BulletLook2D.get_preset_names()[preset])
		var v := factory.spawn_volley(_data(2, 200.0, look))
		step_factory(3)
		v.clear_bullet(0)
		v.set_bullet_life_time_left(1, 0.01)
		step_factory(3)
		assert_true(v.is_pooled(), "%s: over" % BulletLook2D.get_preset_names()[preset])
	step_factory(400)
	assert_eq(factory.debug_get_look_stats()["ghosts"], 0, "the air is clear again")
	expect_no_errors()


func test_unused_looks_are_forgotten() -> void:
	var look := _look()
	var held: WeakRef = weakref(look)
	var v := factory.spawn_volley(_data(1, 300.0, look))
	v.clear_all_bullets()
	look = null
	assert_not_null(held.get_ref(), "kept for the next shot")
	step_factory(1500)
	assert_null(held.get_ref(), "but not forever")
	assert_eq(factory.debug_get_look_stats()["looks"], 0, "the factory's books agree")
	look = _look()
	held = weakref(look)
	factory.spawn_volley(_data(1, 300.0, look))
	look = null
	factory.reset()
	assert_null(held.get_ref(), "a reset forgets at once")


## A look that was edited in place is heard when it is read: its `changed`
## handlers run at the start of a shot, a dressing, a burst or a pool fill.
func test_whatever_a_handler_of_a_look_frees_is_survived(channel: int = use_parameters([0, 1, 2, 3, 4])) -> void:
	for victim in 3:
		var look := _look(BulletLook2D.PRESET_FROST_ORB)
		var burst := LookBurst2D.new()
		burst.layers = [LookParticles2D.new()]
		var d := _data(4)
		d.look = look
		var world := factory if victim < 2 else add(BulletFactory2D.new()) as BulletFactory2D
		var v := world.spawn_volley(d)
		world.debug_advance_time(1.0 / 60.0)
		var calls := [0]
		var strike := func() -> void:
			calls[0] += 1
			if calls[0] > 1:
				return
			match victim:
				0: v.free() # refused inside a callback: gone at the end of the frame
				1: factory.clear_active_bullets()
				2: world.free()
		look.changed.connect(strike)
		burst.changed.connect(strike)
		burst.layers.append(LookBody2D.new()) # in place: heard when it is read
		look.layers.append(LookBody2D.new())
		match channel:
			0: world.spawn_volley(d)
			1: v.set_look(look)
			2: world.play_burst(burst, Vector2.ZERO)
			3: world.populate_bullets_pool(factory.debug_expected_pool_key(d), d, 2)
			4:
				var sp := make_spawner(d, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 5)
				sp.bullet_factory_path = sp.get_path_to(world)
				sp.shoot_once()
				sp.queue_free()
		assert_gt(calls[0], 0, "channel %d, victim %d: the handler ran" % [channel, victim])
		await idle(2)
		assert_eq(is_instance_valid(v), victim == 1, "the volley")
		assert_eq(is_instance_valid(world), victim != 2, "the factory")
		look.changed.disconnect(strike)
		burst.changed.disconnect(strike)
		if victim < 2:
			step_factory(3)
			assert_eq(factory.debug_assert_no_dangling().get("ok"), true, "books")


## The last holder of a look lets go of it while its script says farewell.
func test_a_look_that_strikes_as_it_goes() -> void:
	var farewell := GDScript.new()
	farewell.source_code = "extends BulletLook2D\nvar strike: Callable\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and strike.is_valid():\n\t\tstrike.call()\n"
	farewell.reload()
	for by_script in [true, false]:
		var d := _data(2)
		var look: BulletLook2D = farewell.new()
		look.layers = [LookBody2D.new()]
		d.look = look
		var v := factory.spawn_volley(d)
		var struck := [0]
		look.set("strike", func() -> void:
			struck[0] += 1
			if is_instance_valid(v):
				v.queue_free())
		d.look = null
		look = null
		if by_script:
			v.set_look(_look(BulletLook2D.PRESET_ORB))
		else:
			v.clear_all_bullets()
		for i in 1300: # a look nobody wears is kept for a while
			factory.debug_advance_time(1.0 / 60.0)
		await idle(2)
		assert_eq(struck[0], 1, "it is let go of, once")
		assert_eq(factory.debug_assert_no_dangling().get("ok"), true, "books")


## Regression (sanitizer run): a bullet too fast for float32 squares left NaN in
## the numbers its picture is made of, for the rest of its life. Fired that fast
## it began with a wake no easing gets rid of.
func test_absurd_speeds_never_spoil_the_picture(fired_so_fast: bool = use_parameters([false, true])) -> void:
	for speed: float in [1e6, 1e18, 1e25, 1e37]:
		var d := _data(1, speed if fired_so_fast else 300.0)
		d.all_bullet_speed_data[0].max_speed = 0.0 # no limit
		d.look = _look(BulletLook2D.PRESET_FIREBALL)
		var v := factory.spawn_volley(d)
		v.set_bullet_speed(0, speed)
		assert_lte((v.debug_get_bullet_look_info(0)["wake"] as Vector2).length(), 60001.0, "%s px/s: as fast as the shader can be told" % speed)
		step_factory(3)
		assert_lte((v.debug_get_bullet_look_info(0)["wake"] as Vector2).length(), 60001.0, "%s px/s, in flight" % speed)
		v.teleport_bullet(0, Vector2.ZERO)
		v.set_bullet_speed(0, 100.0)
		step_factory(60)
		var info := v.debug_get_bullet_look_info(0)
		assert_almost_eq((info["wake"] as Vector2).length(), 100.0, 5.0, "slow again after %s px/s: its wake is that of its speed" % speed)
		assert_true(v.debug_get_look_path_place(0, 0.5).is_finite(), "and so is the way it left")


## A volley data with a mesh and a shader of its own.
func _own_picture(look: BulletLook2D) -> BulletVolleyData2D:
	var d := H.make_volley_data(4, 300.0, 30.0)
	var quad := QuadMesh.new()
	quad.size = Vector2(3, 5)
	d.mesh = quad
	var shader := Shader.new()
	shader.code = "shader_type canvas_item;\ninstance uniform float glow = 0.0;\nvoid fragment() { COLOR.r += glow; }"
	var material := ShaderMaterial.new()
	material.shader = shader
	d.material = material
	d.instance_shader_parameters = {"glow": 0.75}
	d.look = look
	return d


func test_a_look_taken_off_gives_the_own_mesh_and_material_back(fired_in_it = use_parameters([false, true])) -> void:
	var d := _own_picture(_look() if fired_in_it else null)
	var v := factory.spawn_volley(d)
	if not fired_in_it:
		v.set_look(_look())
	assert_ne(v.material, d.material, "the look draws")
	v.set_look(_bodies()) # from one look into another
	step_factory(2)
	v.set_look(null)
	assert_same(v.multimesh.mesh, d.mesh)
	assert_same(v.material, d.material)
	assert_eq(v.get_instance_shader_parameter(&"glow"), 0.75)
	# Again: what comes back is still its own.
	v.set_look(_look())
	v.set_look(null)
	assert_same(v.multimesh.mesh, d.mesh)
	assert_same(v.material, d.material)
	expect_no_errors()


func test_the_next_life_does_not_get_the_own_picture_of_the_last() -> void:
	var d := _own_picture(_look())
	var kept: WeakRef = weakref(d.material)
	var v := factory.spawn_volley(d)
	factory.clear_active_bullets()
	step_factory(2)
	d = null
	assert_null(kept.get_ref(), "the pool holds nothing of it")
	var again := factory.spawn_volley(_data())
	assert_same(again, v)
	again.set_look(null)
	assert_null(again.material)
	assert_almost_eq((again.multimesh.mesh as QuadMesh).size.abs(), Vector2(32, 20), Vector2(0.01, 0.01))
	expect_no_errors()
