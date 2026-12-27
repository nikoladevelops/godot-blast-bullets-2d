extends BlastTest
## BulletZone2D, its edges: when each signal fires and what its handlers may do
## (free anything, switch the zone off, clear, reset, pause, pulse again), the
## tree and several factories, the inspector, a scene that saves and loads it,
## the preview, what it keeps in memory.


func _still(points: Array) -> BulletVolley2D:
	return factory.spawn_volley(H.make_flight_data(H.transforms_at(points), 0.0))


# ---- What it costs ---------------------------------------------------------


## A zone looks only at the volleys it may take: an enemy's shield never walks over the enemies' own bullets.
func test_a_zone_never_looks_at_bullets_it_cannot_take(field: bool = use_parameters([false, true])) -> void:
	var bullets := func() -> int:
		step_factory()
		return factory.debug_get_zone_stats().bullets
	var v := _still([Vector2(900, 0), Vector2(900, 50), Vector2(900, 100)])
	v.set_collision_mask_from_array([3]) # layer value 4
	assert_eq(bullets.call(), 0, "no zone at all")
	assert_eq(factory.debug_get_zone_stats(), {"zones": 0, "bullets": 0, "pass_usec": 0})
	var zone := make_zone(Vector2.ZERO, 50.0, BulletZone2D.RESPONSE_LET_THROUGH if field else BulletZone2D.RESPONSE_REFLECT)
	zone.speed_scale = 0.5 if field else 1.0
	assert_eq(bullets.call(), 3, "any mask")
	zone.can_hit_mask = 8
	assert_eq(bullets.call(), 0, "not theirs")
	assert_eq(factory.debug_get_zone_stats().zones, 1)
	var other := make_zone(Vector2(500, 0), 50.0)
	other.can_hit_mask = 4
	assert_eq(bullets.call(), 3, "but another one's")
	other.enabled = false
	assert_eq(bullets.call(), 0)
	zone.can_hit_mask = 12
	assert_eq(bullets.call(), 3)


## The volley's bounds spare most volleys the exact test: they hold every bullet, wherever it sits in the volley.
func test_the_only_bullet_near_a_zone_is_found_at_every_place_of_its_volley() -> void:
	var missed := PackedStringArray()
	for side: Vector2 in [Vector2(700, 0), Vector2(-700, 0), Vector2(0, 700), Vector2(0, -700)]:
		var zone := make_zone(side, 20.0)
		for size: int in [1, 2, 3, 4, 5, 12]:
			for near in size:
				var points: Array = []
				for i in size:
					points.append(side if i == near else -side)
				var v := _still(points)
				if size == 12:
					for i in size:
						if i != near and i != (near + 1) % size:
							v.disable_bullet(i) # few are left: only those are measured
				step_factory()
				if v.is_bullet_status_enabled(near):
					missed.append("%d of %d at %s" % [near, size, side])
				v.clear_all_bullets()
		zone.free()
	assert_eq(", ".join(missed), "")


# ---- Handlers --------------------------------------------------------------


func test_a_handler_that_switches_the_zone_off_spares_the_bullets() -> void:
	var zone := make_zone()
	zone.bullets_entered.connect(func(_v: BulletVolley2D, _i: PackedInt32Array, _p: PackedVector2Array) -> void: zone.enabled = false)
	var v := _still([Vector2.ZERO])
	step_factory(3)
	assert_eq(v.get_active_bullet_count(), 1)
	assert_eq(zone.get_taken_count(), 0)


func test_a_handler_that_replaces_a_bullet_keeps_the_new_one() -> void:
	var zone := make_zone()
	zone.bullets_entered.connect(func(v: BulletVolley2D, bullets: PackedInt32Array, _p: PackedVector2Array) -> void:
		if bullets.size() == 2:
			v.disable_bullet(1)
			v.enable_bullet(1))
	var v := _still([Vector2.ZERO, Vector2(10, 0)])
	step_factory()
	assert_eq(Array(v.get_active_bullet_indexes()), [1], "the bullet the event was about is gone, another one is there")
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0, "met on its own the next step")


