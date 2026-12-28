extends BlastTest
## Laser effects (LaserData2D.effects, LaserEffectData2D): each entry plays a
## one-shot EffectLayerData2D on one laser event (the ids of the laser
## sound triggers) exactly once per event: at the event's point (Event), or
## the muzzle or tip of the event's beam, turned with the beam there while
## align_to_beam. Laser-wide events play once per beam (charge and fire at
## each muzzle, finish and ended early at each tip). Effects play without any
## sound armed, read the data at every event (edits reach lasers in flight)
## and outlive the laser (the factory owns them). A trail layer, or a layer
## that cannot play, is refused once (per edit), never once per event.

const DT := 0.0625 # exact binary ticks


func before_each() -> void:
	await super()
	factory.debug_set_effect_log_enabled(true)


## A one-shot layer of two frames (0.5 s at 4 fps).
func _layer() -> EffectLayerData2D:
	var l := EffectLayerData2D.new()
	l.trigger = EffectLayerData2D.EFFECT_ON_HIT
	var sf := SpriteFrames.new()
	sf.set_animation_speed(&"default", 4.0)
	sf.set_animation_loop(&"default", false)
	for i in 2:
		sf.add_frame(&"default", ImageTexture.create_from_image(Image.create(4, 4, false, Image.FORMAT_RGBA8)))
	l.sprite_frames = sf
	return l


func _entry(trigger: int, at := 0) -> LaserEffectData2D:
	var e := LaserEffectData2D.new()
	e.trigger = trigger as LaserEffectData2D.LaserEffectTrigger
	e.at = at as LaserEffectData2D.EffectPoint
	e.effect = _layer()
	return e


## The laser effect log rows on `trigger`.
func _played(trigger: int) -> Array:
	return factory.debug_get_effect_log().filter(func(f: Dictionary) -> bool: return f.has("laser") and int(f["trigger"]) == trigger)


func _positions(trigger: int) -> Array:
	var out: Array = []
	for f in _played(trigger):
		out.append((f["position"] as Vector2).round())
	out.sort()
	return out


func _fire(d: LaserData2D, poses: Array[Transform2D]) -> LaserVolley2D:
	var l := factory.spawn_laser(d, poses)
	assert_not_null(l, "fired")
	return l


## The live manual effect poses, rounded: [[origin, rotation], ...].
func _live_poses() -> Array:
	var out: Array = []
	for bake in factory.debug_get_effect_state().get("manual", []):
		for row in bake.get("live_slots", []):
			var t: Transform2D = row["fixed"]
			out.append([t.origin.round(), snappedf(t.get_rotation(), 0.001)])
	out.sort()
	return out


func test_the_entry_is_bound_and_refuses_bad_input() -> void:
	var e := LaserEffectData2D.new()
	for m in ["set_trigger", "set_at", "set_effect", "set_align_to_beam", "set_enabled"]:
		assert_true(e.has_method(m), "LaserEffectData2D.%s is bound" % m)
	assert_eq([LaserEffectData2D.LASER_EFFECT_ON_CHARGE, LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.LASER_EFFECT_ON_DESPAWN], [LaserSoundData2D.LASER_SOUND_ON_CHARGE, LaserSoundData2D.LASER_SOUND_ON_HIT, LaserSoundData2D.LASER_SOUND_ON_DESPAWN], "the laser sound trigger ids")
	assert_eq([LaserEffectData2D.AT_EVENT, LaserEffectData2D.AT_MUZZLE, LaserEffectData2D.AT_TIP, LaserEffectData2D.AT_BODY], [0, 1, 2, 3], "serialized points")
	assert_eq([e.trigger, e.at, e.align_to_beam, e.enabled], [LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.AT_EVENT, true, true], "defaults")
	e.trigger = 1 as LaserEffectData2D.LaserEffectTrigger
	e.trigger = 14 as LaserEffectData2D.LaserEffectTrigger
	e.at = 4 as LaserEffectData2D.EffectPoint
	var trail := _layer()
	trail.trigger = EffectLayerData2D.EFFECT_TRAIL_FOLLOW
	e.effect = trail
	expect_error_sequence([
		"LaserEffectData2D: trigger must be 2 (On Charge), 3 (On Fire), 4 (On Active), 5 (On Hit), 6 (On Pierce Start), 7 (On Pierce End), 8 (On Wall Hit), 9 (On Graze), 10 (On Graze Exit), 11 (On Finish), 12 (On Ended Early) or 13 (On Despawn), keeping the old value.",
		"LaserEffectData2D: trigger must be 2 (On Charge), 3 (On Fire), 4 (On Active), 5 (On Hit), 6 (On Pierce Start), 7 (On Pierce End), 8 (On Wall Hit), 9 (On Graze), 10 (On Graze Exit), 11 (On Finish), 12 (On Ended Early) or 13 (On Despawn), keeping the old value.",
		"LaserEffectData2D: at must be 0 (Event), 1 (Muzzle), 2 (Tip) or 3 (Body), keeping the old value.",
		"LaserEffectData2D: effect must be a one-shot layer (a trail follows a bullet), keeping the old value.",
	])
	assert_eq([e.trigger, e.at], [LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.AT_EVENT], "old values kept")
	assert_null(e.effect, "no trail taken")
	var d := LaserData2D.new()
	d.effects = [e, null]
	assert_eq(d.effects.size(), 2, "entries and nulls")
	d.effects = [LaserSoundData2D.new()]
	expect_error_sequence(["LaserData2D: effects entries must be LaserEffectData2D or null, keeping the old value."])
	assert_eq(d.effects.size(), 2, "old value kept")


