extends BlastTest
## Every public setter hammered with hostile input (NaN/Inf/null/OOB/empty/
## degenerate) plus adversarial ticks (freed targets mid-flight, teleport and
## disable storms, pool churn, maxed queues). Contract: never crash, never
## NaN-poison a volley, siblings intact. Hostile calls must fail loud.


## A script GrazeZone2D whose PREDELETE frees its volley while the volley is
## dropping the zone Ref (graze_clear/graze_arm): the same owner-free hazard
## the release path guards against.
class HostileZone extends GrazeZone2D:
	var target: Node

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE and is_instance_valid(target):
			target.free()


## Same hazard for the sound entries: sound_set_effects disarms the old list.
class HostileSound extends BulletSoundData2D:
	var target: Node

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE and is_instance_valid(target):
			target.free()


## Replacing a split chain drops the old one: its PREDELETE may free the volley.
class HostileSplit extends BulletSplitData2D:
	var target: Node

	func _notification(what: int) -> void:
		if what == NOTIFICATION_PREDELETE and is_instance_valid(target):
			target.free()


func _finite_volley(v: BulletVolley2D) -> bool:
	for i in v.get_amount_bullets():
		if not v.get_bullet_transform(i).is_finite() or not v.get_bullet_direction(i).is_finite() \
				or not v.get_bullet_velocity(i).is_finite():
			return false
	return true


func _wob(amp: float) -> BulletWobbleData2D:
	var w := BulletWobbleData2D.new()
	w.enabled = true
	w.amplitude = amp
	w.frequency_hz = 2.0
	return w


func test_hostile_spawn_data() -> void:
	var d := H.make_volley_data(3, 100.0)
	d.all_bullet_speed_data = [null, H.make_speed(150.0), null]
	d.all_bullet_rotation_data = [null, null, null]
	d.all_bullet_curves_data = [null, null, null]
	d.all_bullet_wobble_data = [null, null, null]
	d.all_bullet_gravity = [Vector2(NAN, NAN), Vector2(INF, 0), Vector2.ZERO]
	var v: BulletVolley2D = factory.spawn_volley(d)
	swallow_errors()
	assert_not_null(v, "hostile spawn returns a volley")
	assert_true(_finite_volley(v), "hostile spawn stays finite")
	assert_almost_eq(v.get_bullet_speed_data(1).speed, 150.0, 0.01, "valid slot survives null siblings")
	assert_almost_eq(v.get_bullet_speed_data(0).speed, 0.0, 0.01, "null slot 0 reads default 0")
	assert_almost_eq(v.get_bullet_speed_data(2).speed, 0.0, 0.01, "null slot 2 reads default 0")


func test_hostile_live_setters() -> void:
	var v: BulletVolley2D = quick_volley(3, 200.0)
	var keep_dir: Vector2 = v.get_bullet_direction(0)
	var keep_spd: float = v.get_bullet_speed_data(0).speed
	v.set_bullet_direction(0, Vector2(NAN, NAN))
	v.set_bullet_direction(0, Vector2(INF, INF))
	v.set_bullet_direction(0, Vector2.ZERO)
	v.set_bullet_speed_data(0, null)
	expect_any_error("hostile direction/speed writes fail loud", 4)
	assert_almost_eq(v.get_bullet_speed_data(0).speed, keep_spd, 0.01, "null speed rejected")
	v.set_bullet_speed_data(0, H.make_speed(321.0))
	assert_almost_eq(v.get_bullet_speed_data(0).speed, 321.0, 0.01, "valid speed write lands after reject")
	v.set_bullet_speed_data(0, H.make_speed(keep_spd))
	v.bullet_set_gravity(0, Vector2(NAN, 1))
	v.bullet_set_gravity(0, Vector2(INF, INF))
	v.set_gravity(Vector2(NAN, 0))
	v.bullet_set_homing_smoothing(0, NAN)
	v.bullet_set_homing_smoothing(0, -5.0)
	v.set_homing_smoothing(NAN)
	v.set_linear_drag(NAN)
	v.set_linear_drag(-1.0)
	v.bullet_set_velocity(0, Vector2(NAN, NAN))
	v.bullet_set_wobble_data(0, null)
	var dead_wob := BulletWobbleData2D.new()
	dead_wob.enabled = false
	v.bullet_set_wobble_data(0, dead_wob)
	v.set_shared_bullet_wobble_data(dead_wob)
	expect_any_error("hostile setters fail loud", 8)
	assert_eq(v.get_bullet_direction(0), keep_dir, "direction rejects hostile input")
	assert_almost_eq(v.get_bullet_speed_data(0).speed, keep_spd, 0.01, "speed rejects hostile input")
	assert_true(_finite_volley(v), "volley finite after hostile setters")
	await physics(20)
	assert_true(_finite_volley(v), "volley finite after ticks with hostile history")


func test_degenerate_transforms_rejected() -> void:
	var v: BulletVolley2D = quick_volley(2, 200.0)
	var good: Vector2 = v.get_bullet_transform(0).origin
	v.set_bullet_transform(0, Transform2D(Vector2.ZERO, Vector2.ZERO, Vector2.ZERO))
	expect_any_error("zero-scale transform fails loud")
	assert_eq(v.get_bullet_transform(0).origin, good, "zero-scale transform rejected")
	v.set_bullet_transform(0, Transform2D(0.0, Vector2(NAN, NAN)))
	expect_any_error("NaN transform fails loud")
	assert_eq(v.get_bullet_transform(0).origin, good, "NaN transform rejected")
	v.teleport_bullet(0, Vector2(NAN, 0))
	v.teleport_bullet(0, Vector2(INF, INF))
	expect_any_error("NaN teleport fails loud", 2)
	assert_eq(v.get_bullet_transform(0).origin, good, "NaN teleport rejected")
	v.teleport_shift_bullet(0, Vector2(NAN, NAN))
	expect_any_error("NaN shift fails loud")
	assert_eq(v.get_bullet_transform(0).origin, good, "NaN shift rejected")
	v.set_bullet_direction_towards_position(0, v.get_bullet_transform(0).origin)
	swallow_errors()
	assert_true(v.get_bullet_direction(0).is_normalized(), "coincident aim keeps a normalized heading")


func test_freed_targets_mid_flight() -> void:
	var v: BulletVolley2D = quick_volley(3, 250.0)
	v.set_homing_smoothing(6.0)
	v.set_homing_take_control_of_texture_rotation(true)
	for i in 3:
		var t: Node2D = add(Node2D.new())
		t.position = Vector2(300 + 100 * i, -100 * i)
		v.bullet_homing_push_back_node2d_target(i, t)
	v.shared_homing_deque_push_back_global_position_target(Vector2(800, 0))
	v.bullet_enable_orbiting(0, 50.0)
	await physics(10)
	for c in get_children():
		if c is Node2D and not (c is BulletFactory2D):
			c.queue_free()
	await idle(1)
	await physics(30)
	assert_true(_finite_volley(v), "volley finite after all targets freed")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "no dangling after freed targets")


func test_disable_teleport_storm() -> void:
	var v: BulletVolley2D = quick_volley(4, 220.0)
	v.set_homing_smoothing(5.0)
	v.bullet_homing_push_back_global_position_target(0, Vector2(500, 0))
	v.bullet_enable_orbiting(0, 55.0)
	for k in 12:
		v.disable_bullet(k % 4)
		v.teleport_shift_bullet((k + 1) % 4, Vector2(3, -2))
		await physics()
		v.enable_bullet(k % 4)
	swallow_errors()
	assert_true(_finite_volley(v), "volley finite after disable/teleport storm")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "no dangling after storm")


func test_pool_churn() -> void:
	for k in 8:
		var n: int = 2 + (k % 3)
		var d := H.make_volley_data(n, 150.0 + 25.0 * k)
		if k % 2 == 0:
			var wobs: Array = []
			for i in n:
				var wb := BulletWobbleData2D.new()
				wb.enabled = true
				wobs.append(wb)
			d.all_bullet_wobble_data = wobs
		var vv: BulletVolley2D = factory.spawn_volley(d)
		await physics(5)
		assert_true(_finite_volley(vv), "churn volley %d finite" % k)
		for i in vv.get_amount_bullets():
			vv.disable_bullet(i)
		await physics()
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "no dangling after churn")