## Everything a handler may do in every signal, with every response, the
## release way of freeing included. No error, balanced books (after_each).
func test_handlers_may_do_anything(what: String = use_parameters([
		"free zone", "free zone like release", "free volley", "free volley like release", "free factory", "free factory like release", "reset later", "clear", "pulse", "refill", "off", "leave tree", "pause", "settings", "spawn", "teleport", "no data"])) -> void:
	var seen := {}
	for response in 4:
		for replace: bool in [false, true]:
			for sig: String in ["bullets_entered", "bullets_exited", "bullets_reflected", "used_up", "bullets_cleared", "bullets_converted"]:
				if not is_instance_valid(factory) or factory.is_queued_for_deletion():
					factory = BulletFactory2D.new()
					add(factory)
				await _act_in(what, sig, response, replace, seen)
	assert_true(seen.size() >= 6, "%s ran in every signal: %s" % [what, seen.keys()])


func _act_in(what: String, sig: String, response: int, replace: bool, seen: Dictionary) -> void:
	var zone := make_zone(Vector2.ZERO, 60.0, response as BulletZone2D.Response)
	zone.capacity = 3
	zone.pickup = BulletPickupData2D.new()
	if replace:
		zone.reflected_data = H.make_volley_data(1, 100.0, 5.0)
	var state := {"left": 4}
	var act := func(_a: Variant = null, _b: Variant = null, _c: Variant = null, _d: Variant = null) -> void:
		seen[sig] = true
		state.left -= 1
		if state.left < 0:
			return
		var alive := is_instance_valid(zone)
		var volleys: Array = factory.get_active_volleys() if is_instance_valid(factory) else []
		match what:
			"free zone":
				if alive: zone.queue_free()
			"free zone like release":
				if alive: BulletFactory2D.debug_free_like_release(zone)
			"free volley":
				for v: Node in volleys: v.queue_free()
			"free volley like release":
				for v: Node in volleys: BulletFactory2D.debug_free_like_release(v)
			"free factory":
				factory.queue_free()
			"free factory like release":
				BulletFactory2D.debug_free_like_release(factory)
			"reset later":
				factory.reset_deferred()
			"clear":
				factory.clear_active_bullets()
			"pulse":
				if alive: zone.pulse()
			"refill":
				if alive: zone.refill()
			"off":
				if alive: zone.enabled = false
			"leave tree":
				if alive and zone.is_inside_tree(): zone.get_parent().remove_child(zone)
			"pause":
				factory.set_is_factory_processing_bullets(false)
			"settings":
				if alive:
					zone.shape = BulletZone2D.SHAPE_RECTANGLE
					zone.response = (zone.response + 1) % 4 as BulletZone2D.Response
			"spawn":
				_still([Vector2.ZERO])
			"teleport":
				for v: BulletVolley2D in volleys: v.teleport_shift_all_bullets(Vector2(40, 0))
			"no data":
				if alive:
					zone.reflected_data = null
					zone.pickup = null
	(zone if zone.has_signal(sig) else factory).connect(sig, act)
	for speed: float in [400.0, 900.0]:
		var poses := range(4).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(-90.0 - 14.0 * i, 10.0 * i)))
		factory.spawn_volley(H.make_flight_data(poses, speed))
	for i in 30:
		await idle(1)
		if not is_instance_valid(factory):
			break
		factory.set_is_factory_processing_bullets(true)
	if is_instance_valid(zone):
		if zone.is_inside_tree():
			zone.queue_free()
		else:
			zone.free()
	if is_instance_valid(factory):
		if factory.has_signal(sig):
			factory.disconnect(sig, act)
		factory.clear_active_bullets()
	await idle(2)
	if what == "no data":
		expect_any_response_error()


## A pickup zone whose handler took the pickup away reports it.
func expect_any_response_error() -> void:
	for err in get_errors():
		if not err.handled:
			assert_true(err.contains_text("response is Pickups but pickup is empty"), err.get_error_message() if err.has_method("get_error_message") else str(err))
			err.handled = true


