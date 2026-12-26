extends BlastTest
## Seeded formation chaos: several formations and spawners, real physics with
## targets that spend bullets, and random joins, launches, recalls, freezes,
## wakes, clears, layout and slot edits, moves, time scales, frees and resets.
## After every step an oracle that knows nothing of the implementation reads
## the public API: no two bullets in one slot, every seated bullet on its slot,
## counts that add up, nothing broken. FORMATION_SEEDS=<n> soaks (from
## FORMATION_FROM).

const LAYOUTS := 6

var rng := RandomNumberGenerator.new()
var formations: Array = []
var spawners: Array = []
var announced := {"seated": 0, "returned": 0, "launched": 0, "filled": 0, "emptied": 0}


func _pick(list: Array) -> Variant:
	var live := list.filter(func(o: Variant) -> bool: return is_instance_valid(o) and not o.is_queued_for_deletion())
	return null if live.is_empty() else live[rng.randi_range(0, live.size() - 1)]


func _volley() -> BulletVolley2D:
	var volleys: Array = factory.get_active_volleys()
	return null if volleys.is_empty() else volleys[rng.randi_range(0, volleys.size() - 1)]


func _new_formation() -> void:
	var f := make_formation(rng.randi_range(1, 14), Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)))
	f.layout = rng.randi_range(0, LAYOUTS - 1) as BulletFormation2D.Layout
	f.custom_slots = PackedVector2Array(range(rng.randi_range(0, 9)).map(func(i: int) -> Vector2: return Vector2(i * 17, -i * 9)))
	_edit(f)
	formations.append(f)
	f.bullet_seated.connect(func(_v: BulletVolley2D, _i: int, _slot: int, returned: bool) -> void: announced["returned" if returned else "seated"] += 1)
	f.bullet_launched.connect(func(_v: BulletVolley2D, _i: int, _slot: int) -> void: announced.launched += 1)
	f.formation_filled.connect(func() -> void: announced.filled += 1)
	f.formation_emptied.connect(func() -> void: announced.emptied += 1)
	var sp := make_spawner(H.make_volley_data(1, rng.randf_range(0, 400), rng.randf_range(0.5, 6.0)), BulletSpawner2D.PATTERN_FROM_HELPER_RING, rng.randi_range(1, 6))
	sp.formation_path = sp.get_path_to(f)
	sp.formation_fill_only = rng.randf() < 0.7
	sp.homing_enabled = rng.randf() < 0.3
	sp.homing_node_group = &"foes"
	handle_events(sp)
	spawners.append(sp)


func _edit(f: BulletFormation2D) -> void:
	match rng.randi_range(0, 15):
		0: f.slot_count = rng.randi_range(1, 14)
		1: f.layout = rng.randi_range(0, LAYOUTS - 1) as BulletFormation2D.Layout
		2: f.close_ranks = not f.close_ranks
		3: f.when_full = rng.randi_range(0, 1) as BulletFormation2D.WhenFull
		4: f.slot_choice = rng.randi_range(0, 1) as BulletFormation2D.SlotChoice
		5: f.orbit_speed_degrees = rng.randf_range(-400, 400)
		6: f.launch_aim = rng.randi_range(0, 4) as BulletFormation2D.LaunchAim
		7: f.launch_order = rng.randi_range(0, 2) as BulletFormation2D.LaunchOrder
		8: f.launch_interval_sec = rng.randf_range(0, 0.1)
		9: f.auto_launch = rng.randi_range(0, 2) as BulletFormation2D.AutoLaunch
		10: f.return_after_sec = rng.randf_range(0, 1)
		11: f.max_returns = rng.randi_range(0, 2)
		12: f.reserve_slots = not f.reserve_slots
		13: f.return_on_hit = not f.return_on_hit
		14: f.pulse_amount = rng.randf()
		15: f.facing = rng.randi_range(0, 4) as BulletFormation2D.Facing
	f.launch_target_group = &"foes"


func _operate() -> void:
	var f: BulletFormation2D = _pick(formations)
	var v := _volley()
	match rng.randi_range(0, 19):
		0, 1, 2, 3:
			var sp: BulletSpawner2D = _pick(spawners)
			if sp != null:
				sp.shoot_once()
		4, 5:
			if f != null:
				_edit(f)
		6:
			if f != null:
				f.launch(rng.randi_range(0, 4), [null, Vector2(100, 100), _pick(get_tree().get_nodes_in_group(&"foes"))][rng.randi_range(0, 2)])
		7:
			if f != null:
				f.recall()
		8:
			if f != null and v != null:
				f.join(v)
		9:
			if v != null and v.get_amount_bullets() > 0:
				v.disable_bullet(rng.randi_range(0, v.get_amount_bullets() - 1))
		10:
			if v != null:
				for i in v.get_amount_bullets():
					if v.get_active_bullet_count() > 0:
						v.enable_bullet(i)
		11:
			if v != null:
				v.leave_formation(rng.randi_range(-1, v.get_amount_bullets() - 1))
		12:
			if v != null:
				v.clear_all_bullets()
		13:
			if v != null:
				v.set_time_scale(rng.randf_range(0, 2))
		14:
			if f != null:
				f.position += Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))
				f.rotation = rng.randf_range(-3, 3)
		15:
			if f != null and rng.randf() < 0.3:
				for sp: Variant in spawners:
					if is_instance_valid(sp) and sp.get_formation() == f:
						sp.formation_path = ^"" # a path to nobody warns
				f.free()
		16:
			if formations.filter(is_instance_valid).size() < 5:
				_new_formation()
		17:
			if v != null and rng.randf() < 0.3:
				v.free()
		18:
			if v != null:
				v.bullet_turn(0, 1.0)
				v.teleport_shift_all_bullets(Vector2(30, -20))
		19:
			if rng.randf() < 0.1:
				factory.reset()


