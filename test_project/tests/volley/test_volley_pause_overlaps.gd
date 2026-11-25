extends BlastTest
## Overlaps around a factory pause (set_is_factory_processing_bullets):
## an overlap that starts while paused registers exactly once on resume; one
## that starts AND ends during the pause is cancelled; overlaps already
## counted before the pause are never re-reported; parked records never
## survive into a pooled volley's next life.

var hits := 0
var arena_wall: StaticBody2D


func _on_body(_b: Object, _v: BulletVolley2D, _i: int) -> void:
	hits += 1


func _data(max_hits := 0) -> BulletVolleyData2D:
	var d := H.make_volley_data(1, 0.0, 30.0)
	d.transforms = [Transform2D(0.0, Vector2(-300, 0))]
	d.monitorable = true
	d.set_collision_mask_from_array([3])
	d.collision_shape = H.make_circle_shape(6.0)
	d.bullet_max_collision_count = max_hits
	return d


func before_each() -> void:
	await super()
	hits = 0
	factory.body_entered.connect(_on_body)
	arena_wall = make_wall(Vector2(0, 0), Vector2(40, 40))
	await physics()


func _pause() -> void:
	factory.set_is_factory_processing_bullets(false)


func _resume() -> void:
	factory.set_is_factory_processing_bullets(true)


func test_overlap_started_while_paused_hits_once() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(2)
	_pause()
	v.teleport_bullet(0, Vector2(0, 0)) # into the wall while paused
	await physics(5)
	assert_eq(hits, 0, "nothing drains while paused")
	_resume()
	await physics(5)
	assert_eq(hits, 1, "exactly one hit after resume")
	assert_eq(v.get_bullet_collision_count(0), 1)


func test_overlap_started_and_ended_while_paused_is_cancelled() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(2)
	_pause()
	v.teleport_bullet(0, Vector2(0, 0))
	await physics(3)
	v.teleport_bullet(0, Vector2(-300, 0)) # left again during the pause
	await physics(3)
	_resume()
	await physics(5)
	assert_eq(hits, 0, "a pause-only overlap that ended is never reported")


func test_overlap_counted_before_the_pause_is_not_recounted() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(2)
	v.teleport_bullet(0, Vector2(0, 0))
	await physics(5)
	assert_eq(hits, 1, "hit before the pause")
	_pause()
	await physics(5)
	_resume()
	await physics(5)
	assert_eq(hits, 1, "the steady overlap is not counted again after resume")


func test_parked_records_never_reach_the_next_life() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data(1))
	await physics(2)
	_pause()
	v.teleport_bullet(0, Vector2(0, 0))
	await physics(3)
	v.clear_all_bullets() # the volley dies (pooled) while the record is parked
	await idle(2)
	var reused: BulletVolley2D = factory.spawn_volley(_data(1))
	_resume()
	await physics(5)
	assert_eq(hits, 0, "the dead life's parked overlap was not replayed into the new life")
	assert_true(reused.is_bullet_status_enabled(0), "the reused bullet is untouched")


## No hidden cap on parked overlaps: every bullet that starts touching a
## target during the pause registers on resume, however many there are.
func test_thousands_of_overlaps_started_while_paused_all_hit() -> void:
	const N := 5000 # past the old 4096 park cap
	var d := _data()
	var transforms: Array[Transform2D] = []
	for i in N:
		transforms.append(Transform2D(0.0, Vector2(-300, (i % 50) * 2.0)))
	d.transforms = transforms
	var v: BulletVolley2D = factory.spawn_volley(d)
	await physics(2)
	_pause()
	for i in N:
		v.teleport_bullet(i, Vector2(0, 0)) # all into the wall while paused
	await physics(4)
	assert_eq(hits, 0, "nothing drains while paused")
	_resume()
	await physics(4)
	assert_eq(hits, N, "every parked overlap hits once after the resume")


## One body, two shapes. A parked overlap is keyed per (bullet, target, kind),
## so a partial shape exit must not cancel it: the pair still overlapping
## replays exactly once on resume.
func _two_shape_wall(origin: Vector2) -> StaticBody2D:
	var wall := StaticBody2D.new()
	wall.position = origin
	wall.collision_layer = 4
	wall.collision_mask = 0
	for offset in [Vector2(-10, 0), Vector2(10, 0)]:
		var cs := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = Vector2(24, 24)
		cs.shape = box
		cs.position = offset
		wall.add_child(cs)
	add(wall)
	return wall


