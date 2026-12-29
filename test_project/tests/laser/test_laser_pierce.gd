extends BlastTest
## Laser hits: every hitting tick a beam queries the physics space along its
## length (collision_mask, bodies and/or areas). A target it starts touching
## gets laser_pierce_started then laser_hit (nearest first, at its position
## projected onto the beam); hit_interval_sec repeats laser_hit while it stays
## (no burst after a hitch); one it stops touching gets laser_pierce_ended (a
## freed one ends silently); every contact ends when the laser stops hitting.
## pierce_limit N hits the N nearest targets and cuts the beam at the last.
## Charging never hits; a handler that ends the laser stops the tick's hits.

const DT := 0.0625

var log_entries: Array = [] # [tick, kind, target name, beam, position x]
var tick := 0
var a: Area2D
var b: Area2D
var c: Area2D


func before_each() -> void:
	await super()
	log_entries.clear()
	tick = 0
	a = _target("A", 100.0)
	b = _target("B", 200.0)
	c = _target("C", 300.0)
	factory.laser_pierce_started.connect(func(t: Object, _l: LaserVolley2D, i: int, p: Vector2) -> void: log_entries.append([tick, "start", str(t.name), i, roundi(p.x)]))
	factory.laser_hit.connect(func(t: Object, _l: LaserVolley2D, i: int, p: Vector2) -> void: log_entries.append([tick, "hit", str(t.name), i, roundi(p.x)]))
	factory.laser_pierce_ended.connect(func(t: Object, _l: LaserVolley2D, i: int) -> void: log_entries.append([tick, "end", str(t.name), i]))
	await idle(2) # the targets join the physics space


func _target(n: String, x: float) -> Area2D:
	var t := make_area(Vector2(x, 0), Vector2(20, 60))
	t.name = n
	return t


func _step(k: int) -> void:
	for i in k:
		tick += 1
		step_factory(1, DT)


func _fire(data: LaserData2D) -> LaserVolley2D:
	var t: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO)]
	return factory.spawn_laser(data, t)


func _kinds() -> Array:
	var out: Array = []
	for e in log_entries:
		out.append("%s:%s" % [e[1], e[2]])
	return out


func test_every_target_along_the_beam_is_started_then_hit_nearest_first() -> void:
	var l := _fire(H.make_laser(0.0, 0.0, 0.0, 0.0))
	_step(1)
	assert_eq(log_entries, [[1, "start", "A", 0, 100], [1, "hit", "A", 0, 100], [1, "start", "B", 0, 200], [1, "hit", "B", 0, 200], [1, "start", "C", 0, 300], [1, "hit", "C", 0, 300]], "one start + hit each, nearest first, on the beam")
	assert_eq(l.get_pierced_targets(0), [a, b, c], "the readout, nearest first")
	_step(3)
	assert_eq(log_entries.size(), 6, "no interval: one hit per contact")


func test_hit_interval_repeats_hits_and_never_bursts() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 150.0) # reaches A only
	d.hit_interval_sec = 0.125
	_fire(d)
	_step(5)
	assert_eq(log_entries, [[1, "start", "A", 0, 100], [1, "hit", "A", 0, 100], [3, "hit", "A", 0, 100], [5, "hit", "A", 0, 100]], "every 0.125 s")
	log_entries.clear()
	tick = 0
	step_factory(1, 1.0) # a one-second hitch
	tick = 1
	_step(1)
	assert_eq(_kinds(), ["hit:A"], "one hit after the hitch, never the eight it missed")


## Raising hit_interval_sec on a live laser must reach a contact that already
## started (it was scheduled at INF while the interval was 0): its start hit
## was its last one, so the next comes one interval after it, never sooner.
func test_raising_the_hit_interval_reaches_an_open_contact() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 150.0) # reaches A only
	_fire(d)
	_step(1)
	assert_eq(log_entries, [[1, "start", "A", 0, 100], [1, "hit", "A", 0, 100]], "one hit while the interval is 0")
	log_entries.clear()
	d.hit_interval_sec = 0.25 # 4 ticks of 1/16 s
	_step(3)
	assert_eq(log_entries, [], "no hit before one interval since the start hit")
	_step(1)
	assert_eq(log_entries, [[5, "hit", "A", 0, 100]], "the raised interval reaches the open contact, one interval after its start hit")
	log_entries.clear()
	_step(4)
	assert_eq(log_entries, [[9, "hit", "A", 0, 100]], "and repeats every 0.25 s")


## Raised long after the start hit: the overdue repeat comes once at once,
## never a burst of the hits the interval would have sent.
func test_raising_the_hit_interval_late_hits_once_then_repeats() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 150.0)
	_fire(d)
	_step(10)
	log_entries.clear()
	d.hit_interval_sec = 0.25
	_step(1)
	assert_eq(log_entries, [[11, "hit", "A", 0, 100]], "one overdue hit")
	log_entries.clear()
	_step(4)
	assert_eq(log_entries, [[15, "hit", "A", 0, 100]], "then every 0.25 s")