func test_every_event_plays_its_effect_once_where_it_happened() -> void:
	make_wall(Vector2(300, 0), Vector2(20, 400), 16)
	make_area(Vector2(150, 0), Vector2(20, 60))
	await idle(2)
	var hits: Array = []
	var walls: Array = []
	factory.laser_hit.connect(func(_t, _l, _b, p: Vector2) -> void: hits.append(p.round()))
	factory.laser_wall_hit.connect(func(_l, _b, p: Vector2, _n) -> void: walls.append(p.round()))
	var d := H.make_laser(0.125, 0.0, 0.25, 0.0, 400.0)
	d.hit_while_growing = false
	d.wall_mask = 16
	var entries: Array = []
	for trigger in [LaserEffectData2D.LASER_EFFECT_ON_CHARGE, LaserEffectData2D.LASER_EFFECT_ON_FIRE, LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.LASER_EFFECT_ON_PIERCE_START, LaserEffectData2D.LASER_EFFECT_ON_PIERCE_END, LaserEffectData2D.LASER_EFFECT_ON_WALL_HIT, LaserEffectData2D.LASER_EFFECT_ON_FINISH, LaserEffectData2D.LASER_EFFECT_ON_ENDED_EARLY]:
		entries.append(_entry(trigger))
	d.effects = entries
	# Two beams: +x into the target and the wall, -x into nothing.
	var poses: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO), Transform2D(PI, Vector2.ZERO)]
	var l := _fire(d, poses)
	step_factory(10, DT)
	assert_true(l.is_pooled(), "finished")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_CHARGE), [Vector2.ZERO, Vector2.ZERO], "On Charge once per beam, at its muzzle")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_FIRE), [Vector2.ZERO, Vector2.ZERO], "On Fire once per beam, at its muzzle")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_HIT), hits, "On Hit once per laser_hit, at the contact")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_PIERCE_START), [Vector2(150, 0)], "On Pierce Start at the contact")
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_PIERCE_END).size(), 1, "On Pierce End once (the contact ends with the laser)")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_WALL_HIT), walls, "On Wall Hit once per block")
	assert_eq(walls.size(), 1, "one block")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_FINISH), [Vector2(-400, 0), Vector2(290, 0)], "On Finish once per beam, at its tip")
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ENDED_EARLY).size(), 0, "never ended early")
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_FINISH).map(func(f): return int(f["beam"])).reduce(func(a, b): return a + b, 0), 1, "naming beams 0 and 1")


func test_effects_play_at_the_chosen_point_turned_with_the_beam() -> void:
	make_area(Vector2(100, 0), Vector2(20, 60))
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	var at_event := _entry(LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.AT_EVENT)
	var at_muzzle := _entry(LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.AT_MUZZLE)
	var at_tip := _entry(LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.AT_TIP)
	var unaligned := _entry(LaserEffectData2D.LASER_EFFECT_ON_HIT, LaserEffectData2D.AT_EVENT)
	unaligned.align_to_beam = false
	d.effects = [at_event, at_muzzle, at_tip, unaligned]
	var poses: Array[Transform2D] = [Transform2D(PI / 2.0, Vector2(100, -100))] # straight down through the target
	_fire(d, poses)
	step_factory(1, DT)
	assert_eq(_live_poses(), [[Vector2(100, -100), 1.571], [Vector2(100, 0), 0.0], [Vector2(100, 0), 1.571], [Vector2(100, 100), 1.571]], "muzzle, the contact (aligned and not), tip")