func test_a_pause_in_a_handler_finishes_this_zone_and_holds_the_next() -> void:
	var first := make_zone()
	var second := make_zone()
	second.radius = 200.0
	first.bullets_entered.connect(func(_v: BulletVolley2D, _i: PackedInt32Array, _p: PackedVector2Array) -> void: factory.set_is_factory_processing_bullets(false))
	var v := _still([Vector2.ZERO, Vector2(150, 0)])
	await idle(4)
	assert_eq(Array(v.get_active_bullet_indexes()), [1])
	factory.set_is_factory_processing_bullets(true)
	await idle(2)
	assert_eq(v.get_active_bullet_count(), 0, "the resume brings the second one")


# ---- The tree, several factories -------------------------------------------


func test_a_zone_answers_the_bullets_of_every_factory_of_its_world() -> void:
	var other := BulletFactory2D.new()
	add(other)
	var elsewhere := BulletFactory2D.new()
	add_in_own_world(elsewhere)
	var zone := make_zone()
	var data := H.make_still_data(1)
	var volleys := [factory.spawn_volley(data), other.spawn_volley(data), elsewhere.spawn_volley(data)]
	assert_eq(zone.count_bullets(), 2)
	await idle(3)
	assert_eq(volleys.map(func(v: BulletVolley2D) -> int: return v.get_active_bullet_count()), [0, 0, 1])
	other.spawn_volley(data)
	factory.spawn_volley(data)
	assert_eq(zone.pulse(), 2)


func test_a_jump_counts_for_every_factory_of_its_world() -> void:
	var other := BulletFactory2D.new()
	add(other)
	var zone := make_zone(Vector2(-400.0, 0.0), 50.0)
	var volleys: Array[BulletVolley2D] = [factory.spawn_volley(H.make_still_data(1)), other.spawn_volley(H.make_still_data(1))]
	await idle(3)
	zone.position.x = 400.0
	zone.reset_sweep()
	await idle(3)
	assert_eq(volleys.map(func(v: BulletVolley2D) -> int: return v.get_active_bullet_count()), [1, 1], "put there, not moved there")
	zone.position.x = -400.0
	await idle(3)
	assert_eq(volleys.map(func(v: BulletVolley2D) -> int: return v.get_active_bullet_count()), [0, 0], "moved there")


func test_leaving_the_tree_and_coming_back_starts_over() -> void:
	var zone := make_zone(Vector2.ZERO, 100.0, BulletZone2D.RESPONSE_LET_THROUGH)
	watch_signals(zone)
	_still([Vector2.ZERO])
	step_factory(2)
	var parent := zone.get_parent()
	parent.remove_child(zone)
	step_factory(2)
	assert_signal_emit_count(zone, "bullets_exited", 0, "the zone left, not the bullet")
	parent.add_child(zone)
	step_factory(2)
	assert_signal_emit_count(zone, "bullets_entered", 2)


func test_a_node_without_a_place_does_nothing() -> void:
	var zone := make_zone()
	var v := _still([Vector2.ZERO])
	for broken: Transform2D in [Transform2D(0.0, Vector2(NAN, 0)), Transform2D(Vector2(INF, 0), Vector2(0, 1), Vector2.ZERO)]:
		zone.transform = broken
		step_factory(2)
		assert_eq(v.get_active_bullet_count(), 1)
		assert_eq([zone.count_bullets(), zone.pulse(), zone.contains_point(Vector2.ZERO)], [0, 0, false])
	zone.transform = Transform2D.IDENTITY
	zone.inner_radius = 200.0
	step_factory(2)
	assert_eq(v.get_active_bullet_count(), 1, "a ring without an area")
	zone.inner_radius = 0.0
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0)


func test_an_invisible_zone_still_works() -> void:
	make_zone().hide()
	var v := _still([Vector2.ZERO])
	step_factory()
	assert_eq(v.get_active_bullet_count(), 0, "enabled is the switch, not its looks")


func test_a_reused_volley_is_new_to_the_zone() -> void:
	var zone := make_zone(Vector2.ZERO, 100.0, BulletZone2D.RESPONSE_LET_THROUGH)
	watch_signals(zone)
	var v := _still([Vector2.ZERO])
	step_factory(2)
	factory.clear_active_bullets()
	var again := _still([Vector2.ZERO])
	assert_eq(again, v, "the pooled volley came back")
	step_factory(2)
	assert_signal_emit_count(zone, "bullets_entered", 2)
	assert_signal_emit_count(zone, "bullets_exited", 0)