func test_maxed_deque_timers_collisions() -> void:
	var v: BulletVolley2D = quick_volley(2, 180.0)
	for i in 300:
		v.bullet_homing_push_back_global_position_target(0, Vector2(i, i))
	assert_eq(v.bullet_homing_check_targets_amount(0), 300, "the queue holds every target (no cap)")
	await idle()
	for i in 70:
		v.attach_time_based_function(30.0, func() -> void: pass)
	assert_eq(v.debug_get_timer_count(), 64, "timer cap holds under flood")
	v.set_bullet_max_collision_count(2)
	v.set_bullet_collision_count(0, 999)
	assert_eq(v.get_bullet_collision_count(0), 1, "collision clamps to max-1")
	v.set_bullet_collision_count(0, -99)
	assert_eq(v.get_bullet_collision_count(0), 0, "collision clamps negatives")
	swallow_errors()
	await idle()
	v.detach_all_time_based_functions()
	assert_true(_finite_volley(v), "volley finite after floods")


func test_zero_single_and_mega_volley() -> void:
	var d0 := H.make_volley_data(1, 100.0)
	d0.transforms = []
	var v0: BulletVolley2D = factory.spawn_volley(d0)
	swallow_errors()
	assert_true(v0 == null or v0.get_amount_bullets() <= 1, "empty transforms rejected or empty")
	var v1: BulletVolley2D = quick_volley(1, 300.0)
	await physics(10)
	assert_true(_finite_volley(v1), "single bullet finite")
	var vm: BulletVolley2D = quick_volley(64, 200.0)
	vm.all_bullets_set_wobble_data(_wob(20.0))
	vm.all_bullets_set_gravity(Vector2(0, 300))
	vm.all_bullets_push_back_homing_target(Vector2(900, 0))
	await physics(20)
	assert_true(_finite_volley(vm), "64-bullet full stack finite")


## Neutral value per argument type for the method sweeps below; ints use the
## given probe so the same sweep can hit index 0 and an out-of-range index.
func _sweep_arg(type: int, int_probe: int) -> Variant:
	match type:
		TYPE_INT: return int_probe
		TYPE_FLOAT: return 0.0
		TYPE_BOOL: return false
		TYPE_VECTOR2: return Vector2.ZERO
		TYPE_TRANSFORM2D: return Transform2D()
		TYPE_COLOR: return Color()
		TYPE_STRING: return ""
		TYPE_STRING_NAME: return &""
		TYPE_NODE_PATH: return NodePath()
		TYPE_ARRAY: return []
		TYPE_DICTIONARY: return {}
		TYPE_CALLABLE: return Callable()
		TYPE_PACKED_INT32_ARRAY: return PackedInt32Array()
		TYPE_PACKED_INT64_ARRAY: return PackedInt64Array()
		TYPE_PACKED_FLOAT32_ARRAY: return PackedFloat32Array()
		TYPE_PACKED_VECTOR2_ARRAY: return PackedVector2Array()
	return null


## Calls every bound BulletVolley2D method (internal _-prefixed ones excluded)
## with neutral arguments. Returns how many methods were called.
func _sweep_all_methods(v: BulletVolley2D, int_probe: int) -> int:
	var called := 0
	for m in ClassDB.class_get_method_list("BulletVolley2D", true):
		var method_name := str(m["name"])
		if method_name.begins_with("_"):
			continue
		var args: Array = []
		for a in m["args"]:
			args.append(_sweep_arg(int(a["type"]), int_probe))
		v.callv(method_name, args)
		called += 1
		if not is_instance_valid(v):
			break
	return called


func test_bare_volley_survives_every_method() -> void:
	# A volley created with new() was never spawned: no MultiMesh, no area,
	# zero bullets. Every bound method must fail loud or no-op, never crash.
	for probe in [0, -1, 99]:
		var bare := BulletVolley2D.new()
		add(bare)
		await idle(1)
		var called := _sweep_all_methods(bare, probe)
		assert_gt(called, 200, "every bound method was exercised (probe %d)" % probe)
		assert_true(is_instance_valid(bare), "bare volley survives the sweep (probe %d)" % probe)
		assert_eq(bare.get_amount_bullets(), 0, "still zero bullets (probe %d)" % probe)
		swallow_errors()
		bare.queue_free()
		await idle(1)


func test_live_volley_survives_every_method_out_of_range() -> void:
	# Same sweep on a live volley with out-of-range indexes: nothing may write
	# outside the volley or poison the in-range bullets.
	var v: BulletVolley2D = quick_volley(3, 100.0, 30.0)
	await idle(1)
	var called := _sweep_all_methods(v, 99)
	assert_gt(called, 200, "every bound method was exercised")
	assert_true(is_instance_valid(v), "live volley survives the sweep")
	swallow_errors()
	await physics(5)
	assert_true(_finite_volley(v), "no NaN after the out-of-range sweep")
	swallow_errors()


# ---- Random API storm -----------------------------------------------------------
# Seeded random SEQUENCES of every bound BulletVolley2D method with typed
# arguments (mostly valid, some hostile) on several live volleys (some
# flocking), interleaved with ticks of random length and real frames: the
# state interactions a one-call-per-method sweep never reaches. Contract:
# never crash, never a non-finite bullet, the factory books always balance.

const STORM_SEEDS := [5, 29, 61, 97]
const STORM_STEPS := 250
const STORM_SKIP := ["enable_volley_for_script"] # needs a disabled volley; covered by the pooling suites

var storm_rng := RandomNumberGenerator.new()
var storm_calls := 0
var storm_target: Node2D
var storm_scene: PackedScene


func _storm_object(class_name_hint: String) -> Variant:
	if storm_rng.randf() < 0.15:
		return null
	match class_name_hint:
		"Node2D", "Node":
			return storm_target
		"BulletSpeedData2D":
			return H.make_speed(storm_rng.randf_range(-50, 400), storm_rng.randf_range(0, 800), storm_rng.randf_range(-200, 200))
		"BulletRotationData2D":
			return H.make_rotation(storm_rng.randf_range(-5, 5), storm_rng.randf_range(0, 10), storm_rng.randf_range(-2, 2))
		"BulletWobbleData2D":
			return _wob(storm_rng.randf_range(0, 40))
		"BulletCurvesData2D":
			var c := BulletCurvesData2D.new()
			c.movement_speed_curve = H.make_flat_curve(storm_rng.randf_range(0, 300))
			if storm_rng.randf() < 0.5:
				c.x_direction_curve = H.make_flat_curve(storm_rng.randf_range(-1, 1))
				c.x_direction_curve_mode = (storm_rng.randi() % 2) as BulletCurvesData2D.DirectionCurveMode
			return c
		"BulletFlock2D":
			return H.make_flock(storm_rng.randf_range(0, 3), storm_rng.randf_range(0, 3), storm_rng.randf_range(0, 3))
		"PackedScene":
			return storm_scene
		"Curve2D":
			var c2 := Curve2D.new()
			c2.add_point(Vector2.ZERO)
			c2.add_point(Vector2(storm_rng.randf_range(20, 200), storm_rng.randf_range(-80, 80)))
			return c2
		"Resource":
			return Resource.new()
	return null


func _storm_arg(a: Dictionary, v: BulletVolley2D) -> Variant:
	var n := v.get_amount_bullets()
	match int(a["type"]):
		TYPE_INT:
			return [0, 1, n - 1, -1, n, 99, storm_rng.randi_range(0, maxi(n - 1, 0)), storm_rng.randi_range(0, maxi(n - 1, 0))][storm_rng.randi() % 8]
		TYPE_FLOAT:
			return [0.0, 0.5, 1.0, 2.0, 30.0, 300.0, -1.0, storm_rng.randf_range(-10, 10), NAN, INF][storm_rng.randi() % 10]
		TYPE_BOOL:
			return storm_rng.randf() < 0.5
		TYPE_VECTOR2:
			return Vector2(NAN, 0) if storm_rng.randf() < 0.05 else Vector2(storm_rng.randf_range(-300, 300), storm_rng.randf_range(-300, 300))
		TYPE_TRANSFORM2D:
			return Transform2D(storm_rng.randf_range(-PI, PI), Vector2(storm_rng.randf_range(-300, 300), storm_rng.randf_range(-300, 300)))
		TYPE_COLOR:
			return Color(storm_rng.randf(), storm_rng.randf(), storm_rng.randf(), storm_rng.randf())
		TYPE_STRING, TYPE_STRING_NAME:
			return [&"", &"graze_targets", &"storm"][storm_rng.randi() % 3]
		TYPE_NODE_PATH:
			return NodePath()
		TYPE_ARRAY:
			return []
		TYPE_DICTIONARY:
			return {}
		TYPE_CALLABLE:
			return (func(_a = null, _b = null, _c = null) -> void: storm_calls += 1) if storm_rng.randf() < 0.8 else Callable()
		TYPE_PACKED_INT32_ARRAY:
			return PackedInt32Array([0, storm_rng.randi_range(0, maxi(n - 1, 0))])
		TYPE_PACKED_INT64_ARRAY:
			return PackedInt64Array()
		TYPE_PACKED_FLOAT32_ARRAY:
			return PackedFloat32Array([storm_rng.randf_range(0, 2)])
		TYPE_PACKED_VECTOR2_ARRAY:
			return PackedVector2Array([Vector2(storm_rng.randf_range(-200, 200), 0)])
		TYPE_OBJECT:
			return _storm_object(str(a["class_name"]))
	return null