func test_pierce_limit_hits_the_nearest_and_cuts_the_beam() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0)
	d.pierce_limit = 2
	var l := _fire(d)
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "start:B", "hit:B"], "the two nearest")
	assert_almost_eq(l.get_beam_length(0), 200.0, 0.01, "cut at the second target")
	assert_almost_eq(l.get_beam_end(0).x, 200.0, 0.01, "it ends on B")
	d.pierce_limit = 1
	_step(1)
	assert_eq(_kinds().slice(4), ["end:B"], "an edit in flight: B is no longer touched")
	assert_almost_eq(l.get_beam_length(0), 100.0, 0.01, "stops at the first target")


func test_a_target_that_leaves_ends_and_a_freed_one_ends_silently() -> void:
	_fire(H.make_laser(0.0, 0.0, 0.0, 0.0))
	_step(1)
	log_entries.clear()
	c.position = Vector2(300, 500) # out of the beam
	b.free()
	await idle(1) # the physics space sees the move (one factory tick too)
	tick = 2
	assert_eq(_kinds(), ["end:C"], "C ended, B (freed) ended silently")


func test_every_contact_ends_when_the_laser_stops_hitting() -> void:
	var l := _fire(H.make_laser(0.0, 0.0, 0.125, 0.125))
	_step(1)
	log_entries.clear()
	_step(2) # active ends on tick 2: fading
	assert_eq(_kinds(), ["end:A", "end:B", "end:C"], "fading ends every contact")
	assert_eq(l.get_pierced_targets(0), [], "nothing touched")


func test_charging_never_hits_and_growing_hits_only_when_asked() -> void:
	var d := H.make_laser(0.125, 0.125, 0.0, 0.0)
	d.hit_while_growing = false
	_fire(d)
	_step(3) # charging 2 ticks, growing from tick 2
	assert_eq(log_entries, [], "no hits while charging or (hit_while_growing off) growing")
	_step(2)
	assert_eq(_kinds().slice(0, 2), ["start:A", "hit:A"], "active: hits")


func test_bodies_and_areas_can_be_left_out() -> void:
	var wall := make_wall(Vector2(250, 0), Vector2(20, 60))
	wall.name = "W"
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0)
	d.collide_with_areas = false
	_fire(d)
	_step(1)
	assert_eq(_kinds(), ["start:W", "hit:W"], "bodies only")
	log_entries.clear()
	d.collide_with_areas = true
	d.collide_with_bodies = false
	_step(1)
	assert_eq(_kinds(), ["end:W", "start:A", "hit:A", "start:B", "hit:B", "start:C", "hit:C"], "areas only (edits reach the laser)")


func test_a_handler_that_ends_the_laser_stops_the_hits_of_that_tick() -> void:
	var l := _fire(H.make_laser(0.0, 0.0, 0.0, 0.25))
	factory.laser_hit.connect(func(_t: Object, laser: LaserVolley2D, _i: int, _p: Vector2) -> void: laser.end_laser(), CONNECT_ONE_SHOT)
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "end:A"], "the first hit ended it: B and C never start (nor end), A ends at once")
	_step(1)
	assert_eq(_kinds().size(), 3, "nothing more")
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_FADING, "fading")


## The same from laser_pierce_ended, which runs before the tick's hits: a
## repeat due on a staying target and a new contact neither hit nor start.
func test_a_crowd_in_the_beam_never_hides_the_nearest() -> void:
	for i in 60:
		_target("near%d" % i, 330.0 + i * 2.0)
	await idle(2)
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 600.0)
	d.pierce_limit = 2
	d.max_hits_per_beam = 4 # the physics server names any 4 of the 63
	var from_the_right: Array[Transform2D] = [Transform2D(PI, Vector2(500, 0))]
	var l := factory.spawn_laser(d, from_the_right)
	_step(1)
	assert_eq(_kinds(), ["start:near59", "hit:near59", "start:near58", "hit:near58"], "the two nearest")
	assert_almost_eq(l.get_beam_length(0), 54.0, 0.01, "it ends at the second")


## The end a beam's hits gave it is drawn from the first tick on (it once
## flashed through its target from its full length) and kept while it fades (it
## shot through the target it had stopped at).
func test_a_beam_stopped_by_pierce_limit_never_shows_farther_than_its_target() -> void:
	var d := H.make_laser(0.0, 0.0, 0.25, 0.25, 600.0)
	d.pierce_limit = 2
	var t: Array[Transform2D] = [Transform2D()]
	var l := factory.spawn_laser(d, t)
	var farthest := []
	for i in 7:
		step_factory(1, 0.0625)
		for f in [0.0, 0.5, 1.0]:
			farthest.append(roundi(l.debug_get_draw_state(f)[0]["points"][-1].x))
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_FADING, "seen fading too")
	assert_eq(farthest.max(), 200, "never past it")