func test_a_warm_zone_keeps_nothing_and_grows_nothing() -> void:
	var zone := make_zone(Vector2.ZERO, 100.0, BulletZone2D.RESPONSE_REFLECT)
	zone.reflected_data = H.make_volley_data(1, 900.0, 0.2)
	zone.reflect_mode = BulletZone2D.REFLECT_OUTWARD
	var counts: Array = []
	for cycle in 12:
		factory.spawn_volley(H.make_flight_data(range(8).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(-120, i))), 900.0, 1.0))
		await idle(40)
		counts.append(Performance.get_monitor(Performance.OBJECT_COUNT))
	assert_eq(counts[4], counts[11], "objects per cycle: %s" % [counts])


# ---- Settings, inspector, preview ------------------------------------------


func test_setters_refuse_bad_values_and_keep_the_old_one() -> void:
	var zone := make_zone()
	var names := zone.get_property_list().filter(func(p: Dictionary) -> bool: return p.usage & PROPERTY_USAGE_STORAGE and ClassDB.class_has_method(&"BulletZone2D", "set_" + p.name, true))
	assert_gt(names.size(), 20, "every property has its setter")
	var refused := 0
	for p: Dictionary in names:
		var before: Variant = zone.get(p.name)
		var bad: Array = {TYPE_FLOAT: [NAN, INF, -INF, 1e300], TYPE_INT: [-5000], TYPE_VECTOR2: [Vector2(NAN, 0)], TYPE_COLOR: [Color(NAN, 0, 0)]}.get(p.type, [])
		for value: Variant in ([-1, 99] if p.hint == PROPERTY_HINT_ENUM else bad):
			zone.set(p.name, value)
			assert_eq(zone.get(p.name), before, "%s = %s" % [p.name, value])
			refused += 1
	expect_errors_containing("keeping the old value.", refused)
	zone.radius = -1.0
	zone.size = Vector2(-1, 5)
	zone.can_hit_mask = 1 << 40
	zone.speed_scale = -0.5
	zone.capacity = -1
	expect_error_sequence([
		"BulletZone2D: radius must be a finite number >= 0, keeping the old value.",
		"BulletZone2D: size must be finite and not negative, keeping the old value.",
		"BulletZone2D: can_hit_mask must be between 0 and 4294967295 (0 = every bullet), keeping the old value.",
		"BulletZone2D: speed_scale must be a finite number >= 0, keeping the old value.",
		"BulletZone2D: capacity must be at least 0 (0 = endless), keeping the old value.",
	])


func test_the_inspector_shows_what_the_modes_use() -> void:
	var zone := make_zone()
	var shown := func(names: Array) -> Array: return names.filter(func(n: String) -> bool: return is_editor_visible(zone, n))
	assert_eq(shown.call(["radius", "inner_radius", "size"]), ["radius", "inner_radius"])
	zone.shape = BulletZone2D.SHAPE_RECTANGLE
	assert_eq(shown.call(["radius", "inner_radius", "size"]), ["size"])
	var knobs := ["reflect_mode", "reflect_speed_scale", "reflected_data", "pickup", "collector_path", "ends_lasers", "capacity"]
	assert_eq(shown.call(knobs), ["ends_lasers", "capacity"])
	zone.response = BulletZone2D.RESPONSE_REFLECT
	assert_eq(shown.call(knobs), ["reflect_mode", "reflect_speed_scale", "reflected_data", "capacity"])
	zone.response = BulletZone2D.RESPONSE_PICKUPS
	assert_eq(shown.call(knobs), ["pickup", "collector_path", "capacity"])
	zone.collector_path = ^"../Nobody"
	assert_eq(zone.get_setup_warnings().size(), 2)
	zone.response = BulletZone2D.RESPONSE_LET_THROUGH
	assert_eq(shown.call(knobs), [])
	assert_eq(zone.get_setup_warnings().size(), 0)
	zone.shape = BulletZone2D.SHAPE_CIRCLE
	zone.inner_radius = 900.0
	assert_eq(Array(zone.get_setup_warnings()), ["inner_radius is larger than radius: the ring has no area."])