func _storm_volley(index: int) -> BulletVolley2D:
	var n := storm_rng.randi_range(1, 24)
	var d := H.make_volley_data(n, storm_rng.randf_range(0, 250), 60.0)
	var transforms: Array = []
	for i in n:
		transforms.append(Transform2D(storm_rng.randf_range(-PI, PI), Vector2(storm_rng.randf_range(-100, 300), storm_rng.randf_range(-100, 300))))
	d.transforms = transforms
	var v: BulletVolley2D = factory.spawn_volley(d)
	if index % 2 == 0:
		v.flock_join(H.make_flock(1.5, 1.0, 1.0), storm_rng.randi() % 3)
	return v


func test_random_api_storm_keeps_every_invariant() -> void:
	storm_target = make_graze_target(Vector2(120, 80))
	storm_scene = make_probe_scene()
	var methods: Array = []
	for m in ClassDB.class_get_method_list("BulletVolley2D", true):
		var method_name := str(m["name"])
		if not method_name.begins_with("_") and not (method_name in STORM_SKIP):
			methods.append(m)
	var total_calls := 0
	for sd in STORM_SEEDS:
		storm_rng.seed = sd
		seed(sd)
		var volleys: Array = []
		for k in 4:
			volleys.append(_storm_volley(k))
		for step in STORM_STEPS:
			for k in volleys.size():
				var live: BulletVolley2D = volleys[k]
				if not is_instance_valid(live) or live.debug_get_life_state() == "pooled":
					volleys[k] = _storm_volley(k)
			for c in 3:
				var v: BulletVolley2D = volleys[storm_rng.randi() % volleys.size()]
				var m: Dictionary = methods[storm_rng.randi() % methods.size()]
				var args: Array = []
				for a in m["args"]:
					args.append(_storm_arg(a, v))
				v.callv(str(m["name"]), args)
				total_calls += 1
			if storm_rng.randf() < 0.15:
				await physics(1)
				await idle(1)
			else:
				factory.debug_advance_time([0.0, 1.0 / 60.0, 1.0 / 30.0, 0.25][storm_rng.randi() % 4])
			swallow_errors()
			var where := "seed %d step %d" % [sd, step]
			for v in volleys:
				if is_instance_valid(v) and v.debug_get_life_state() == "active":
					assert_true(_finite_volley(v), "finite bullets, " + where)
			var books: Dictionary = factory.debug_assert_no_dangling()
			if not books["ok"]:
				assert_true(false, "books balance, %s: %s" % [where, books["error"]])
				return
		factory.reset()
		await idle(2)
		swallow_errors()
	assert_gt(total_calls, 2500, "the storm made %d calls" % total_calls)


func test_random_spawner_and_factory_storm_keeps_every_invariant() -> void:
	# The same storm over every bound BulletSpawner2D and BulletFactory2D
	# method (setters, shots, conversions, clears, structural calls on idle
	# points), with flocking spawners firing throughout.
	storm_target = make_graze_target(Vector2(120, 80))
	storm_scene = make_probe_scene()
	var fired: Array = []
	var calls := 0
	for sd in STORM_SEEDS:
		storm_rng.seed = sd
		seed(sd)
		var spawners: Array = []
		for k in 2:
			var sp := make_spawner(H.make_volley_data(storm_rng.randi_range(1, 16), 120.0, 3.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, storm_rng.randi_range(1, 16))
			sp.helper_ring_radius = 30.0
			sp.flock_enabled = true
			sp.flock = H.make_flock(1.5, 1.0, 1.0)
			sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: fired.append(v))
			spawners.append(sp)
		var targets: Array = [] # [object, method dict]
		for cls in ["PatternSpawner2D", "BulletSpawner2D"]: # the spawner and its plugin base
			for m in ClassDB.class_get_method_list(cls, true):
				targets.append(["spawner", m])
		for m in ClassDB.class_get_method_list("BulletFactory2D", true):
			targets.append(["factory", m])
		targets = targets.filter(func(t): return not str(t[1]["name"]).begins_with("_") and not (t[1]["args"] as Array).any(func(a): return int(a["type"]) == TYPE_RID))
		for step in 150:
			for c in 3:
				var pick: Array = targets[storm_rng.randi() % targets.size()]
				var obj: Object = factory
				if pick[0] == "spawner":
					spawners = spawners.filter(func(s): return is_instance_valid(s))
					if spawners.is_empty():
						continue
					obj = spawners[storm_rng.randi() % spawners.size()]
				var args: Array = []
				for a in pick[1]["args"]:
					var arg: Variant = null
					if int(a["type"]) == TYPE_OBJECT and str(a["class_name"]) == "BulletVolley2D":
						fired = fired.filter(func(v): return is_instance_valid(v))
						arg = null if fired.is_empty() else fired[storm_rng.randi() % fired.size()]
					elif int(a["type"]) == TYPE_OBJECT and str(a["class_name"]) == "BulletPickupData2D":
						arg = load("res://tests/common/pickup_test_helpers.gd").coin()
					else:
						var probe_volley: BulletVolley2D = null
						fired = fired.filter(func(v): return is_instance_valid(v))
						if not fired.is_empty():
							probe_volley = fired[0]
						arg = _storm_arg(a, probe_volley) if probe_volley != null else 0
					args.append(arg)
				obj.callv(str(pick[1]["name"]), args)
				calls += 1
			if not factory.is_inside_tree():
				break
			if storm_rng.randf() < 0.2:
				await physics(1)
				await idle(1)
			else:
				factory.debug_advance_time([0.0, 1.0 / 60.0, 1.0 / 30.0][storm_rng.randi() % 3])
			for sp in spawners:
				if is_instance_valid(sp) and storm_rng.randf() < 0.3:
					sp.shoot_once()
			swallow_errors()
			var where := "seed %d step %d" % [sd, step]
			fired = fired.filter(func(v): return is_instance_valid(v))
			for v in fired:
				if v.debug_get_life_state() == "active":
					assert_true(_finite_volley(v), "finite bullets, " + where)
			var books: Dictionary = factory.debug_assert_no_dangling()
			if not books["ok"]:
				assert_true(false, "books balance, %s: %s" % [where, books["error"]])
				return
		factory.set_is_factory_processing_bullets(true)
		factory.time_scale = 1.0
		factory.reset()
		await idle(2)
		swallow_errors()
		for sp in spawners:
			if is_instance_valid(sp):
				sp.queue_free()
		await idle(1)
		fired.clear()
	assert_gt(calls, 1500, "the storm made %d calls" % calls)


# ---- Laser storm ------------------------------------------------------------------
# The same storm over lasers: every bound LaserVolley2D method, every
# LaserSpawner2D (+ PatternSpawner2D) method, every LaserData2D setter (edits
# reach lasers in flight: type switches, reflections, lengths, phases) and the
# factory's laser methods, on live beams, bolts and curvy lasers among
# targets and walls. Contract: never crash, every live laser finite and
# consistent (debug_check_invariants), the books always balance.

const LASER_STORM_STEPS := 150


func _laser_storm_data() -> LaserData2D:
	var d := LaserData2D.create_preset(1 + storm_rng.randi() % 7)
	d.collision_mask = 4
	d.wall_mask = 16 if storm_rng.randf() < 0.5 else 0
	d.charge_sec = [0.0, 0.0625, 0.25][storm_rng.randi() % 3]
	d.active_sec = [0.0, 0.25, 1.0][storm_rng.randi() % 3]
	return d


