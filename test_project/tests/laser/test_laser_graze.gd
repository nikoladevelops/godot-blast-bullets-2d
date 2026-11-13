extends BlastTest
## Laser graze: while a laser hits, every zone target within a ring's radius
## of a beam (its distance to the beam's polyline, + half the beam's width
## with count_bullet_size) grazes that ring: laser_grazed(target, laser,
## beam_index, zone, ring_index), rings touched in one tick largest first,
## each once per visit (Once) or again after leaving (After Exit); leaving
## fires laser_graze_exited once per visit that grazed, with its deepest ring.
## Charging and spent beams never graze. A handler that clears or re-arms the
## zones drops the rest of the batch; a freed target drops its events.
## graze_set_zones refuses an empty group, no zones, more than 4 zones and a
## finished laser, changing nothing.

const DT := 0.0625
const GROUP := &"laser_graze_targets"

var graze_log: Array = [] # [kind, target name, beam, zone index, ring]
var zones: Array = []


func before_each() -> void:
	await super()
	graze_log.clear()
	zones.clear()
	factory.laser_grazed.connect(func(t: Object, _l, b: int, z, r: int) -> void: graze_log.append(["graze", str(t.name) if t != null else "", b, zones.find(z), r]))
	factory.laser_graze_exited.connect(func(t: Object, _l, b: int, z, r: int) -> void: graze_log.append(["exit", str(t.name) if t != null else "", b, zones.find(z), r]))


func _target(n: String, pos: Vector2) -> Node2D:
	var t := Node2D.new()
	t.name = n
	t.position = pos
	add(t)
	t.add_to_group(GROUP)
	return t


## A +X beam of `length` from the origin, grazed by `zone_list`.
func _laser(zone_list: Array, length := 300.0, data: LaserData2D = null) -> LaserVolley2D:
	zones = zone_list
	var d := data if data != null else H.make_laser(0.0, 0.0, 0.0, 0.0, length)
	var poses: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO)]
	var l := factory.spawn_laser(d, poses)
	assert_true(l.graze_set_zones(zone_list, GROUP), "armed")
	return l


func test_rings_fire_largest_first_once_per_visit_then_one_exit() -> void:
	var t := _target("A", Vector2(150, 10)) # 10 px beside the beam
	_laser([H.make_graze_zone([20.0, 50.0, 35.0])])
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 1], ["graze", "A", 0, 0, 2], ["graze", "A", 0, 0, 0]], "largest radius first, every ring once")
	step_factory(3, DT)
	assert_eq(graze_log.size(), 3, "staying inside grazes nothing more")
	t.position = Vector2(150, 200)
	step_factory(1, DT)
	assert_eq(graze_log.back(), ["exit", "A", 0, 0, 0], "one exit, naming the deepest ring (20 px)")
	t.position = Vector2(150, 10)
	step_factory(2, DT)
	assert_eq(graze_log.size(), 4, "Once: a second visit grazes nothing")


func test_after_exit_rearms_the_rings() -> void:
	var t := _target("A", Vector2(150, 30))
	var zone := H.make_graze_zone([50.0])
	zone.regraze = GrazeZone2D.REGRAZE_AFTER_EXIT
	_laser([zone])
	step_factory(1, DT)
	t.position = Vector2(150, 200)
	step_factory(1, DT)
	t.position = Vector2(150, 30)
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0], ["exit", "A", 0, 0, 0], ["graze", "A", 0, 0, 0]], "graze, exit, graze again")


## GrazeZone2D.enabled off must match the bullet contract: the zone tests
## nothing and an open visit ends silently.
func test_a_disabled_zone_never_grazes() -> void:
	_target("A", Vector2(150, 10))
	var z := H.make_graze_zone([50.0])
	z.enabled = false
	_laser([z])
	step_factory(3, DT)
	assert_eq(graze_log, [], "a disabled zone never grazes")


func test_disabling_a_zone_ends_its_visit_silently() -> void:
	var t := _target("A", Vector2(150, 10))
	var z := H.make_graze_zone([50.0])
	_laser([z])
	step_factory(1, DT)
	assert_eq(graze_log.size(), 1, "grazed while the zone is on")
	z.enabled = false
	step_factory(1, DT)
	assert_eq(graze_log.size(), 1, "disabling tests nothing and exits nothing")
	t.position = Vector2(150, 400)
	step_factory(1, DT)
	assert_eq(graze_log.size(), 1, "the visit already ended silently: no exit when it leaves")
	z.enabled = true
	t.position = Vector2(150, 10)
	step_factory(2, DT)
	assert_eq(graze_log.size(), 1, "Once survives the disabled window")