func test_a_saved_scene_brings_every_setting_back() -> void:
	var zone := BulletZone2D.new()
	var values := {
		"enabled": false, "shape": 1, "radius": 12.5, "inner_radius": 3.0, "size": Vector2(7, 8), "can_hit_mask": 4294967295, "count_bullet_size": false,
		"response": 2, "reflect_mode": 3, "reflect_speed_scale": 1.25, "reflected_data": BulletVolleyData2D.new(), "pickup": BulletPickupData2D.new(),
		"collector_path": ^"../Hero", "ends_lasers": true, "capacity": 9, "speed_scale": 0.5, "pull": -20.0, "swirl": 30.0, "wind": Vector2(1, 2),
		"preview_enabled": false, "preview_z_index": 12,
	}
	for key: String in values:
		assert_true(key in zone, key)
		zone.set(key, values[key])
	var scene := PackedScene.new()
	assert_eq(scene.pack(zone), OK)
	zone.free()
	var back: BulletZone2D = scene.instantiate()
	add(back)
	for key: String in values:
		assert_eq(back.get(key), values[key], key)


func test_the_preview_draws_the_edge_only_when_asked() -> void:
	var zone := make_zone()
	assert_false(zone.debug_get_preview().visible, "nothing at runtime by default")
	zone.preview_during_runtime = true
	assert_eq([zone.debug_get_preview().visible, zone.debug_get_preview().points], [true, 65])
	zone.inner_radius = 40.0
	assert_eq(zone.debug_get_preview().points, 130)
	zone.arc_degrees = 90.0
	assert_eq(zone.debug_get_preview().points, 99, "one closed line around the arc")
	zone.arc_degrees = 360.0
	zone.shape = BulletZone2D.SHAPE_RECTANGLE
	assert_eq(zone.debug_get_preview().points, 5)
	zone.hide()
	assert_false(zone.debug_get_preview().visible)


func test_a_last_resource_ref_may_free_the_zone() -> void:
	for property: String in ["reflected_data", "pickup"]:
		var zone := make_zone()
		var script := GDScript.new()
		script.source_code = "extends %s\nvar victim: Object\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and is_instance_valid(victim): BulletFactory2D.debug_free_like_release(victim)\n" % ("BulletVolleyData2D" if property == "reflected_data" else "BulletPickupData2D")
		script.reload()
		var data: Resource = script.new()
		data.set("victim", zone)
		zone.set(property, data)
		data = null
		zone.set(property, null)
		await idle(1)
		assert_true(freed_or_going(zone), "%s: freed, after the write" % property)


## A handler replaces the data of the shield while it turns bullets: the old
## one dies between two volleys and takes the zone along.
func test_the_replaced_data_of_a_shield_may_free_it_between_two_volleys() -> void:
	var zone := make_zone(Vector2.ZERO, 100.0, BulletZone2D.RESPONSE_REFLECT)
	zone.reflect_mode = BulletZone2D.REFLECT_OUTWARD
	var script := GDScript.new()
	script.source_code = "extends BulletVolleyData2D\nvar victim: Object\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and is_instance_valid(victim): BulletFactory2D.debug_free_like_release(victim)\n"
	script.reload()
	var template := H.make_volley_data(1, 100.0, 30.0)
	var data: BulletVolleyData2D = script.new()
	data.texture = PlaceholderTexture2D.new()
	data.shared_bullet_speed_data = template.shared_bullet_speed_data
	data.set("victim", zone)
	zone.reflected_data = data
	data = null
	var turned := [0]
	zone.bullets_reflected.connect(func(_v: BulletVolley2D, _i: PackedInt32Array) -> void:
		turned[0] += 1
		zone.reflected_data = null)
	var volleys: Array[BulletVolley2D] = []
	for i in 3:
		var flying := H.make_volley_data(1, 100.0, 30.0)
		flying.transforms = [Transform2D(PI, Vector2(101.0, 0.0))] as Array[Transform2D]
		volleys.append(factory.spawn_volley(flying))
	step_factory(3)
	assert_true(freed_or_going(zone), "the data took the zone along")
	assert_eq(turned[0], 1, "nothing is answered for a zone that is gone")
	assert_eq(volleys[2].get_active_bullet_count(), 1)