func _laser_storm_arg(a: Dictionary, beams: int, data: Array) -> Variant:
	var n := String(a["name"])
	match int(a["type"]):
		TYPE_INT:
			return [0, 1, beams - 1, -1, beams, 99, storm_rng.randi_range(0, 8)][storm_rng.randi() % 7]
		TYPE_ARRAY:
			if n == "zones":
				return [H.make_graze_zone([storm_rng.randf_range(5, 60)])] if storm_rng.randf() < 0.8 else []
			if n == "effects":
				return [H.make_sound(BulletSoundData2D.SOUND_ON_HIT)]
			if n == "transforms":
				var t: Array[Transform2D] = []
				for i in storm_rng.randi_range(0, 4):
					t.append(Transform2D(storm_rng.randf_range(-PI, PI), Vector2(storm_rng.randf_range(-100, 300), storm_rng.randf_range(-100, 300))))
				return t
			return [storm_target, Vector2(storm_rng.randf_range(-200, 200), 50)]
		TYPE_OBJECT:
			match String(a["class_name"]):
				"LaserData2D":
					return data[storm_rng.randi() % data.size()]
				"Node2D", "Node":
					return storm_target if storm_rng.randf() < 0.8 else null
				"SpriteFrames":
					return H.make_sprite_frames()
				"Gradient":
					return Gradient.new()
			return _storm_object(String(a["class_name"]))
		TYPE_NIL:
			return [storm_target, Vector2(40, 40), null, 7][storm_rng.randi() % 4]
		TYPE_FLOAT:
			return [0.0, 0.0625, 0.5, 1.0, 30.0, 600.0, -1.0, storm_rng.randf_range(-10, 10), NAN, INF, 1e30][storm_rng.randi() % 11]
		TYPE_BOOL:
			return storm_rng.randf() < 0.5
		TYPE_VECTOR2:
			return Vector2(NAN, 0) if storm_rng.randf() < 0.05 else Vector2(storm_rng.randf_range(-300, 300), storm_rng.randf_range(-300, 300))
		TYPE_TRANSFORM2D:
			return Transform2D(storm_rng.randf_range(-PI, PI), Vector2(storm_rng.randf_range(-300, 300), storm_rng.randf_range(-300, 300)))
		TYPE_RECT2:
			return Rect2(storm_rng.randf_range(-200, 200), storm_rng.randf_range(-200, 200), storm_rng.randf_range(-100, 300), storm_rng.randf_range(-100, 300))
		TYPE_COLOR:
			return Color(storm_rng.randf(), storm_rng.randf(), storm_rng.randf(), storm_rng.randf())
		TYPE_STRING, TYPE_STRING_NAME:
			return ["", "graze_targets", "Storm"][storm_rng.randi() % 3]
		TYPE_NODE_PATH:
			return NodePath() if storm_rng.randf() < 0.5 else NodePath("..")
		TYPE_DICTIONARY:
			return {}
		TYPE_CALLABLE:
			return func(_a = null, _b = null, _c = null) -> void: storm_calls += 1
		TYPE_PACKED_VECTOR2_ARRAY:
			return PackedVector2Array([Vector2(storm_rng.randf_range(-200, 200), 0)])
	return null


func _laser_finite(l: LaserVolley2D) -> String:
	if l.is_pooled():
		return ""
	var why := l.debug_check_invariants()
	if why != "":
		return why
	for i in l.get_beam_count():
		for p in l.get_beam_points(i):
			if not p.is_finite():
				return "beam %d has a non-finite point" % i
	return ""


func test_random_laser_storm_keeps_every_invariant() -> void:
	storm_target = make_graze_target(Vector2(120, 80))
	storm_scene = make_probe_scene()
	make_area(Vector2(160, 0), Vector2(20, 300))
	make_wall(Vector2(320, 0), Vector2(20, 600), 16)
	await idle(2)
	var targets: Array = [] # [kind, method]
	for m in ClassDB.class_get_method_list("LaserVolley2D", true):
		targets.append(["laser", m])
	for cls in ["PatternSpawner2D", "LaserSpawner2D"]:
		for m in ClassDB.class_get_method_list(cls, true):
			targets.append(["spawner", m])
	for m in ClassDB.class_get_method_list("LaserData2D", true):
		if String(m["name"]).begins_with("set_") or String(m["name"]) == "apply_preset":
			targets.append(["data", m])
	for m in ClassDB.class_get_method_list("BulletFactory2D", true):
		if String(m["name"]).contains("laser"):
			targets.append(["factory", m])
	targets = targets.filter(func(t): return not String(t[1]["name"]).begins_with("_") and not (t[1]["args"] as Array).any(func(a): return int(a["type"]) == TYPE_RID))
	var calls := 0
	for sd in STORM_SEEDS:
		storm_rng.seed = sd
		seed(sd)
		var data: Array = [_laser_storm_data(), _laser_storm_data(), _laser_storm_data()]
		var spawners: Array = []
		var lasers: Array = []
		for k in 2:
			var sp := LaserSpawner2D.new()
			sp.set_shooting_enabled(false)
			sp.laser_data = data[k]
			sp.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_RING
			sp.helper_bullets_amount = storm_rng.randi_range(1, 6)
			sp.helper_ring_radius = 20.0
			sp.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_GROUP
			sp.laser_target_group = &"graze_targets"
			add(sp)
			sp.set_bullet_factory(factory)
			sp.laser_fired.connect(func(l: LaserVolley2D, _n: int) -> void: lasers.append(l))
			spawners.append(sp)
		for step in LASER_STORM_STEPS:
			for sp in spawners:
				if is_instance_valid(sp) and storm_rng.randf() < 0.25:
					sp.shoot_once()
			lasers = lasers.filter(func(l): return is_instance_valid(l))
			for c in 3:
				var pick: Array = targets[storm_rng.randi() % targets.size()]
				var obj: Object = factory
				var beams := 1
				match pick[0]:
					"laser":
						if lasers.is_empty():
							continue
						obj = lasers[storm_rng.randi() % lasers.size()]
						beams = (obj as LaserVolley2D).get_beam_count()
					"spawner":
						spawners = spawners.filter(func(s): return is_instance_valid(s))
						if spawners.is_empty():
							continue
						obj = spawners[storm_rng.randi() % spawners.size()]
					"data":
						obj = data[storm_rng.randi() % data.size()]
				var args: Array = []
				for a in pick[1]["args"]:
					args.append(_laser_storm_arg(a, beams, data))
				obj.callv(String(pick[1]["name"]), args)
				calls += 1
			if not factory.is_inside_tree():
				break
			if storm_rng.randf() < 0.2:
				await physics(1)
				await idle(1)
			else:
				factory.debug_advance_time([0.0, 1.0 / 60.0, 1.0 / 16.0, 0.25][storm_rng.randi() % 4])
			swallow_errors()
			var where := "seed %d step %d" % [sd, step]
			for l in lasers.filter(func(x): return is_instance_valid(x)):
				var why := _laser_finite(l)
				if why != "":
					assert_true(false, "laser consistent, %s: %s" % [where, why])
					return
			var books: Dictionary = factory.debug_assert_no_dangling()
			if not books["ok"]:
				assert_true(false, "books balance, %s: %s" % [where, books["error"]])
				return
		factory.set_is_factory_processing_bullets(true)
		factory.time_scale = 1.0
		factory.reset()
		await idle(2)
		swallow_errors()
		for sp in spawners:
			if is_instance_valid(sp):
				sp.queue_free()
		await idle(1)
	assert_gt(calls, 1200, "the storm made %d calls" % calls)


## A live graze_clear/graze_arm drops the old zone Refs: a script zone's
## PREDELETE that frees the volley must be refused (queued), never let the
## release code continue on freed memory.
func test_a_zone_predelete_that_frees_the_volley_is_survived() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 0.0, 30.0))
	var z := HostileZone.new()
	z.ring_count = 1
	z.set_ring_radius(0, 24.0)
	z.target = v
	assert_true(v.graze_set_zones([z], &"graze_targets"), "armed")
	z = null # the volley holds the zone's last Ref
	v.graze_clear()
	await idle(1)
	assert_true(is_instance_valid(factory), "the factory survives")
	assert_false(is_instance_valid(v), "the refused PREDELETE free finished with queue_free")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")
	expect_no_errors()


## A sound entry's PREDELETE that frees the volley, during sound_set_effects'
## disarm of the old list, is refused the same way.
func test_a_sound_predelete_that_frees_the_volley_is_survived() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 0.0, 30.0))
	var s := HostileSound.new()
	s.enabled = true
	assert_true(v.sound_set_effects([s], &"sound_listeners"), "armed")
	s.target = v
	s = null # the volley holds the entry's last Ref
	v.sound_set_effects([], &"sound_listeners") # sound_release drops it
	await idle(1)
	assert_true(is_instance_valid(factory), "the factory survives")
	assert_false(is_instance_valid(v), "the refused PREDELETE free finished with queue_free")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")
	expect_no_errors()


## Replacing a split chain drops the old chain/config: a chain PREDELETE that
## frees the volley must not be followed by writes through `this` (the old
## order wrote split_spawn_data/depth after the drop).
func test_a_split_chain_predelete_that_frees_the_volley_is_survived() -> void:
	var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 0.0, 30.0))
	var data := H.make_volley_data(1, 0.0, 30.0)
	var old := HostileSplit.new()
	old.target = v
	assert_true(v.split_set_data(old, data), "armed with the hostile chain")
	old = null # the volley's config holds the chain's last Ref
	var fresh := BulletSplitData2D.new()
	v.split_set_data(fresh, data) # split_arm drops the old config
	await idle(1)
	assert_true(is_instance_valid(factory), "the factory survives")
	assert_false(is_instance_valid(v), "the chain PREDELETE freed the volley cleanly")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")
	expect_no_errors()