## The outer ring is inclusive everywhere around the beam (beside it, past
## its tip, off its end at an angle; + half its width with count_bullet_size);
## a hair outside never grazes. (The beam's box grown by the largest ring
## culls far targets before the exact distance: the edge must survive it.)
func test_the_outer_ring_edge_grazes_all_around_the_beam(c: Array = use_parameters([
		[Vector2(150, 50), false, true], [Vector2(150, -50), false, true],
		[Vector2(350, 0), false, true], [Vector2(-50, 0), false, true], [Vector2(330, 40), false, true],
		[Vector2(150, 50.5), false, false], [Vector2(351, 0), false, false],
		[Vector2(150, 56), true, true], [Vector2(150, 56.5), true, false]])) -> void:
	_target("A", c[0])
	_laser([H.make_graze_zone([50.0], c[1])]) # 300 px along +X, 12 px wide
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]] if c[2] else [], "%s (count_bullet_size %s)" % [c[0], c[1]])


func test_count_bullet_size_adds_half_the_beam_width() -> void:
	_target("A", Vector2(150, 54)) # the ring reaches 50, the 12 px beam's edge 6 more
	_laser([H.make_graze_zone([50.0]), H.make_graze_zone([50.0], true)])
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 1, 0]], "only the zone that counts the beam's width")


func test_the_distance_is_to_the_beam_not_its_end() -> void:
	_target("A", Vector2(320, 0)) # 20 px past the end of a 300 px beam
	_target("B", Vector2(-30, 0)) # 30 px behind the muzzle
	_laser([H.make_graze_zone([25.0])])
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "measured to the nearest point of the segment")


func test_every_beam_grazes_on_its_own_index() -> void:
	_target("A", Vector2(0, 150)) # beside a downward beam
	zones = [H.make_graze_zone([30.0])]
	var poses: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO), Transform2D(PI / 2.0, Vector2(10, 0))]
	var l := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.0, 0.0, 300.0), poses)
	l.graze_set_zones(zones, GROUP)
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 1, 0, 0]], "beam 1 (10 px away), not beam 0 (150 px)")


func test_charging_never_grazes() -> void:
	_target("A", Vector2(150, 10))
	_laser([H.make_graze_zone([50.0])], 300.0, H.make_laser(0.25, 0.0, 0.0, 0.0, 300.0))
	step_factory(3, DT)
	assert_eq(graze_log, [], "the warning line is no hazard")
	step_factory(2, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "grazes once it fires")


func test_a_freed_target_hands_its_visit_to_another_target_inside() -> void:
	var a := _target("A", Vector2(100, 10))
	var b := _target("B", Vector2(200, 10)) # as near: tree order picks A
	_laser([H.make_graze_zone([30.0])])
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "the nearest target grazes")
	a.queue_free()
	await idle(1)
	step_factory(2, DT)
	assert_eq(graze_log.size(), 1, "Once: B joins the visit without a second graze")
	b.position = Vector2(200, 200)
	step_factory(1, DT)
	assert_eq(graze_log.back(), ["exit", "B", 0, 0, 0], "the visit moved to B: its exit names B")


func test_a_freed_target_with_nobody_else_inside_ends_the_visit_silently() -> void:
	var a := _target("A", Vector2(100, 10))
	_laser([H.make_graze_zone([30.0])])
	step_factory(1, DT)
	a.queue_free()
	await idle(1)
	step_factory(3, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "no exit for a vanished target")


func test_a_handler_that_clears_the_zones_drops_the_rest_of_the_batch() -> void:
	_target("A", Vector2(150, 10))
	var l := _laser([H.make_graze_zone([50.0, 20.0]), H.make_graze_zone([40.0, 30.0])])
	factory.laser_grazed.connect(func(_t, laser: LaserVolley2D, _b, _z, _r) -> void: laser.graze_clear(), CONNECT_ONE_SHOT)
	step_factory(3, DT)
	expect_no_errors()
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "the first event ran its handler; the other three were dropped")
	assert_false(l.is_graze_armed(), "cleared")


func test_a_handler_that_rearms_the_zones_drops_the_batch_and_the_new_zone_grazes_next_tick() -> void:
	_target("A", Vector2(150, 10))
	var l := _laser([H.make_graze_zone([50.0, 20.0]), H.make_graze_zone([40.0, 30.0])])
	var fresh := H.make_graze_zone([60.0])
	factory.laser_grazed.connect(func(_t, laser: LaserVolley2D, _b, _z, _r) -> void:
		zones = [fresh]
		laser.graze_set_zones([fresh], GROUP), CONNECT_ONE_SHOT)
	step_factory(1, DT)
	assert_eq(graze_log.size(), 1, "the old batch stops after its first event")
	step_factory(1, DT)
	expect_no_errors()
	assert_eq(graze_log.back(), ["graze", "A", 0, 0, 0], "the new zone grazes from the next tick")
	assert_eq(l.get_graze_zones(), [fresh], "re-armed")