func test_a_pierce_ended_handler_that_ends_the_laser_stops_the_hits_of_that_tick() -> void:
	var d := H.make_laser(0.0, 0.0, 0.0, 0.25)
	d.hit_interval_sec = DT # a repeat every tick
	var l := _fire(d)
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "start:B", "hit:B", "start:C", "hit:C"], "all three on the first tick")
	log_entries.clear()
	b.position = Vector2(200, 800) # B leaves the beam
	var newcomer := _target("D", 250.0) # a new contact next tick
	factory.laser_pierce_ended.connect(func(_t: Object, laser: LaserVolley2D, _i: int) -> void: laser.end_laser(), CONNECT_ONE_SHOT)
	await physics(1) # the space sees the move before the factory ticks
	_step(1)
	assert_eq(_kinds(), ["end:B", "end:A", "end:C"], "B ended; nothing hits or starts after; A and C end with the laser")
	assert_eq(l.get_phase(), LaserVolley2D.PHASE_FADING, "fading")
	assert_true(is_instance_valid(newcomer), "the newcomer was never touched")


func test_two_beams_hit_on_their_own_index() -> void:
	var up := make_area(Vector2(0, -150), Vector2(60, 20))
	up.name = "U"
	await idle(2)
	var t: Array[Transform2D] = [Transform2D(0.0, Vector2.ZERO), Transform2D(-PI / 2.0, Vector2.ZERO)]
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 250.0)
	factory.spawn_laser(d, t)
	_step(1)
	var by_beam := {}
	for e in log_entries:
		if e[1] == "hit":
			by_beam[e[2]] = e[3]
	assert_eq(by_beam, {"A": 0, "B": 0, "U": 1}, "each target on the beam that touched it")


func test_bullets_and_other_plugin_nodes_are_never_laser_targets() -> void:
	# Bullets on the laser's mask (value 4), between A, B and C: a volley is one
	# physics area inside the factory, never a target (the one target filter).
	var data := H.make_volley_data(2, 0.0, 30.0)
	data.collision_layer = 4
	data.monitorable = true
	data.transforms = [Transform2D(0.0, Vector2(150, 0)), Transform2D(0.0, Vector2(250, 0))]
	var v := factory.spawn_volley(data)
	await idle(2) # the volley's area joins the space
	var l := _fire(H.make_laser(0.0, 0.0, 0.0, 0.0))
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "start:B", "hit:B", "start:C", "hit:C"], "only the game's nodes")
	var names: Array = []
	for t in l.get_pierced_targets(0):
		names.append(str(t.name))
	assert_eq(names, ["A", "B", "C"], "and only they are pierced")
	assert_true(v.is_bullet_status_enabled(0), "the bullets are untouched")


## A target a hit handler queue_frees in the middle of a tick (a bomb killing
## B while A is hit) is gone for the rest of the tick, like at the next
## gather and like for bullets: B gets no start and no hit.
func test_a_target_queued_for_deletion_mid_tick_is_not_hit() -> void:
	factory.laser_hit.connect(func(t: Object, _l: LaserVolley2D, _i: int, _p: Vector2) -> void:
		if t == a and is_instance_valid(b):
			b.queue_free())
	_fire(H.make_laser(0.0, 0.0, 0.0, 0.0))
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "start:C", "hit:C"], "B was queued before its turn")


## The same when B is the hurtbox of an enemy root the handler queue_frees.
func test_a_target_inside_a_node_queued_mid_tick_is_not_hit() -> void:
	var enemy := Node2D.new()
	add(enemy)
	b.reparent(enemy)
	await idle(2)
	factory.laser_hit.connect(func(t: Object, _l: LaserVolley2D, _i: int, _p: Vector2) -> void:
		if t == a and is_instance_valid(enemy):
			enemy.queue_free())
	_fire(H.make_laser(0.0, 0.0, 0.0, 0.0))
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "start:C", "hit:C"], "B went with its root")


## A hurtbox a game switched off (monitorable = false: a dead or not yet
## spawned enemy) is not there for a beam, exactly as for a bullet. Godot's own
## shape queries still find it: beams kept hitting invisible enemies.
func test_a_hurtbox_that_is_switched_off_is_not_there() -> void:
	b.monitorable = false
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0)
	d.pierce_limit = 2
	var l := _fire(d)
	_step(1)
	assert_eq(_kinds(), ["start:A", "hit:A", "start:C", "hit:C"], "the beam goes through it, it takes no place of the limit")
	log_entries.clear()
	a.monitorable = false # dies while the beam is on it
	_step(1)
	assert_eq(_kinds(), ["end:A"], "the contact is over")
	assert_eq(l.get_pierced_targets(0), [c], "only what is there")
	log_entries.clear()
	b.monitorable = true
	_step(1)
	assert_eq(_kinds(), ["start:B", "hit:B"], "back again, it is hit again")


func test_a_fast_head_flies_through_a_switched_off_hurtbox() -> void:
	b.monitorable = false
	var d := H.make_laser(0.0, 0.0, 0.0, 0.0, 40.0)
	d.type = LaserData2D.LASER_BOLT
	d.speed = 4000.0
	d.active_sec = 0.5
	_fire(d)
	_step(2)
	assert_eq(_kinds().filter(func(k: String) -> bool: return k.begins_with("hit")), ["hit:A", "hit:C"], "past B")