func _check(step: String) -> void:
	var problems := []
	var owners := {}
	var members := {}
	var seats := {}
	for v: BulletVolley2D in factory.get_active_volleys():
		problems.append_array(broken_bullets(v, false))
		var f := v.get_formation()
		for i: int in v.get_active_bullet_indexes():
			var slot := v.bullet_get_formation_slot(i)
			var phase := v.bullet_get_formation_phase(i)
			if phase == BulletFormation2D.PHASE_NONE:
				if slot != -1:
					problems.append("a slot without a membership")
				continue
			if f == null:
				problems.append("a member of no formation")
				continue
			members[f] = members.get(f, 0) + 1
			if slot >= 0:
				var key := [f, slot]
				if owners.has(key):
					problems.append("slot %d has two bullets" % slot)
				owners[key] = true
			if phase == BulletFormation2D.PHASE_SEATED:
				seats[f] = seats.get(f, 0) + 1
	for f: Variant in formations:
		if not is_instance_valid(f):
			continue
		if f.get_member_count() != members.get(f, 0):
			problems.append("%d members, the bullets say %d" % [f.get_member_count(), members.get(f, 0)])
		if f.get_seated_count() != seats.get(f, 0):
			problems.append("%d seated, the bullets say %d" % [f.get_seated_count(), seats.get(f, 0)])
		var taken := owners.keys().filter(func(k: Array) -> bool: return k[0] == f).size()
		if f.get_free_slot_count() != f.get_capacity() - taken:
			problems.append("%d free slots of %d with %d taken" % [f.get_free_slot_count(), f.get_capacity(), taken])
	assert_eq(problems, [], step)


## Seated bullets stand on their slots right after a step in which nothing
## else touched them.
func _check_places(step: String) -> void:
	for v: BulletVolley2D in factory.get_active_volleys():
		var f := v.get_formation()
		if f == null or f.close_ranks:
			continue # closing ranks slides on at travel_speed
		var spots := f.get_slot_positions()
		for i: int in v.get_active_bullet_indexes():
			if v.bullet_get_formation_phase(i) == BulletFormation2D.PHASE_SEATED:
				var off := v.get_bullet_transform(i).origin.distance_to(spots[v.bullet_get_formation_slot(i)])
				if off > 0.05:
					assert_lt(off, 0.05, "%s: a seated bullet left its slot" % step)
					return


func test_seeded_chaos_keeps_every_book() -> void:
	var count := maxi(int(OS.get_environment("FORMATION_SEEDS")), 6)
	var from := int(OS.get_environment("FORMATION_FROM"))
	handle_events(factory)
	for s in range(from, from + count):
		rng.seed = s
		seed(s)
		formations = []
		spawners = []
		var foes: Array = range(4).map(func(k: int) -> Area2D:
			var foe := make_area(Vector2(-200 + k * 130, 150 - k * 90), Vector2(30, 30), 8)
			foe.add_to_group(&"foes")
			return foe)
		_new_formation()
		_new_formation()
		await idle(2)
		for n in 250:
			_operate()
			_check("seed %d step %d: the call" % [s, n])
			for foe: Area2D in foes:
				foe.position = Vector2(sin(n * 0.05 + foe.get_index()) * 250.0, cos(n * 0.03 + foe.get_index()) * 250.0)
			await idle(1)
			_check("seed %d step %d: the tick" % [s, n])
			if is_failing():
				return
		for f: Variant in formations:
			if is_instance_valid(f):
				f.auto_launch = BulletFormation2D.AUTO_LAUNCH_OFF
				f.recall()
		for v: BulletVolley2D in factory.get_active_volleys():
			v.set_time_scale(1.0)
		await idle(400)
		_check_places("seed %d" % s)
		for node: Variant in formations + spawners + foes:
			if is_instance_valid(node):
				node.free()
		factory.reset()
		await idle(1)
	for what: String in announced:
		assert_gt(int(announced[what]), count, "the chaos really happened: %s" % what)