func test_a_partial_multishape_exit_keeps_the_parked_overlap() -> void:
	var wall := _two_shape_wall(Vector2(500, 0))
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(2)
	_pause()
	v.teleport_bullet(0, Vector2(500, 0)) # inside BOTH shapes
	await physics(5)
	wall.position = Vector2(520, 0) # the +10 shape leaves; the -10 one still overlaps
	await physics(5)
	_resume()
	await physics(8)
	assert_eq(hits, 1, "the overlap that still exists replays exactly once")
	assert_eq(v.get_bullet_collision_count(0), 1, "and counts it")


## The reverse: a shape pair counted BEFORE the pause ends during it while
## another shape of the same target, entered during the pause, still
## overlaps. That REMOVED belongs to a pair that was never parked: the
## parked one still replays once (the unpaused run counts both entries).
func test_an_exit_of_a_pair_counted_before_the_pause_keeps_the_parked_overlap() -> void:
	var wall := StaticBody2D.new()
	wall.position = Vector2(500, 0)
	wall.collision_layer = 4
	wall.collision_mask = 0
	for spec in [[Vector2(-20, 0), 80.0], [Vector2(30, 0), 60.0]]: # A spans -60..20, B 0..60
		var cs := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = Vector2(spec[1], 80)
		cs.shape = box
		cs.position = spec[0]
		wall.add_child(cs)
	add(wall)
	await physics(2)
	var v: BulletVolley2D = factory.spawn_volley(_data())
	v.teleport_bullet(0, Vector2(460, 0)) # inside A only
	for k in 10:
		await physics(1)
		if hits >= 1:
			break
	assert_eq(hits, 1, "A counted before the pause")
	_pause()
	v.teleport_bullet(0, Vector2(510, 0)) # enters B (still in A): parked
	await physics(3)
	v.teleport_bullet(0, Vector2(540, 0)) # leaves A (counted before), still in B
	await physics(3)
	_resume()
	await physics(8)
	assert_eq(hits, 2, "B's overlap replays once on resume")
	assert_eq(v.get_bullet_collision_count(0), 2, "and counts")


## The queue readout sees what the flush queued, one frame before the drain:
## the record names the bullet, the target, its kind (0 area / 1 body) and the
## queue-time collision epoch (0 is a valid epoch, so only the row matters).
func test_the_collision_queue_readout_exposes_the_queued_record() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(2)
	v.teleport_bullet(0, Vector2(0, 0)) # into the arena wall
	var queued: Dictionary = {}
	for i in 6:
		await physics(1)
		var q: Dictionary = v.debug_get_collision_queue()
		if int(q.get("size", 0)) > 0:
			queued = q
			break
	assert_eq(int(queued.get("size", 0)), 1, "one record queued before the drain")
	var rows: Array = queued.get("rows", [])
	assert_eq(rows.size(), 1, "one row")
	if rows.size() == 1:
		assert_eq(int(rows[0]["bullet"]), 0, "bullet index")
		assert_eq(int(rows[0]["target_id"]), arena_wall.get_instance_id(), "target id")
		assert_eq(int(rows[0]["type"]), 1, "a body (0 = area, 1 = body)")
		assert_gte(int(rows[0]["epoch"]), 0, "the queue-time epoch is readable")
	await physics(2)
	assert_eq(hits, 1, "the queued record drained into exactly one hit")
	assert_eq(int(v.debug_get_collision_queue().get("size", -1)), 0, "the queue is empty after the drain")