func test_effects_play_without_sounds_and_edits_reach_lasers_in_flight() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0)
	var l := _fire(d, [Transform2D(0.0, Vector2.ZERO)] as Array[Transform2D])
	step_factory(1, DT)
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 0, "no entry yet")
	assert_false(l.is_sound_armed(), "no sound armed")
	d.effects = [_entry(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE, LaserEffectData2D.AT_TIP)]
	step_factory(3, DT)
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE), [Vector2(100, 0), Vector2(100, 0), Vector2(100, 0)], "once per hitting tick at the tip, added while it fires")
	(d.effects[0] as LaserEffectData2D).enabled = false
	step_factory(1, DT)
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 3, "a disabled entry plays nothing")
	l.end_laser(false)
	step_factory(1, DT)
	assert_true(l.is_pooled(), "pooled")
	assert_gt(int(factory.debug_get_effect_state()["manual_active"]), 0, "its effects keep playing (the factory owns them)")


func test_ending_early_plays_on_ended_early_at_each_tip() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 50.0)
	d.effects = [_entry(LaserEffectData2D.LASER_EFFECT_ON_FINISH), _entry(LaserEffectData2D.LASER_EFFECT_ON_ENDED_EARLY)]
	var poses: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO), Transform2D(PI / 2.0, Vector2.ZERO)]
	var l := _fire(d, poses)
	step_factory(2, DT)
	factory.clear_active_lasers()
	step_factory(1, DT)
	assert_true(l.is_pooled(), "cleared")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_ENDED_EARLY), [Vector2(0, 50), Vector2(50, 0)], "once per beam, at its tip")
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_FINISH).size(), 0, "never On Finish")


func test_a_bolt_leaving_the_bounds_plays_on_despawn_where_it_left() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 40.0)
	d.type = LaserData2D.LASER_BOLT
	d.speed = 1600.0 # 100 px per tick
	d.effects = [_entry(LaserEffectData2D.LASER_EFFECT_ON_DESPAWN)]
	factory.despawn_bounds_rect = Rect2(-50, -50, 300, 100)
	factory.despawn_bounds_enabled = true
	var poses: Array[Transform2D] = [Transform2D(PI / 2.0, Vector2.ZERO)]
	var l := _fire(d, poses)
	step_factory(4, DT)
	assert_true(l.is_pooled(), "spent and pooled")
	var played := _played(LaserEffectData2D.LASER_EFFECT_ON_DESPAWN)
	assert_eq(played.size(), 1, "once")
	assert_gt((played[0]["position"] as Vector2).y, 50.0, "outside the bounds, where the head left")


func test_a_layer_that_cannot_play_reports_once_per_edit() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0)
	var held := _entry(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE)
	held.effect.sprite_frames.set_animation_speed(&"default", 0.0) # speed 0: no playable time
	d.effects = [held]
	var l := _fire(d, [Transform2D.IDENTITY] as Array[Transform2D])
	step_factory(4, DT)
	expect_error_sequence(["EffectLayerData2D: baked zero playable time, layer renders nothing."]) # the layer's own report, once over four events
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 0, "nothing played")
	held.effect.sprite_frames = _layer().sprite_frames # a bake edit: the layer is tried again
	step_factory(1, DT)
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 1, "plays after the edit")
	var trail := _layer()
	held.effect = trail
	trail.trigger = EffectLayerData2D.EFFECT_TRAIL_FOLLOW # turned into a trail after it was assigned
	step_factory(3, DT)
	expect_warning_sequence(["LaserEffectData2D: effect is a trail layer (a trail follows a bullet), nothing plays."])
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 1, "a trail never plays")
	l.end_laser(false)