func test_graze_set_zones_refuses_bad_requests_and_changes_nothing() -> void:
	var z := H.make_graze_zone([30.0])
	var l := _laser([z])
	assert_false(l.graze_set_zones([z], &""), "no group")
	expect_error_sequence(["graze_set_zones: target_group is empty (name the group whose nodes graze this laser), nothing changed."])
	assert_false(l.graze_set_zones([null, 3], GROUP), "no zone")
	expect_error_sequence(["graze_set_zones: zones holds no GrazeZone2D, nothing changed."])
	var five: Array = []
	for i in 5:
		five.append(H.make_graze_zone([10.0 + i]))
	assert_false(l.graze_set_zones(five, GROUP), "too many")
	expect_error_sequence(["graze_set_zones: at most 4 zones (got 5), nothing changed."])
	assert_eq(l.get_graze_zones(), [z], "the old zones kept")
	l.end_laser(false)
	step_factory(1, DT)
	assert_true(l.is_pooled(), "pooled")
	assert_false(l.graze_set_zones([z], GROUP), "a finished laser")
	expect_error_sequence(["graze_set_zones: this laser finished (it waits in the pool), so this handle is stale. Fire a new laser instead."])


func test_a_pooled_laser_is_disarmed_and_its_next_life_starts_unarmed() -> void:
	var z := H.make_graze_zone([30.0])
	var l := _laser([z])
	l.end_laser(false)
	step_factory(1, DT)
	assert_eq([l.is_graze_armed(), l.get_graze_zones()], [false, []], "the pool dropped the zones")
	var poses: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO)]
	var again := factory.spawn_laser(H.make_laser(0.0, 0.0, 0.0, 0.0, 300.0), poses)
	assert_eq(again, l, "the same laser from the pool")
	assert_false(again.is_graze_armed(), "unarmed")


## A target that leaves the graze group while a beam is inside it ends the
## visit silently (like a freed target, like bullet grazes).
func test_a_target_leaving_the_group_ends_the_visit_silently() -> void:
	var a := _target("A", Vector2(100, 10))
	_laser([H.make_graze_zone([30.0])])
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "grazed")
	a.remove_from_group(GROUP)
	step_factory(3, DT)
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "no exit for a target that left the group")


## A bolt that is spent (here: it left the despawn bounds) while grazing ends
## its visit silently: a spent beam is gone, like a killed bullet.
func test_a_spent_bolt_ends_its_visit_silently() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 40.0)
	d.type = LaserData2D.LASER_BOLT
	d.speed = 320.0 # 20 px per tick
	factory.despawn_bounds_enabled = true
	factory.despawn_bounds_rect = Rect2(-20, -20, 60, 40) # x up to 40: the bolt leaves soon
	_target("A", Vector2(40, 10))
	_laser([H.make_graze_zone([30.0])], 40.0, d)
	var spent := false
	for i in 10:
		step_factory(1, DT)
		if factory.get_active_laser_count() == 0:
			spent = true
			break
	assert_true(spent, "the bolt was spent and the laser finished")
	assert_eq(graze_log, [["graze", "A", 0, 0, 0]], "grazed, then no exit for the spent bolt")


## The On Graze Exit event names the visit's target, so its sound/effect must
## land where THAT target is when the visit ends, not on whichever target
## happens to be nearest the beam (never at the world origin, never where the
## target stood when it grazed).
func test_the_exit_sound_lands_on_the_exiting_target() -> void:
	var a := _target("A", Vector2(150, 10)) # grazes the 30 px ring
	_target("B", Vector2(200, 60)) # nearest once A leaves, but outside the ring
	var l := _laser([H.make_graze_zone([30.0])])
	var entry := LaserSoundData2D.new()
	entry.enabled = true
	entry.trigger = LaserSoundData2D.LASER_SOUND_ON_GRAZE_EXIT
	entry.streams = [H.make_sound_stream()]
	l.sound_set_effects([entry], null)
	factory.debug_set_sound_offer_log_enabled(true)
	step_factory(1, DT)
	assert_eq(graze_log.size(), 1, "A grazes")
	a.position = Vector2(150, 200) # A leaves; B is nearest but outside the ring
	step_factory(1, DT)
	var exits: Array = factory.debug_get_sound_offer_log().filter(func(e): return int(e["trigger"]) == LaserSoundData2D.LASER_SOUND_ON_GRAZE_EXIT)
	assert_eq(exits.size(), 1, "one exit offer")
	assert_almost_eq(exits[0]["position"], Vector2(150, 200), Vector2(0.5, 0.5), "the exit lands on the exiting target as it is now, not the nearest one")