## Every bound volley method that keeps a plugin Resource (or a custom data
## Resource) the volley may hold the last Ref of: a script subclass whose
## PREDELETE frees the volley is installed, the script drops its own Ref,
## then the method replaces it (null, then a plain instance). The drop runs
## that PREDELETE inside the setter (freeing the release way: an exported
## game has no debug lock): the setter must never go on writing
## through the freed volley (AddressSanitizer reports it:
## tools/run_sanitizer_tests.py runs this suite), the factory survives and
## its books balance. Covers flock_join/leave, emitter_set/clear, per-bullet
## and range wobble/curves/custom data, speed/rotation, effect layers, split.
const HOSTILE_DROP_SKIP := ["enable_volley", "convert_to_pickups"] # structural / their own suites
## Abstract engine classes a script cannot extend and instantiate: the
## concrete class a hostile instance extends instead.
const HOSTILE_CONCRETE := {"Shape2D": "CircleShape2D", "Texture2D": "ImageTexture", "Texture": "ImageTexture",
	"Material": "CanvasItemMaterial", "Mesh": "QuadMesh"}


## The Resource class an argument takes (an Object argument or a typed
## Array of them), or "" when it takes none.
func _resource_class_of(a: Dictionary) -> String:
	var c: String = a["class_name"] if a["type"] == TYPE_OBJECT else (str(a["hint_string"]) if a["type"] == TYPE_ARRAY else "")
	if c == "" or not ClassDB.class_exists(c) or not (c == "Resource" or ClassDB.is_parent_class(c, "Resource")):
		return ""
	return HOSTILE_CONCRETE.get(c, c)


func _hostile_of(cls: String, target: Object) -> Object:
	var script := GDScript.new()
	script.source_code = "extends %s\nvar target: Object\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and is_instance_valid(target):\n\t\tBulletFactory2D.debug_free_like_release(target)\n" % cls
	assert_eq(script.reload(), OK, "hostile %s compiles" % cls)
	var r: Object = script.new()
	r.set("target", target)
	if r is BulletWobbleData2D:
		r.enabled = true
	return r


func _drop_args(m: Dictionary, value: Variant, spawner: Node) -> Array:
	var args := []
	for a in m["args"]:
		var n: String = a["name"]
		var t: int = a["type"]
		if n in ["bullet_index", "bullet_index_start"]:
			args.append(0)
		elif n == "bullet_index_end_inclusive":
			args.append(-1)
		elif n == "template_spawner":
			args.append(spawner)
		elif n == "scope":
			args.append(BulletFlock2D.SCOPE_PER_VOLLEY)
		elif n == "child_spawn_data":
			args.append(H.make_volley_data(1, 0.0, 30.0))
		elif t == TYPE_OBJECT:
			args.append(value)
		elif t == TYPE_ARRAY:
			args.append([value] if value != null else [])
		else:
			args.append(type_convert(null, t))
	return args