## A paused factory parks overlaps instead of queueing them; the readout shows
## the parked set (with its shape-pair count) and the replay empties it.
func test_the_paused_overlaps_readout_matches_the_parked_set() -> void:
	var v: BulletVolley2D = factory.spawn_volley(_data())
	await physics(2)
	_pause()
	v.teleport_bullet(0, Vector2(0, 0))
	await physics(3)
	var rows: Array = v.debug_get_paused_overlaps()
	assert_eq(rows.size(), 1, "one parked overlap")
	if rows.size() == 1:
		assert_eq(int(rows[0]["bullet"]), 0, "bullet index")
		assert_eq(int(rows[0]["target_id"]), arena_wall.get_instance_id(), "target id")
		assert_eq(int(rows[0]["type"]), 1, "a body")
		assert_eq(int(rows[0]["pairs"]), 1, "one shape pair")
	assert_eq(int(v.debug_get_collision_queue().get("size", -1)), 0, "a parked overlap is not queued")
	_resume()
	await physics(3)
	assert_eq(v.debug_get_paused_overlaps().size(), 0, "the replay empties the parked set")
	assert_eq(hits, 1, "and reports the overlap once")


## A pause requested by a handler mid-drain parks the records not drained
## yet: they are hits that already happened. The bullet leaving during the
## pause (a REMOVED) must not cancel one (it did: a real hit was lost), and
## its replay keeps the target motion snapshot taken when it was queued.
func test_a_record_parked_mid_drain_survives_its_bullet_leaving() -> void:
	var d := _data()
	d.transforms = [Transform2D(0.0, Vector2(-300, 0)), Transform2D(0.0, Vector2(-300, 40))]
	var v: BulletVolley2D = factory.spawn_volley(d)
	await physics(2)
	var paused_once := [false]
	factory.body_entered.connect(func(_b, _vol, _i) -> void:
		if not paused_once[0]:
			paused_once[0] = true
			_pause())
	v.teleport_bullet(0, Vector2(0, 0))
	v.teleport_bullet(1, Vector2(0, 5))
	await physics(3)
	assert_eq(hits, 1, "the first record drained, then the handler paused")
	var rows: Array = v.debug_get_paused_overlaps()
	assert_eq(rows.size(), 1, "the other record waits")
	var parked: int = int(rows[0]["bullet"]) if rows.size() == 1 else -1
	v.teleport_bullet(parked, Vector2(-300, 300)) # it leaves during the pause
	await physics(3)
	assert_eq(v.debug_get_paused_overlaps().size(), 1, "the REMOVED never cancels a parked record")
	_resume()
	await physics(3)
	assert_eq(hits, 2, "both real hits reported")
	assert_eq([v.get_bullet_collision_count(0), v.get_bullet_collision_count(1)], [1, 1], "each counted once")


## Shape mode: a record parked mid-drain (a hit that already happened) and
## shape pairs that start during the pause under the same (bullet, target,
## kind) are different hits: each replays (the unpaused run counts them all).
func test_shape_mode_replays_a_parked_record_and_new_pairs_separately() -> void:
	var wall := StaticBody2D.new()
	wall.position = Vector2(600, 0)
	wall.collision_layer = 4
	wall.collision_mask = 0
	for spec in [Vector2(-20, 0), Vector2(20, 0)]: # both boxes contain the wall's origin
		var cs := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = Vector2(80, 80)
		cs.shape = box
		cs.position = spec
		wall.add_child(cs)
	add(wall)
	await physics(2)
	var d := _data()
	d.transforms = [Transform2D(0.0, Vector2(600, 0))] # inside both shapes
	d.set_collision_mask_from_array([3])
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_is_auto_pooling_enabled(false)
	v.set_collision_dedup_by_object(false)
	factory.body_entered.connect(func(_t, vol, _i) -> void:
		if vol == v and hits == 1:
			_pause() # the second shape's record parks mid-drain
	)
	for k in 10:
		await physics(1)
		if hits >= 1:
			break
	assert_eq(hits, 1, "the first record hit, then the pause")
	v.teleport_bullet(0, Vector2(1000, 0)) # out of both shapes
	await physics(3)
	v.teleport_bullet(0, Vector2(600, 0)) # back in: two new shape pairs
	await physics(3)
	_resume()
	await physics(8)
	assert_eq(hits, 4, "1 before the pause + the parked record + 2 new pairs")