## Null zone entries keep their index, like a bullet volley's: [null, zone]
## grazes as zone 1 and get_graze_zones lists both (the laser compacted the
## array: zone 0, and a zone_index filter of 1 never matched).
func test_null_zone_entries_keep_their_index() -> void:
	var zone := H.make_graze_zone([30.0])
	_target("A", Vector2(150, 10))
	var l := _laser([null, zone])
	var listed := l.get_graze_zones()
	assert_eq([listed.size(), listed[0] == null, listed[1] == zone], [2, true, true], "both entries, the null kept")
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 1, 0]], "zone index 1")


## Equal radii: the exit names the HIGHER ring index, like the bullet path
## (the laser named the lower one).
func test_an_exit_names_the_last_of_equal_deepest_rings() -> void:
	var t := _target("A", Vector2(150, 10))
	_laser([H.make_graze_zone([20.0, 20.0])])
	step_factory(1, DT)
	t.position = Vector2(150, 200)
	step_factory(1, DT)
	assert_eq(graze_log.back(), ["exit", "A", 0, 0, 1], "ring 1 of the tie")


## A laser spawner never grazes itself (the bullet rule): with the default
## Graze settings it shares the factory's list, which holds the spawner when
## it is in the group; it spent the Once ring on itself.
func test_a_laser_spawner_never_grazes_itself() -> void:
	var lsp := LaserSpawner2D.new()
	lsp.set_shooting_enabled(false)
	lsp.laser_data = H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	lsp.pattern_source = LaserSpawner2D.PATTERN_FROM_SELF
	lsp.graze_zones = [H.make_graze_zone([30.0])]
	lsp.graze_enabled = true
	lsp.graze_node_group = GROUP
	add(lsp)
	lsp.set_bullet_factory(factory)
	lsp.add_to_group(GROUP)
	zones = lsp.graze_zones
	_target("B", Vector2(100, 10))
	assert_true(lsp.shoot_once(), "fires")
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "B", 0, 0, 0]], "only the real target grazes")


## A live re-apply with the zones a laser already holds is "armed alike" and
## leaves it alone, also with a null slot before a zone (the check compared
## compacted entries against the slot-kept zones: every
## apply_to_live_lasers(LIVE_GRAZE) re-armed and spent rings fired again).
func test_a_live_reapply_with_a_null_slot_keeps_spent_rings_spent() -> void:
	var lsp := LaserSpawner2D.new()
	lsp.set_shooting_enabled(false)
	lsp.laser_data = H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	lsp.pattern_source = LaserSpawner2D.PATTERN_FROM_SELF
	var zone := H.make_graze_zone([30.0])
	lsp.graze_zones = [null, zone]
	lsp.graze_enabled = true
	lsp.graze_node_group = GROUP
	add(lsp)
	lsp.set_bullet_factory(factory)
	zones = [null, zone]
	_target("A", Vector2(100, 10))
	assert_true(lsp.shoot_once(), "fires")
	step_factory(1, DT)
	assert_eq(graze_log, [["graze", "A", 0, 1, 0]], "grazed once")
	for k in 3:
		lsp.apply_to_live_lasers(LaserSpawner2D.LIVE_GRAZE)
		step_factory(1, DT)
	assert_eq(graze_log.size(), 1, "armed alike: the Once ring stays spent")


## Read-backs keep the slots a script armed, like the bullet volley: nulls in
## place, as plain nulls (sound entries were compacted; empty zone slots read
## a null Object).
func test_null_slots_read_back_in_place() -> void:
	var l := _laser([H.make_graze_zone([30.0]), null, H.make_graze_zone([20.0])])
	var listed := l.get_graze_zones()
	assert_eq(typeof(listed[1]), TYPE_NIL, "a plain null zone slot")
	var s := H.make_laser_sound(LaserSoundData2D.LASER_SOUND_ON_HIT)
	assert_true(l.sound_set_effects([s, null, s], GROUP), "armed")
	assert_eq(l.sound_get_effects(), [s, null, s], "sound slots in place")
	assert_true(l.is_sound_armed(), "armed with nulls between")