func test_every_resource_setter_survives_a_predelete_that_frees_the_volley() -> void:
	var tpl := make_spawner(H.make_volley_data(1, 0.0, 1.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	var covered := []
	for m in ClassDB.class_get_method_list("BulletVolley2D", true):
		if m["name"] in HOSTILE_DROP_SKIP:
			continue
		var cls := ""
		for a in m["args"]:
			if _resource_class_of(a) != "":
				cls = _resource_class_of(a)
		if cls == "":
			continue
		for replacement in ["null", "plain"]:
			var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(3, 0.0, 30.0))
			gut.p("hostile drop: %s (%s)" % [m["name"], replacement])
			var hostile: Object = _hostile_of(cls, v)
			v.callv(m["name"], _drop_args(m, hostile, tpl))
			hostile = null # the volley (or its config) holds the last Ref, if it kept one
			var plain: Variant = null if replacement == "null" else ClassDB.instantiate(cls)
			if is_instance_valid(v):
				v.callv(m["name"], _drop_args(m, plain, tpl))
			if is_instance_valid(v) and m["name"] == "flock_join":
				v.flock_leave()
			if is_instance_valid(v) and m["name"] == "emitter_set":
				v.emitter_clear()
			swallow_errors() # refusals of a null argument are not this test's subject
			await idle(1)
			assert_true(is_instance_valid(factory), "%s (%s): the factory survives" % [m["name"], replacement])
			var books: Dictionary = factory.debug_assert_no_dangling()
			assert_true(books.get("ok", false), "%s (%s): books balanced %s" % [m["name"], replacement, books])
			if is_instance_valid(v):
				v.queue_free()
			await idle(1)
		covered.append(m["name"])
	assert_gte(covered.size(), 28, "the sweep reached the resource setters: %s" % [covered])
	for m in ["set_collision_shape_runtime", "set_bullet_movement_pattern_from_curve", "set_modulate_ramp", "play_sprite_animation", "bullet_set_attachment"]:
		assert_has(covered, m, "engine Resource types are swept too")


## enable_volley gives a parked volley fresh data and drops the previous
## life's collision shape: a script shape's PREDELETE may free the volley
## there (the release way), and the rest of the enable must not run on freed
## memory (it crashed with SIGSEGV).
func test_enable_volley_survives_a_shape_predelete_that_frees_the_volley() -> void:
	var d := H.make_volley_data(2, 0.0, 30.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	d.collision_shape = _hostile_of("CircleShape2D", v)
	v.set_collision_shape_runtime(d.collision_shape)
	d.collision_shape = null # the volley holds the shape's last Ref
	v.set_is_auto_pooling_enabled(false)
	for i in v.get_amount_bullets():
		v.disable_bullet(i)
	await idle(1)
	assert_eq(v.debug_get_life_state(), "parked", "a parked volley keeps its last shape")
	var d2 := H.make_volley_data(2, 100.0, 30.0)
	d2.collision_shape = CircleShape2D.new()
	v.enable_volley(d2)
	await idle(1)
	assert_true(is_instance_valid(factory), "the factory survives")
	assert_false(is_instance_valid(v), "the refused free finished with queue_free")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")
	expect_no_errors()


## The next life drops the last life's effect layers before any user code:
## a script layer whose PREDELETE frees the volley ends the enable there (a
## pooled reuse through spawn_volley, a parked volley through enable_volley).
func test_enable_volley_survives_an_effect_layer_predelete_that_frees_the_volley(how: String = use_parameters(["pooled", "parked"])) -> void:
	var d := H.make_volley_data(2, 0.0, 30.0)
	var v: BulletVolley2D = factory.spawn_volley(d)
	var hostile: Object = _hostile_of("EffectLayerData2D", v)
	hostile.set("enabled", true)
	hostile.set("trigger", EffectLayerData2D.EFFECT_ON_CLEAR)
	hostile.set("sprite_frames", H.make_effect_frames(1))
	var layers: Array[EffectLayerData2D] = [hostile]
	v.set_effect_layers(layers)
	hostile = null
	layers.clear() # the volley holds the layer's last Ref
	if how == "parked":
		v.set_is_auto_pooling_enabled(false)
	v.clear_all_bullets()
	await idle(1)
	assert_eq(v.debug_get_life_state(), how, "a drained volley keeps its layers")
	var d2 := H.make_volley_data(2, 100.0, 30.0)
	if how == "parked":
		v.enable_volley(d2)
	else:
		factory.spawn_volley(d2)
	await idle(1)
	assert_true(is_instance_valid(factory), "the factory survives")
	assert_false(is_instance_valid(v), "the volley is gone")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")
	assert_not_null(factory.spawn_volley(H.make_volley_data(2, 100.0, 30.0)), "the factory keeps spawning")


## Every Resource property of the spawners (the factory has none): a script subclass whose PREDELETE frees the node is installed,
## the script drops its own Ref, then the property is replaced (null, then a
## plain instance). The drop runs that PREDELETE inside the setter: the setter
## must never go on through the freed node (set_movement_progress_curve
## called a virtual on it: SIGSEGV).
func test_every_node_resource_property_survives_a_predelete_that_frees_its_node(cls: String = use_parameters(["BulletSpawner2D", "LaserSpawner2D"])) -> void:
	var covered := []
	var probe_node: Node = ClassDB.instantiate(cls)
	var props := []
	for prop in probe_node.get_property_list():
		if not (prop["usage"] & PROPERTY_USAGE_STORAGE):
			continue
		var hint: String = prop["hint_string"]
		var rc := ""
		if prop["type"] == TYPE_OBJECT and prop["hint"] == PROPERTY_HINT_RESOURCE_TYPE:
			rc = hint
		elif prop["type"] == TYPE_ARRAY and prop["hint"] == PROPERTY_HINT_ARRAY_TYPE:
			rc = hint.get_slice(":", 1) if hint.contains(":") else hint
		if prop["name"] in ["script", "material"]: # Godot's own Node properties
			continue
		if rc == "" or not ClassDB.class_exists(rc) or not (rc == "Resource" or ClassDB.is_parent_class(rc, "Resource")):
			continue
		props.append([prop["name"], HOSTILE_CONCRETE.get(rc, rc), prop["type"] == TYPE_ARRAY])
	probe_node.free()
	for entry in props:
		var pname: String = entry[0]
		for replacement in ["null", "plain"]:
			var node: Node = ClassDB.instantiate(cls)
			if node is PatternSpawner2D:
				node.set_shooting_enabled(false)
			add(node)
			await idle(1)
			gut.p("hostile drop: %s.%s (%s)" % [cls, pname, replacement])
			var hostile: Object = _hostile_of(entry[1], node)
			node.set(pname, [hostile] if entry[2] else hostile)
			hostile = null # the node holds the last Ref, if it kept one
			var plain: Variant = null if replacement == "null" else ClassDB.instantiate(entry[1])
			if is_instance_valid(node):
				node.set(pname, ([plain] if plain != null else []) if entry[2] else plain)
			swallow_errors() # refusals of a plain or null value are not this test's subject
			await idle(1)
			assert_true(is_instance_valid(factory), "%s.%s (%s): the test factory survives" % [cls, pname, replacement])
			assert_true(factory.debug_assert_no_dangling().get("ok", false), "%s.%s (%s): books balanced" % [cls, pname, replacement])
			if is_instance_valid(node):
				node.queue_free()
			await idle(1)
		covered.append(pname)
	assert_gte(covered.size(), 4, "%s: the sweep reached its Resource properties: %s" % [cls, covered])
	for pname in ["movement_progress_curve", "graze_zones", "sound_effects"]:
		assert_has(covered, pname, "%s: shared and typed-array properties are swept" % cls)
	gut.p("%s swept: %s" % [cls, covered])


## A node's own deletion drops its member Refs after its PREDELETE (the C++
## destructor): a script Resource among them whose PREDELETE frees that node
## again must be refused, never deleted twice (it crashed with a double free:
## the node is still a valid instance until the engine's ~Object). Every
## plugin node that holds user Resources: volley, laser, both spawners, the
## factory (its one-shot effect bakes keep their layers) and an attachment
## (it keeps the PackedScene it was instantiated from).
func test_a_resource_freeing_its_holder_while_the_holder_is_destroyed_is_refused(holder: String = use_parameters(["volley", "laser", "bullet_spawner", "laser_spawner", "factory", "attachment"])) -> void:
	var t: Array[Transform2D] = [Transform2D.IDENTITY]
	var victim: Node
	match holder:
		"volley":
			victim = factory.spawn_volley(H.make_volley_data(2, 0.0, 30.0))
			(victim as BulletVolley2D).set_shared_bullets_custom_data(_hostile_of("Resource", victim))
		"laser":
			victim = factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.0), t)
			(victim as LaserVolley2D).set_custom_data(_hostile_of("Resource", victim))
		"bullet_spawner":
			victim = make_spawner(H.make_volley_data(2), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
			var data: BulletVolleyData2D = _hostile_of("BulletVolleyData2D", victim)
			data.transforms = [Transform2D()]
			(victim as BulletSpawner2D).spawn_data = data
		"laser_spawner":
			var ls := LaserSpawner2D.new()
			ls.set_shooting_enabled(false)
			ls.laser_data = _hostile_of("LaserData2D", ls)
			add(ls)
			victim = ls
		"factory":
			var f := BulletFactory2D.new()
			add(f)
			await idle(1)
			# A manual one-shot: the factory's bake holds the layer.
			var fx := [_hostile_of("EffectLayerData2D", f)]
			(fx[0] as EffectLayerData2D).sprite_frames = H.make_effect_frames(4, 1.0)
			(fx[0] as EffectLayerData2D).trigger = EffectLayerData2D.EFFECT_ON_HIT
			assert_gte(f.spawn_layer_effect(fx[0], Transform2D.IDENTITY), 0, "the effect plays")
			fx.clear()
			victim = f
		"attachment":
			var script := GDScript.new()
			script.source_code = "extends PackedScene\nvar target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tBulletFactory2D.debug_free_like_release(instance_from_id(target_id))\n"
			assert_eq(script.reload(), OK, "hostile scene compiles")
			var packed := make_probe_scene()
			packed.set_script(script)
			var v: BulletVolley2D = factory.spawn_volley(H.make_volley_data(1, 0.0, 30.0))
			v.bullet_set_attachment(0, packed, Vector2.ZERO, true)
			victim = v.bullet_get_attachment(0)
			assert_not_null(victim, "the attachment is live")
			packed.set("target_id", victim.get_instance_id())
			packed = null # the attachment keeps the scene's last Ref
	# The holder keeps the hostile resource's last Ref; freeing the holder
	# drops it inside the holder's own destruction.
	victim.free()
	await idle(2)
	assert_false(is_instance_valid(victim), "%s: freed once, cleanly" % holder)
	assert_true(is_instance_valid(factory), "the test factory survives")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")


## The split flush holds every request of its batch (stage, data, custom
## data...): it drops them last, under the factory's guard, also when a
## bullet_split handler queue_freed the factory ("stopped"). A scripted
## stage whose PREDELETE frees the factory there (the release way) is
## refused and finished with queue_free, never a write into freed memory.
func test_a_split_stage_freeing_the_factory_when_the_flush_drops_it_is_survived(how: String = use_parameters(["end", "stopped"])) -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(2)
	check_factory_after = false
	var stage: BulletSplitStage2D = _hostile_of("BulletSplitStage2D", f)
	stage.count = 1
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	var d := H.make_volley_data(1, 0.0, 30.0)
	var v: BulletVolley2D = f.spawn_volley(d)
	assert_true(v.split_set_data(chain, d), "armed")
	assert_true(v.split_bullet(0), "a split queued")
	chain.stages = []
	stage = null # the queued request holds the stage's last Ref
	var reports := []
	f.bullet_split.connect(func(_p, _c, _ch, _d) -> void:
		reports.append(1)
		if how == "stopped":
			f.queue_free()
	)
	f.debug_advance_time(1.0 / 60.0)
	await idle(2)
	assert_eq(reports.size(), 1, "the split was reported")
	assert_false(is_instance_valid(f), "the factory is gone, freed once")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "the test factory is untouched")