## A record parked mid-drain belongs to its bullet's life: when the bullet is
## disabled and woken during the pause, the old record is dropped, while the
## pairs the woken life starts are new hits that replay (they were merged
## into the stale entry and dropped with it).
func test_a_woken_bullets_new_pairs_replay_past_a_stale_parked_record() -> void:
	var wall := _two_shape_wall(Vector2(600, 0))
	await physics(2)
	var d := _data()
	d.transforms = [Transform2D(0.0, Vector2(600, 0))] # inside both shapes
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_is_auto_pooling_enabled(false)
	v.set_collision_dedup_by_object(false)
	factory.body_entered.connect(func(_t, vol, _i) -> void:
		if vol == v and hits == 1:
			_pause() # the second shape's record parks mid-drain
	)
	for k in 10:
		await physics(1)
		if hits >= 1:
			break
	assert_eq(hits, 1, "the first record hit, then the pause")
	assert_eq(v.debug_get_paused_overlaps().size(), 1, "the other record waits")
	v.disable_bullet(0)
	await physics(2)
	v.enable_bullet(0) # a new life inside both shapes: Godot reports two new pairs
	await physics(3)
	_resume()
	await physics(8)
	assert_eq(hits, 3, "1 before the pause + the 2 pairs of the woken life (the old record is dropped)")
	assert_eq(v.get_bullet_collision_count(0), 3, "a freeze keeps the count: 1 + the 2 new pairs")
	assert_not_null(wall)


## Object mode, two targets: the target whose record parked mid-drain still
## reports the woken life's overlap.
func test_object_mode_a_woken_bullet_hits_every_target_it_sits_in() -> void:
	var holders: Array = []
	for tx in [-30.0, 30.0]:
		var t := make_wall(Vector2(600 + tx, 0), Vector2(80, 80))
		holders.append(t)
	await physics(2)
	var d := _data()
	d.transforms = [Transform2D(0.0, Vector2(600, 0))] # inside both walls
	_pause()
	var v: BulletVolley2D = factory.spawn_volley(d)
	v.set_is_auto_pooling_enabled(false)
	await physics(4)
	assert_eq(v.debug_get_paused_overlaps().size(), 2, "both overlaps parked")
	var paused_once := [false]
	factory.body_entered.connect(func(_t, vol, _i) -> void:
		if vol == v and not paused_once[0]:
			paused_once[0] = true
			_pause() # the other target's replayed record parks mid-drain
	)
	_resume()
	for k in 8:
		await physics(1)
		if hits >= 1:
			break
	assert_eq(hits, 1, "one target replayed, then the pause")
	v.disable_bullet(0)
	await physics(2)
	v.enable_bullet(0)
	await physics(3)
	_resume()
	await physics(8)
	assert_eq(hits, 3, "1 before + both targets of the woken life")
	assert_eq(holders.size(), 2)


## A handler that pauses the factory AND takes bullets out (clears the
## volley, which pools it, or clears one bullet) leaves nothing to replay for
## them: only records of bullets still alive in the same life are parked. A
## pooled volley never holds parked records (debug_assert_no_dangling).
func test_a_pausing_handler_that_takes_bullets_out_parks_nothing_for_them(p: Array = use_parameters([["clear_volley", 0], ["clear_volley", 1], ["clear_bullet", 0]])) -> void:
	var how: String = p[0]
	var d := _data()
	d.transforms = [Transform2D(0.0, Vector2(-300, 0)), Transform2D(0.0, Vector2(-300, 40)), Transform2D(0.0, Vector2(-300, 80))]
	var v: BulletVolley2D = factory.spawn_volley(d)
	await physics(2)
	var done := [false]
	factory.body_entered.connect(func(_b, vol, i) -> void:
		if done[0]:
			return
		done[0] = true
		if how == "clear_volley":
			if p[1] == 0:
				_pause()
				vol.clear_all_bullets()
			else:
				vol.clear_all_bullets()
				_pause()
		else:
			_pause()
			for k in vol.get_amount_bullets(): # every bullet but the one hit
				if k != i:
					vol.clear_bullet(k))
	for k in 3:
		v.teleport_bullet(k, Vector2(0, 5 * k))
	await physics(3)
	assert_eq(hits, 1, "the first record drained, then the handler paused")
	if how == "clear_volley":
		assert_true(v.is_pooled(), "the cleared volley is pooled")
	assert_eq(v.debug_get_paused_overlaps().size(), 0, "no record waits for a bullet that left")
	var books: Dictionary = factory.debug_assert_no_dangling()
	assert_true(books["ok"], str(books["error"]))
	_resume()
	await physics(3)
	assert_eq(hits, 1, "nothing replays for bullets that left")