## Spawning an effect adds nodes (SceneTree.node_added, the parent's
## child_entered_tree: user code), so a laser's effects play right after its
## tick, never between resolving an event's target and emitting it: the hit
## is announced first, with a live target, even when a node_added handler
## frees that target (it once received the freed target).
func test_effect_nodes_are_added_after_the_event_signal() -> void:
	var target := make_area(Vector2(100, 0), Vector2(20, 60))
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.5, 0.0, 400.0)
	d.effects = [_entry(LaserEffectData2D.LASER_EFFECT_ON_HIT)]
	var order: Array = []
	var on_added := func(n: Node) -> void:
		if String(n.name) == "SpriteEffectsContainer" or n is MultiMeshInstance2D:
			order.append("effect node")
			if is_instance_valid(target):
				target.queue_free()
	get_tree().node_added.connect(on_added)
	factory.laser_hit.connect(func(t: Object, _l: LaserVolley2D, _b: int, _p: Vector2) -> void:
		order.append("hit" if is_instance_valid(t) else "hit with a freed target"))
	_fire(d, [Transform2D.IDENTITY] as Array[Transform2D])
	step_factory(1, DT)
	get_tree().node_added.disconnect(on_added)
	assert_eq(order.slice(0, 2), ["hit", "effect node"], "the hit first (live target), the effect's nodes after the tick")
	assert_eq(_positions(LaserEffectData2D.LASER_EFFECT_ON_HIT), [Vector2(100, 0)], "and the effect still plays where the hit was")


## A trigger_chance roll that skips is not a failure: only a layer that
## cannot play is latched until edited (a skipped roll once latched the
## layer for good, so chance 1 later never played).
func test_a_skipped_chance_roll_never_latches_the_layer() -> void:
	var entry := _entry(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE)
	entry.effect.trigger_chance = 0.0
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0)
	d.effects = [entry]
	_fire(d, [Transform2D.IDENTITY] as Array[Transform2D])
	step_factory(4, DT)
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 0, "chance 0 never plays")
	entry.effect.trigger_chance = 1.0
	step_factory(4, DT)
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE).size(), 4, "chance 1 plays on every event")


## The unplayable-layer latch is bounded: it keeps one entry per distinct layer
## until that resource is gone (instance ids are never reused), so a game
## minting a broken layer per shot must not grow the map for the factory's
## whole life. Dead entries are dropped once the map reaches its bound; live
## broken layers keep theirs (they are tried again after an edit).
func test_the_failed_layer_latch_map_forgets_dead_layers() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 100.0)
	for i in 70: # past the bound
		var broken := EffectLayerData2D.new() # no frames: cannot bake, one error
		broken.trigger = EffectLayerData2D.EFFECT_ON_HIT # not a trail: the entry accepts it
		var entry := LaserEffectData2D.new()
		entry.trigger = LaserEffectData2D.LASER_EFFECT_ON_ACTIVE
		entry.effect = broken
		d.effects = [entry]
		var l := _fire(d, [Transform2D.IDENTITY] as Array[Transform2D])
		step_factory(1, DT) # one active event: the layer is tried and latched
		l.end_laser(false)
		step_factory(2, DT)
	expect_errors_containing("EffectLayerData2D: sprite_frames is null", 70)
	var latched := int(factory.debug_get_effect_state().get("failed_laser_layers", 999))
	assert_lte(latched, 64, "the map never grows past its bound (dead layers were dropped)")


## A burst of one particle at `at`, thrown on `trigger`.
func _burst_entry(trigger: int, at := 0, size := 20.0) -> LaserEffectData2D:
	var e := LaserEffectData2D.new()
	e.trigger = trigger as LaserEffectData2D.LaserEffectTrigger
	e.at = at as LaserEffectData2D.EffectPoint
	var burst := LookBurst2D.new()
	var particles := LookParticles2D.new()
	particles.count = 1
	particles.life_sec = 0.5
	burst.layers = [particles]
	e.burst = burst
	e.burst_size = size
	return e


## Where bursts are in the air and how big, as the shader reads them.
func _thrown() -> Array[Dictionary]:
	var out: Array[Dictionary] = []
	for row: Dictionary in factory.debug_get_look_stats().get("drawn", []):
		var mm := row["multimesh"] as MultiMesh
		var buf := mm.buffer
		var stride := buf.size() / mm.instance_count
		for i in mm.instance_count:
			var x := Vector2(buf[i * stride], buf[i * stride + 4])
			if x.length() > 0.0:
				out.append({"at": Vector2(buf[i * stride + 3], buf[i * stride + 7]), "x": x, "color": Color(buf[i * stride + 8], buf[i * stride + 9], buf[i * stride + 10], buf[i * stride + 11])})
	return out