## A split-armed spawner caches a duplicate of its spawn data, and a
## duplicate keeps the data's script and stored values: replacing or editing
## the data drops that copy, whose PREDELETE may free the spawner (the
## release way). The setter must not write the spawner after that drop.
func test_a_cached_spawn_data_copy_freeing_its_spawner_is_survived(edit_in_place: bool = use_parameters([false, true])) -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletVolleyData2D\n@export var target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tBulletFactory2D.debug_free_like_release(instance_from_id(target_id))\n"
	assert_eq(script.reload(), OK, "hostile data compiles")
	var sp := make_spawner(H.make_volley_data(2, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	var data: BulletVolleyData2D = script.new()
	data.transforms = [Transform2D(), Transform2D()]
	data.texture_size = Vector2(8, 8)
	sp.spawn_data = data
	sp.split_data = BulletSplitData2D.create_preset(BulletSplitData2D.PRESET_BURST_RING)
	sp.split_enabled = true # a split chain keeps a copy of the spawn data
	data.set("target_id", sp.get_instance_id())
	assert_true(sp.shoot_once(), "fired: the copy (with the target) is cached")
	assert_true(sp.debug_get_pattern_cache_info().get("template_valid", false), "the copy exists")
	data.set("target_id", 0) # the original never frees: only the copy's drop can
	# Leave the cache as the copy's only holder: the split volley ends (its
	# chain drops the copy) and a plain shot replaces the shot's own Ref.
	factory.clear_active_bullets()
	await idle(1)
	sp.split_enabled = false
	assert_true(sp.shoot_once(), "a plain shot")
	factory.clear_active_bullets()
	await idle(1)
	assert_true(sp.debug_get_pattern_cache_info().get("template_valid", false), "the cached copy is still there")
	var sp_id := sp.get_instance_id()
	if edit_in_place:
		data.emit_changed() # _on_spawn_data_changed drops the copy
	else:
		sp.spawn_data = H.make_volley_data(2, 0.0, 30.0) # set_spawn_data drops the copy
	await idle(1)
	assert_false(is_instance_id_valid(sp_id), "the copy's PREDELETE freed the spawner")
	assert_true(is_instance_valid(factory), "the factory survives")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")


## The spawner twin of the setter sweep: every spawner property holding a
## plugin Resource (and the graze / sound entry arrays). A shot first, so the
## configs it shares with its volleys hold the hostile resource too; then the
## script drops its Ref and the property is replaced (null, then a plain one).
## The PREDELETE frees the spawner the release way: no write after it.
const SPAWNER_DROP_PROPS := [
	["BulletSpawner2D", "spawn_data", "BulletVolleyData2D", ""],
	["BulletSpawner2D", "flock", "BulletFlock2D", "flock_enabled"],
	["BulletSpawner2D", "split_data", "BulletSplitData2D", "split_enabled"],
	["BulletSpawner2D", "emitter", "BulletEmitterData2D", "emitter_enabled"],
	["BulletSpawner2D", "modifiers", "BulletModifiers2D", ""],
	["BulletSpawner2D", "graze_zones", "GrazeZone2D", "graze_enabled"],
	["BulletSpawner2D", "sound_effects", "BulletSoundData2D", "sound_enabled"],
	["LaserSpawner2D", "laser_data", "LaserData2D", ""],
	["LaserSpawner2D", "graze_zones", "GrazeZone2D", "graze_enabled"],
	["LaserSpawner2D", "sound_effects", "LaserSoundData2D", "sound_enabled"],
]


func _spawner_of(cls: String) -> PatternSpawner2D:
	var sp: PatternSpawner2D
	if cls == "LaserSpawner2D":
		var ls := LaserSpawner2D.new()
		ls.set_shooting_enabled(false)
		ls.laser_data = H.make_laser(0.0, 0.0, 0.5, 0.0)
		sp = ls
	else:
		var bs := BulletSpawner2D.new()
		bs.set_shooting_enabled(false)
		bs.set_homing_enabled(false)
		bs.spawn_data = H.make_volley_data(2, 0.0, 30.0)
		sp = bs
	sp.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
	sp.helper_bullets_amount = 2
	add(sp)
	sp.set_bullet_factory(factory)
	return sp


func test_every_spawner_resource_property_survives_a_predelete_that_frees_the_spawner() -> void:
	var tpl := make_spawner(H.make_volley_data(1, 0.0, 1.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	for row in SPAWNER_DROP_PROPS:
		for replacement in ["null", "plain"]:
			var sp := _spawner_of(row[0])
			var sp_id := sp.get_instance_id()
			assert_true(row[1] in sp, "%s.%s exists" % [row[0], row[1]])
			var hostile: Object = _hostile_of(row[2], sp)
			if hostile is BulletVolleyData2D:
				hostile.transforms = [Transform2D(), Transform2D()]
				hostile.texture_size = Vector2(8, 8)
			if hostile is LaserData2D:
				hostile.active_sec = 0.5
			if hostile is BulletModifiers2D:
				hostile.extra_hits = 1
			if hostile is BulletEmitterData2D:
				sp.set("emitter_spawner_path", sp.get_path_to(tpl))
			var is_array: bool = row[1] in ["graze_zones", "sound_effects", "modifiers"]
			sp.set(row[1], [hostile] if is_array else hostile)
			if row[3] != "":
				sp.set(row[3], true)
			sp.shoot_once()
			hostile = null # the spawner (and what it armed) hold the last Refs
			var plain: Variant = null if replacement == "null" else ClassDB.instantiate(row[2])
			if plain is BulletVolleyData2D:
				plain.transforms = [Transform2D(), Transform2D()]
			if is_instance_id_valid(sp_id):
				sp.set(row[1], ([plain] if plain != null else []) if is_array else plain)
			swallow_errors() # refusals and setup warnings are not this test's subject
			factory.clear_active_bullets()
			await idle(2)
			assert_true(is_instance_valid(factory), "%s.%s (%s): the factory survives" % [row[0], row[1], replacement])
			var books: Dictionary = factory.debug_assert_no_dangling()
			assert_true(books.get("ok", false), "%s.%s (%s): books balanced %s" % [row[0], row[1], replacement, books])
			if is_instance_id_valid(sp_id):
				(instance_from_id(sp_id) as Node).queue_free()
			await idle(1)
			swallow_errors()


## The factory caches one stripped copy per split source with per-bullet
## arrays, and a copy keeps the source's script and stored values. An edit of
## the source drops its copy: a copy PREDELETE that frees the factory (the
## release way) must not be followed by the factory touching its own cache.
func test_a_cached_split_copy_freeing_the_factory_is_survived() -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var script := GDScript.new()
	script.source_code = "extends BulletVolleyData2D\n@export var target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tBulletFactory2D.debug_free_like_release(instance_from_id(target_id))\n"
	assert_eq(script.reload(), OK, "hostile data compiles")
	var data: BulletVolleyData2D = script.new()
	data.transforms = [Transform2D(), Transform2D()]
	data.texture_size = Vector2(8, 8)
	data.max_life_time = 30.0
	data.all_bullet_life_times = PackedFloat64Array([30.0, 30.0]) # per-bullet: the split children use a stripped copy
	data.set("target_id", f.get_instance_id())
	var v: BulletVolley2D = f.spawn_volley(data)
	var stage := BulletSplitStage2D.new()
	stage.count = 2
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	assert_true(v.split_set_data(chain, data), "armed with the hostile data")
	v.split_bullet(0)
	f.debug_advance_time(1.0 / 60.0) # the flush makes (and caches) the copy
	assert_eq(int(f.debug_get_split_stats()["templates"]), 1, "the copy is cached")
	var f_id := f.get_instance_id()
	data.set("target_id", 0) # the source never frees: only its copy can
	data.emit_changed() # the factory drops the copy
	await idle(1)
	assert_false(is_instance_id_valid(f_id), "the copy's PREDELETE freed the factory")
	assert_true(is_instance_valid(factory), "the test factory survives")


## The same drop when the cache is full (64 sources): the eviction runs inside
## the split flush, and a hostile copy among the evicted frees the factory.
func test_an_evicted_split_copy_freeing_the_factory_is_survived() -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var script := GDScript.new()
	script.source_code = "extends BulletVolleyData2D\n@export var target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tBulletFactory2D.debug_free_like_release(instance_from_id(target_id))\n"
	assert_eq(script.reload(), OK, "hostile data compiles")
	var stage := BulletSplitStage2D.new()
	stage.count = 1
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	var sources := []
	for k in 65:
		var data: BulletVolleyData2D = script.new() if k == 0 else BulletVolleyData2D.new()
		data.transforms = [Transform2D()]
		data.texture_size = Vector2(8, 8)
		data.max_life_time = 30.0
		data.all_bullet_life_times = PackedFloat64Array([30.0])
		if k == 0:
			data.set("target_id", f.get_instance_id())
		sources.append(data)
	var f_id := f.get_instance_id()
	for k in 65:
		if not is_instance_id_valid(f_id):
			break
		var v: BulletVolley2D = f.spawn_volley(sources[k])
		v.split_set_data(chain, sources[k])
		v.split_bullet(0)
		f.debug_advance_time(1.0 / 60.0) # flush: caches the copy (the 65th evicts all 64)
		if k == 0:
			(sources[0] as Object).set("target_id", 0) # the first copy carries the target, the source no longer
	await idle(1)
	assert_false(is_instance_id_valid(f_id), "the evicted copy's PREDELETE freed the factory (queued, then gone)")
	assert_true(is_instance_valid(factory), "the test factory survives")


## A manual one-shot's bake holds its layer; the factory drops that Ref when
## the game no longer holds the layer (pruned in the sweep once idle) or on
## clear_sprite_effects(). A scripted layer's PREDELETE that frees the factory
## must not run under the factory's own bake bookkeeping.
func test_a_dropped_effect_layer_freeing_the_factory_is_survived(path: String = use_parameters(["prune", "clear"])) -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var holder := [_hostile_of("EffectLayerData2D", f)]
	(holder[0] as EffectLayerData2D).sprite_frames = H.make_effect_frames(2, 30.0)
	assert_gte(f.spawn_layer_effect(holder[0], Transform2D.IDENTITY), 0, "the effect plays")
	holder.clear() # the factory's bake holds the layer's last Ref
	var f_id := f.get_instance_id()
	if path == "clear":
		f.clear_sprite_effects()
	else:
		for i in 30: # the effect plays out, then the idle bake is pruned
			if not is_instance_id_valid(f_id) or (instance_from_id(f_id) as Node).is_queued_for_deletion():
				break
			f.debug_advance_time(1.0 / 30.0)
	await idle(1)
	assert_false(is_instance_id_valid(f_id), "the layer's PREDELETE freed the factory (%s)" % path)
	assert_true(is_instance_valid(factory), "the test factory survives")


## A volley's custom data is the resource a game most often scripts. When the
## volley holds its last Ref, pooling the volley (release_life) drops it, and
## its PREDELETE may free the factory (the release way): the drain must not
## go on into the dead factory's pool. Per-bullet and shared, by clear and
## by expiry.
func test_custom_data_freeing_the_factory_when_the_volley_pools_is_survived(case: String = use_parameters(["bullet_clear", "shared_clear", "bullet_expiry"])) -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var v: BulletVolley2D = f.spawn_volley(H.make_volley_data(2, 0.0, 0.05 if case == "bullet_expiry" else 30.0))
	var held := [_hostile_of("Resource", f)]
	var hostile_ref: WeakRef = weakref(held[0])
	if case == "shared_clear":
		v.set_shared_bullets_custom_data(held[0])
	else:
		v.bullet_set_custom_data(0, held[0])
	held.clear() # the volley holds the last Ref
	var f_id := f.get_instance_id()
	if case == "bullet_expiry":
		f.life_time_over.connect(func(_v: BulletVolley2D, _i: int) -> void: pass)
		for i in 10:
			if not is_instance_id_valid(f_id) or (instance_from_id(f_id) as Node).is_queued_for_deletion():
				break
			f.debug_advance_time(1.0 / 30.0)
	else:
		v.clear_all_bullets()
	await idle(1)
	assert_null(hostile_ref.get_ref(), "%s: the pool dropped the custom data" % case)
	assert_false(is_instance_id_valid(f_id), "%s: its PREDELETE freed the factory" % case)
	assert_true(is_instance_valid(factory), "the test factory survives")


## A queued split keeps its bullet's custom data (keep_custom_data). When the
## request holds the last Ref and a structural call drops the queue (reset,
## free_active_bullets) before the flush, the drop runs the resource's
## PREDELETE, which may free the factory: the call must not go on writing it.
func test_a_dropped_split_queue_freeing_the_factory_is_survived(call: String = use_parameters(["reset", "free_active_bullets"])) -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var d := H.make_volley_data(1, 0.0, 30.0)
	var v: BulletVolley2D = f.spawn_volley(d)
	var stage := BulletSplitStage2D.new()
	stage.count = 1
	var chain := BulletSplitData2D.new()
	chain.stages = [stage]
	assert_true(v.split_set_data(chain, d), "armed")
	var held := [_hostile_of("Resource", f)]
	var hostile_ref: WeakRef = weakref(held[0])
	v.bullet_set_custom_data(0, held[0])
	held.clear()
	v.split_bullet(0) # queued; the parent pools and drops its own Ref
	assert_eq(int(f.debug_get_split_stats()["pending"]), 1, "the request waits for the flush")
	assert_not_null(hostile_ref.get_ref(), "only the request holds the custom data now")
	var f_id := f.get_instance_id()
	f.call(call)
	await idle(1)
	assert_null(hostile_ref.get_ref(), "%s dropped the request" % call)
	assert_false(is_instance_id_valid(f_id), "%s: the PREDELETE freed the factory" % call)
	assert_true(is_instance_valid(factory), "the test factory survives")


## A full reset destroys the lasers (their member Refs drop with them) and the
## one-shot effect bakes: a scripted LaserData2D or EffectLayerData2D held
## only there may free the factory from its PREDELETE (the release way). The
## reset must stop touching the factory right after that.
func test_a_reset_whose_drops_free_the_factory_is_survived(what: String = use_parameters(["laser_data", "effect_layer"])) -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var held := [_hostile_of("LaserData2D" if what == "laser_data" else "EffectLayerData2D", f)]
	if what == "laser_data":
		var d: LaserData2D = held[0]
		d.active_sec = 5.0
		var t: Array[Transform2D] = [Transform2D.IDENTITY]
		assert_not_null(f.spawn_laser(d, t), "fired: the laser holds the data")
	else:
		(held[0] as EffectLayerData2D).sprite_frames = H.make_effect_frames(2, 1.0)
		assert_gte(f.spawn_layer_effect(held[0], Transform2D.IDENTITY), 0, "playing: the bake holds the layer")
	held.clear()
	var f_id := f.get_instance_id()
	f.reset()
	await idle(1)
	assert_false(is_instance_id_valid(f_id), "the dropped %s freed the factory" % what)
	assert_true(is_instance_valid(factory), "the test factory survives")


## The factory's own default flock (get_default_flock) lives until the factory's
## destructor; a script given to it that frees the factory from its PREDELETE
## must be refused there, never delete the factory twice.
func test_a_scripted_default_flock_freeing_the_factory_is_refused() -> void:
	var f := BulletFactory2D.new()
	add(f)
	await idle(1)
	var script := GDScript.new()
	script.source_code = "extends BulletFlock2D\nvar target_id := 0\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and target_id != 0 and is_instance_id_valid(target_id):\n\t\tinstance_from_id(target_id).free()\n"
	assert_eq(script.reload(), OK, "hostile flock compiles")
	var flock: BulletFlock2D = f.get_default_flock()
	flock.set_script(script)
	flock.set("target_id", f.get_instance_id())
	assert_eq(flock.get("target_id"), f.get_instance_id(), "the script holds its target")
	flock = null # the factory holds the last Ref
	var f_id := f.get_instance_id()
	f.free()
	await idle(1)
	assert_false(is_instance_id_valid(f_id), "freed once")
	assert_true(is_instance_valid(factory), "the test factory survives")



## A graze handler that clears the zones leaves the dispatch holding the
## zone's last Ref: a script zone whose PREDELETE frees the volley ran that
## free between two events of the batch, and the walk read the freed volley
## (AddressSanitizer). The batch now holds every zone it handed out and drops
## them once, under the guard: the free is refused, finished with queue_free.
## Bullets and lasers.
func test_a_graze_zone_dropped_inside_the_batch_never_frees_its_holder_mid_walk(kind: String = use_parameters(["volley", "laser"])) -> void:
	var group := &"batch_drop_targets"
	var t := Node2D.new()
	t.position = Vector2(5, 0)
	add(t)
	t.add_to_group(group)
	await idle(1)
	var zone := HostileZone.new()
	zone.ring_1_radius = 40.0
	var holder: Node
	if kind == "volley":
		var v: BulletVolley2D = factory.spawn_volley(H.make_still_data(2))
		assert_true(v.graze_set_zones([zone], group), "armed")
		factory.bullet_grazed.connect(func(_t, vol: BulletVolley2D, _i, _z, _r) -> void:
			if is_instance_valid(vol):
				vol.graze_clear(), CONNECT_ONE_SHOT)
		holder = v
	else:
		var tr: Array[Transform2D] = [Transform2D(), Transform2D(0.0, Vector2(0, 1))]
		var l := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0), tr)
		assert_true(l.graze_set_zones([zone], group), "armed")
		factory.laser_grazed.connect(func(_t, las: LaserVolley2D, _b, _z, _r) -> void:
			if is_instance_valid(las):
				las.graze_clear(), CONNECT_ONE_SHOT)
		holder = l
	zone.target = holder
	zone = null # the holder keeps the zone's last Ref
	factory.debug_advance_time(1.0 / 16.0)
	assert_true(is_instance_valid(holder) and holder.is_queued_for_deletion(), "%s: the free inside the batch was refused and queued" % kind)
	await idle(1)
	assert_false(is_instance_valid(holder), "%s: freed cleanly afterwards" % kind)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")


## The laser twin of the custom data drop: set_custom_data replaces a script
## resource holding the laser's last Ref whose PREDELETE frees the laser; the
## new value was then written into the freed laser and leaked.
func test_a_laser_custom_data_predelete_that_frees_the_laser_is_survived() -> void:
	var t: Array[Transform2D] = [Transform2D()]
	var l: LaserVolley2D = factory.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.0), t)
	l.set_custom_data(_hostile_of("Resource", l))
	var fresh := Resource.new()
	var fresh_id := fresh.get_instance_id()
	l.set_custom_data(fresh)
	fresh = null
	assert_true(is_instance_valid(l) and l.is_queued_for_deletion(), "the free was refused and queued")
	await idle(2)
	assert_false(is_instance_valid(l), "freed cleanly afterwards")
	assert_false(is_instance_id_valid(fresh_id), "the new value was released with it (no leak)")
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "books balanced")