func test_a_burst_flies_at_each_point_as_big_as_told() -> void:
	make_area(Vector2(100, 0), Vector2(20, 60))
	await idle(2)
	var expected := {LaserEffectData2D.AT_EVENT: Vector2(100, 0), LaserEffectData2D.AT_MUZZLE: Vector2(0, 0), LaserEffectData2D.AT_TIP: Vector2(200, 0)}
	for at: int in expected:
		factory.reset()
		await idle(1)
		var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
		d.effects = [_burst_entry(LaserEffectData2D.LASER_EFFECT_ON_HIT, at, 44.0)]
		d.effects[0].burst_color = Color.RED
		_fire(d, [Transform2D()] as Array[Transform2D])
		step_factory(1, DT)
		var thrown := _thrown()
		assert_eq(thrown.size(), 1, "point %d: one burst" % at)
		assert_almost_eq(thrown[0].at, expected[at], Vector2(0.5, 0.5), "point %d" % at)
		assert_almost_eq((thrown[0].x as Vector2).length(), 44.0, 0.01, "44 px")
		assert_eq(thrown[0].color, Color.RED, "in its color")


func test_a_burst_on_the_body_flies_anywhere_along_a_bent_beam() -> void:
	make_wall(Vector2(200, 0), Vector2(20, 400), 16)
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 600.0)
	d.wall_mask = 16
	d.reflections = 1
	d.effects = [_burst_entry(LaserEffectData2D.LASER_EFFECT_ON_ACTIVE, LaserEffectData2D.AT_BODY)]
	var l := _fire(d, [Transform2D(0.5, Vector2.ZERO)] as Array[Transform2D])
	step_factory(6, DT) # each lives 0.5 s
	var thrown := _thrown()
	assert_gt(thrown.size(), 3, "one per hitting tick")
	var points: PackedVector2Array = l.get_beam_points(0)
	assert_eq(points.size(), 3, "reflected once")
	var spots := {}
	for one in thrown:
		var off := INF
		for k in range(1, points.size()):
			off = minf(off, (one.at as Vector2).distance_to(Geometry2D.get_closest_point_to_segment(one.at, points[k - 1], points[k])))
		assert_lt(off, 0.1, "on the beam")
		spots[(one.at as Vector2).round()] = true
	assert_gt(spots.size(), 2, "at other places each time")


func test_a_burst_and_a_layer_of_one_entry_both_play() -> void:
	var e := _burst_entry(LaserEffectData2D.LASER_EFFECT_ON_FIRE)
	e.effect = _layer()
	var d := H.make_laser()
	d.effects = [e]
	_fire(d, [Transform2D(0.0, Vector2(30, 40))] as Array[Transform2D])
	step_factory(1, DT)
	assert_eq(_played(LaserEffectData2D.LASER_EFFECT_ON_FIRE).size(), 1, "the layer")
	assert_eq(_thrown().size(), 1, "the burst")
	e.enabled = false
	_fire(d, [Transform2D()] as Array[Transform2D])
	step_factory(1, DT)
	assert_eq(_thrown().size(), 1, "switched off")


func test_the_burst_size_is_shown_and_checked() -> void:
	var e := LaserEffectData2D.new()
	var shown := func(property: String) -> bool:
		for p in e.get_property_list():
			if p.name == property:
				return (p.usage & PROPERTY_USAGE_EDITOR) != 0
		return false
	assert_false(shown.call("burst_size"), "nothing to size")
	e.burst = LookBurst2D.new()
	assert_true(shown.call("burst_size"), "a burst has a size")
	assert_true(shown.call("burst_color"), "and a color")
	e.burst_size = NAN
	e.burst_size = -1.0
	e.burst_color = Color(INF, 0, 0)
	expect_error_sequence([
		"LaserEffectData2D: burst_size must be a finite number > 0, keeping the old value.",
		"LaserEffectData2D: burst_size must be a finite number > 0, keeping the old value.",
		"LaserEffectData2D: burst_color must be finite, keeping the old value.",
	])
	assert_eq(e.burst_size, 32.0, "the default stays")


func test_a_burst_handler_that_frees_the_factory_is_survived() -> void:
	var d := H.make_laser()
	var e := _burst_entry(LaserEffectData2D.LASER_EFFECT_ON_FIRE)
	d.effects = [e, _burst_entry(LaserEffectData2D.LASER_EFFECT_ON_FIRE)]
	_fire(d, [Transform2D()] as Array[Transform2D])
	e.burst.changed.connect(func() -> void:
		if is_instance_valid(factory):
			factory.free())
	(e.burst.layers as Array).append(LookParticles2D.new()) # heard when it is thrown
	step_factory(1, DT)
	await idle(2)
	pass_test("no crash")
