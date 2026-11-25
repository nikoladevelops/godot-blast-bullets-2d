extends BlastTest
## The spawner's Splitting group: split_enabled + split_data sit between
## Flocking and Graze, split_data hides while off, setup warnings name an
## empty chain or stage; fired volleys are armed before volley_fired;
## children copy the spawner's spawn data, stay owned by the spawner (their
## bullet_split / hits on the spawner, never the factory, counted as its
## volleys) and keep what the stage keeps (custom data, hit count, graze,
## sound, flock, homing re-aimed by the spawner); turning splitting off
## stops it for bullets in flight (on again resumes it) and bullets fired
## while off never split; orphan policies apply to children; the explain
## readout has a Splitting line; a saved scene keeps every setting.

const DT := 1.0 / 60.0
const SCENE_PATH := "user://split_spawner_round_trip.tscn"

var spawner_splits: Array = []
var factory_splits: Array = []


func before_each() -> void:
	await super()
	spawner_splits.clear()
	factory_splits.clear()
	factory.bullet_split.connect(func(pos, cause, children, depth): factory_splits.append([pos, cause, children, depth]))


func _chain(count := 2, lifetime_split := true) -> BulletSplitData2D:
	var s := BulletSplitStage2D.new()
	s.count = count
	s.split_on_lifetime_over = lifetime_split
	var d := BulletSplitData2D.new()
	d.stages = [s]
	return d


## A spawner of `amount` still bullets that expire after one tick, splitting by `chain`.
func _split_spawner(chain: BulletSplitData2D, amount := 2, lifetime := DT * 0.5) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(amount, 0.0, lifetime), BulletSpawner2D.PATTERN_FROM_HELPER_RING, amount)
	sp.split_enabled = true
	sp.split_data = chain
	sp.bullet_split.connect(func(pos, cause, children, depth): spawner_splits.append([pos, cause, children, depth]))
	return sp


func _fire(sp: BulletSpawner2D) -> BulletVolley2D:
	var got: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: got.append(v), CONNECT_ONE_SHOT)
	assert_true(sp.shoot_once(), "fires")
	return got[0] if got.size() > 0 else null


func _has(lines: PackedStringArray, fragment: String) -> bool:
	for line in lines:
		if fragment in line:
			return true
	return false


func test_the_splitting_group_sits_after_flocking_and_gates_its_chain() -> void:
	var sp := make_spawner()
	assert_false(sp.split_enabled, "off by default")
	assert_null(sp.split_data, "no chain by default")
	var group := ""
	var found := {}
	for p in sp.get_property_list():
		var node_name := str(p["name"])
		if int(p["usage"]) & PROPERTY_USAGE_GROUP:
			group = node_name
		elif node_name in ["split_enabled", "split_data"]:
			found[node_name] = [group, str(p["hint_string"])]
	assert_eq(found.get("split_enabled", [""])[0], "Splitting", "split_enabled in Splitting")
	assert_eq(found.get("split_data", ["", ""]), ["Splitting", "BulletSplitData2D"], "split_data takes a BulletSplitData2D")
	assert_false(is_editor_visible(sp, &"split_data"), "hidden while off")
	sp.split_enabled = true
	assert_true(is_editor_visible(sp, &"split_data"), "shown while on")


func test_setup_warnings_name_an_empty_chain_or_stage() -> void:
	var sp := make_spawner()
	assert_false(_has(sp.get_setup_warnings(), "split"), "off: nothing to say")
	sp.split_enabled = true
	assert_true(_has(sp.get_setup_warnings(), "split_enabled is on but split_data is empty: nothing splits. Assign a BulletSplitData2D."), "no chain")
	sp.split_data = BulletSplitData2D.new()
	assert_true(_has(sp.get_setup_warnings(), "split_data has no stages: nothing splits. Add a BulletSplitStage2D per generation."), "no stages")
	sp.split_data.stages = [BulletSplitStage2D.new(), null]
	assert_true(_has(sp.get_setup_warnings(), "split_data.stages[1] is empty: generation 1 and every later one never split."), "an empty entry")
	sp.split_data.stages = [BulletSplitStage2D.new()]
	assert_false(_has(sp.get_setup_warnings(), "split"), "a full chain: no warning")


func test_fired_volleys_are_armed_before_volley_fired() -> void:
	var chain := _chain()
	var sp := _split_spawner(chain)
	var seen: Array = []
	sp.volley_fired.connect(func(v: BulletVolley2D, _n: int) -> void: seen.append([v.split_get_data(), v.split_get_depth()]))
	sp.shoot_once()
	assert_eq(seen, [[chain, 0]], "the handler sees the armed chain, generation 0")


func test_children_belong_to_the_spawner_and_signal_only_there() -> void:
	var sp := _split_spawner(_chain(3))
	var v := _fire(sp)
	step_factory(1)
	assert_eq(spawner_splits.size(), 2, "both bullets split, reported on the spawner")
	assert_eq(factory_splits.size(), 0, "never on the factory")
	var children: BulletVolley2D = spawner_splits[0][2]
	assert_eq(int(children.debug_get_volley_info()["owner_spawner_id"]), sp.get_instance_id(), "owned by the spawner")
	assert_eq(children.get_amount_bullets(), 3, "count")
	assert_ne(children, v, "a new volley")
	assert_eq(sp.get_active_live_bullet_count(), 6, "the six children count as the spawner's live bullets")


func test_off_stops_splits_in_flight_and_old_shots_never_arm() -> void:
	var sp := _split_spawner(_chain(), 2, 0.1)
	_fire(sp)
	sp.split_enabled = false
	step_factory(10)
	assert_eq(spawner_splits.size(), 0, "off: bullets in flight expire without splitting")
	sp.split_enabled = true
	_fire(sp)
	step_factory(10)
	assert_eq(spawner_splits.size(), 2, "on: the next shot splits")
	spawner_splits.clear()
	sp.split_enabled = false
	var plain := _fire(sp)
	sp.split_enabled = true
	assert_null(plain.split_get_data(), "fired while off: never armed")
	step_factory(10)
	assert_eq(spawner_splits.size(), 0, "and never splits")


func test_children_copy_the_spawn_data_and_keep_what_the_stage_keeps() -> void:
	var chain := _chain(2)
	var stage: BulletSplitStage2D = chain.stages[0]
	stage.keep_collision_count = true
	var data := H.make_volley_data(1, 0.0, DT * 0.5)
	data.bullet_max_collision_count = 5
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 1)
	sp.split_enabled = true
	sp.split_data = chain
	sp.bullet_split.connect(func(pos, cause, children, depth): spawner_splits.append([pos, cause, children, depth]))
	sp.graze_enabled = true
	sp.graze_zones = [H.make_graze_zone([30.0])]
	sp.graze_node_group = &"graze_targets"
	sp.sound_enabled = true
	sp.sound_effects = [H.make_sound(BulletSoundData2D.SOUND_ON_HIT)]
	var flock := H.make_flock(1.0)
	sp.flock_enabled = true
	sp.flock = flock
	var v := _fire(sp)
	assert_eq(v.sound_get_effects().size(), 1, "the parent carries the sound")
	var tag := Resource.new()
	v.bullet_set_custom_data(0, tag)
	v.set_bullet_collision_count(0, 2)
	step_factory(1)
	assert_eq(spawner_splits.size(), 1, "split")
	var c: BulletVolley2D = spawner_splits[0][2]
	assert_eq(c.get_bullet_max_collision_count(), 5, "the spawn data's settings")
	assert_eq([c.bullet_get_custom_data(0), c.bullet_get_custom_data(1)], [tag, tag], "custom data kept")
	assert_eq([c.get_bullet_collision_count(0), c.get_bullet_collision_count(1)], [2, 2], "hit count kept (keep_collision_count)")
	assert_true(bool(c.debug_get_graze_info()["armed"]), "graze kept")
	assert_eq(c.sound_get_effects().size(), 1, "sound kept")
	assert_eq(c.flock_get(), flock, "flock kept")
	# Nothing kept.
	spawner_splits.clear()
	for prop in ["keep_custom_data", "keep_collision_count", "keep_graze", "keep_sound", "keep_flock"]:
		stage.set(prop, false)
		assert_eq(stage.get(prop), false, prop + " off")
	var w := _fire(sp)
	w.bullet_set_custom_data(0, tag)
	w.set_bullet_collision_count(0, 2)
	step_factory(1)
	var d: BulletVolley2D = spawner_splits[0][2]
	assert_ne(d.bullet_get_custom_data(0), tag, "custom data dropped")
	assert_eq(d.get_bullet_collision_count(0), 0, "fresh hit count")
	assert_false(bool(d.debug_get_graze_info()["armed"]), "no graze")
	assert_eq(d.sound_get_effects().size(), 0, "no sound")
	assert_null(d.flock_get(), "no flock")


## Every Array and Packed* property of a spawn data Resource, as text.
func _array_fingerprint(data: Resource) -> Dictionary:
	var out := {}
	for prop in data.get_property_list():
		var t: int = prop["type"]
		if t == TYPE_ARRAY or (t >= TYPE_PACKED_BYTE_ARRAY and t <= TYPE_PACKED_VECTOR4_ARRAY):
			out[prop["name"]] = var_to_str(data.get(prop["name"]))
	return out


## The split children spawn from a copy of the parent's data without its
## per-bullet arrays. Resource.duplicate(false) SHARES Array properties
## (probed: is_same(a.arr, copy.arr)), so emptying the copy's arrays in place
## emptied the game's own spawn data: after the first split every later shot
## of that data flew at speed 0. The data is the game's: nothing touches it.
func test_a_split_never_changes_the_spawn_data_it_copies() -> void:
	var d := H.make_volley_data(2, 120.0, DT * 0.5)
	d.all_bullet_rotation_data = [H.make_rotation(0.0), H.make_rotation(0.0)]
	d.all_bullet_gravity = [Vector2(0, 1), Vector2(0, 2)]
	d.all_bullet_life_times = PackedFloat64Array([DT * 0.5, DT * 0.5])
	d.bullets_current_collision_count = [0, 0]
	d.all_bullets_custom_data = [Resource.new(), Resource.new()]
	d.use_bullet_colors = true
	d.bullet_colors = PackedColorArray([Color.RED, Color.BLUE])
	var before := _array_fingerprint(d)
	var sp := make_spawner(d, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
	sp.split_enabled = true
	sp.split_data = _chain(3)
	handle_events(sp)
	await idle(1)
	assert_not_null(_fire(sp), "fires")
	for i in 10:
		await idle(1)
		if not factory_splits.is_empty() or factory.debug_get_split_stats()["children_total"] > 0:
			break
	assert_gt(int(factory.debug_get_split_stats()["children_total"]), 0, "the bullets split")
	var after := _array_fingerprint(d)
	var changed: Array[String] = []
	for k in before:
		if before[k] != after[k]:
			changed.append("%s: %s -> %s" % [k, before[k], after[k]])
	assert_eq(changed.size(), 0, "the split changed the spawn data: " + "; ".join(changed))
	# And the next shot still flies at the data's speed.
	var v := _fire(sp)
	assert_not_null(v, "fires again")
	if v != null:
		assert_almost_eq(v.get_bullet_velocity(0).length(), 120.0, 0.01, "the next shot keeps its speed")

## Five enemies, each with its own spawn data (a game duplicates it per
## enemy), split once and are freed. The child templates the factory cached
## for that data kept every freed enemy's SpriteFrames alive (up to 64).
func _split_and_free_enemies(n: int) -> Array:
	var chain := _chain(2)
	var frames: Array = []
	for k in n:
		var d := H.make_volley_data(2, 100.0, DT * 0.5)
		frames.append(weakref(d.sprite_frames))
		var sp := make_spawner(d, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 2)
		sp.split_data = chain
		sp.split_enabled = true
		handle_events(sp)
		await idle(1)
		assert_not_null(_fire(sp), "enemy %d fires" % k)
		await idle(4)
		sp.free()
		await idle(1)
	return frames


func _alive(refs: Array) -> int:
	return refs.filter(func(w: WeakRef) -> bool: return w.get_ref() != null).size()


func test_the_template_of_freed_spawn_data_goes_with_the_next_split() -> void:
	var frames: Array = await _split_and_free_enemies(5)
	assert_gt(int(factory.debug_get_split_stats()["children_total"]), 0, "they split")
	# One more enemy splits: its template is made, the dead ones go.
	var last: Array = await _split_and_free_enemies(1)
	assert_lte(int(factory.debug_get_split_stats()["templates"]), 1, "only the newest template can remain")
	assert_eq(_alive(frames), 0, "no freed enemy's SpriteFrames stays alive")
	assert_eq(last.size(), 1, "the last enemy ran")


func test_the_template_of_freed_spawn_data_goes_without_another_split() -> void:
	var frames: Array = await _split_and_free_enemies(3)
	await idle(520) # the factory looks every 512 sweeps
	assert_eq(int(factory.debug_get_split_stats()["templates"]), 0, "no template of freed data remains")
	assert_eq(_alive(frames), 0, "no freed enemy's SpriteFrames stays alive")

func test_keep_homing_lets_the_spawner_aim_the_children() -> void:
	var target := Node2D.new()
	target.position = Vector2(300, 0)
	add(target)
	target.add_to_group(&"split_targets")
	var sp := _split_spawner(_chain(2), 1)
	sp.set_homing_enabled(true)
	sp.homing_node_group = &"split_targets"
	_fire(sp)
	step_factory(1)
	var c: BulletVolley2D = spawner_splits[0][2]
	assert_eq(c.shared_homing_deque_get_current_homing_target(), target, "children chase the spawner's target")
	(sp.split_data.stages[0] as BulletSplitStage2D).keep_homing = false
	spawner_splits.clear()
	_fire(sp)
	step_factory(1)
	assert_null((spawner_splits[0][2] as BulletVolley2D).shared_homing_deque_get_current_homing_target(), "keep_homing off: no target")


## Spawning a child runs user code (SceneTree.node_added for a fresh volley,
## attachment callbacks): a handler there may detach the child or hand it to
## another spawner. The old owner then never aims or tracks it (it used to,
## with an internal "not owned by this spawner" error per child).
func test_a_child_detached_while_spawning_is_not_aimed_by_the_old_owner() -> void:
	var target := Node2D.new()
	target.position = Vector2(300, 0)
	add(target)
	target.add_to_group(&"split_targets")
	var sp := _split_spawner(_chain(2), 1)
	sp.set_homing_enabled(true)
	sp.homing_node_group = &"split_targets"
	_fire(sp)
	factory.free_bullets_pool() # the children are fresh volleys: node_added runs
	var detached: Array = []
	var on_added := func(n: Node) -> void:
		if n is BulletVolley2D and (n as BulletVolley2D).get_owner_spawner() == sp:
			(n as BulletVolley2D).detach_from_spawner()
			detached.append(n)
	get_tree().node_added.connect(on_added)
	step_factory(1)
	get_tree().node_added.disconnect(on_added)
	expect_no_errors()
	assert_eq(detached.size(), 1, "the child volley was detached while it spawned")
	if detached.size() == 1:
		var c: BulletVolley2D = detached[0]
		assert_null(c.get_owner_spawner(), "it stays detached")

## The shot's own spawn runs user code (SceneTree.node_added for a fresh
## volley, attachment callbacks): a handler there may clear the new volley,
## which pools it. The factory hands the shot no volley (volley_skipped
## "factory_refused", no error): nothing is armed on a pooled volley.
func test_a_volley_cleared_while_spawning_is_not_armed() -> void:
	var sp := _split_spawner(_chain(2), 2)
	var zone := GrazeZone2D.new()
	sp.graze_zones = [zone]
	sp.graze_node_group = &"nobody"
	sp.flock_enabled = true
	watch_signals(sp)
	factory.free_bullets_pool() # a fresh volley: node_added runs
	var cleared: Array = []
	var on_added := func(n: Node) -> void:
		if n is BulletVolley2D and cleared.is_empty():
			cleared.append(n)
			(n as BulletVolley2D).clear_all_bullets()
	get_tree().node_added.connect(on_added)
	sp.shoot_once()
	get_tree().node_added.disconnect(on_added)
	assert_eq(cleared.size(), 1, "the handler cleared the new volley")
	if cleared.size() == 1:
		assert_true((cleared[0] as BulletVolley2D).is_pooled(), "the cleared volley is pooled")
	assert_signal_emit_count(sp, "volley_fired", 0, "the shot is dropped")
	assert_signal_emitted_with_parameters(sp, "volley_skipped", [&"factory_refused"])
	expect_no_errors()
	var books: Dictionary = factory.debug_assert_no_dangling()
	assert_true(books["ok"], str(books["error"]))

func test_orphan_policies_reach_the_children() -> void:
	# Hand To Factory: children of an orphan are factory volleys, reported on the factory.
	var sp := _split_spawner(_chain(2), 1, 0.05)
	sp.orphaned_volleys = BulletSpawner2D.ORPHANED_VOLLEYS_HAND_TO_FACTORY
	_fire(sp)
	sp.free()
	step_factory(5)
	assert_eq(factory_splits.size(), 1, "the orphan split, reported on the factory")
	assert_eq(int((factory_splits[0][2] as BulletVolley2D).debug_get_volley_info()["owner_spawner_id"]), 0, "factory-owned children")
	# Keep Flying: the orphan splits silently (its spawner is gone), children keep flying.
	factory_splits.clear()
	var keep := _split_spawner(_chain(2), 1, 0.05)
	keep.orphaned_volleys = BulletSpawner2D.ORPHANED_VOLLEYS_KEEP_FLYING
	_fire(keep)
	keep.free()
	step_factory(5)
	assert_eq(factory_splits.size(), 0, "silent, like an orphan's hits")
	assert_eq(factory.get_active_bullet_count(), 2, "but the two children fly")


func test_explain_has_a_splitting_line() -> void:
	var sp := make_spawner()
	assert_true(_has(sp.debug_explain_features(), "Splitting: off."), "off")
	sp.split_enabled = true
	assert_true(_has(sp.debug_explain_features(), "Splitting: on, no stages: nothing splits."), "empty")
	sp.split_data = _chain(4)
	assert_true(_has(sp.debug_explain_features(), "Splitting: on, 1 generation(s) split. A fired bullet bursts into 4 when it is killed by a hit, expires."), "the first stage in words")


func test_a_saved_scene_keeps_the_splitting_settings() -> void:
	var sp := make_spawner()
	sp.split_enabled = true
	var chain := _chain(5)
	chain.repeat_last_stage = true
	chain.max_depth = 3
	sp.split_data = chain
	var holder := Node2D.new()
	add(holder)
	sp.reparent(holder)
	sp.owner = holder
	var scene := PackedScene.new()
	assert_eq(scene.pack(holder), OK, "packed")
	assert_eq(ResourceSaver.save(scene, SCENE_PATH), OK, "saved")
	var loaded := ResourceLoader.load(SCENE_PATH, "", ResourceLoader.CACHE_MODE_IGNORE) as PackedScene
	DirAccess.remove_absolute(ProjectSettings.globalize_path(SCENE_PATH))
	var copy := loaded.instantiate()
	var back := copy.get_child(0) as BulletSpawner2D
	assert_not_null(back, "the spawner came back")
	assert_true(back.split_enabled, "switch")
	assert_eq([back.split_data.stages.size(), back.split_data.repeat_last_stage, back.split_data.max_depth], [1, true, 3], "chain")
	assert_eq((back.split_data.stages[0] as BulletSplitStage2D).count, 5, "stage")
	copy.free()


func test_setup_warning_names_an_exploding_chain() -> void:
	var sp := make_spawner()
	sp.split_enabled = true
	var chain := _chain(2)
	chain.repeat_last_stage = true
	chain.max_depth = 64
	sp.split_data = chain
	assert_true(_has(sp.get_setup_warnings(), "split_data can turn one fired bullet into more than 1000000000000 bullets over its generations"), "2^64 named, never capped")
	chain.max_depth = 4
	assert_false(_has(sp.get_setup_warnings(), "can turn one fired bullet"), "2 + 4 + 8 + 16 = 30: fine")
	(chain.stages[0] as BulletSplitStage2D).count = 400
	chain.max_depth = 2
	assert_true(_has(sp.get_setup_warnings(), "split_data can turn one fired bullet into 160400 bullets over its generations"), "400 + 400 x 400")


func test_surviving_parents_are_named_in_warnings_and_explain() -> void:
	var sp := make_spawner()
	sp.split_enabled = true
	var chain := _chain(3, false)
	var stage: BulletSplitStage2D = chain.stages[0]
	stage.split_on_hit = false
	stage.split_on_bounce = true
	stage.parent_survives = true
	sp.split_data = chain
	assert_true(_has(sp.debug_explain_features(), "A fired bullet bursts into 3 when it bounces. The bullet keeps flying after a split that does not kill it (at most 1 split(s) per bullet)."), "explain")
	assert_false(_has(sp.get_setup_warnings(), "has no max_splits_per_bullet"), "a limit: no warning")
	stage.max_splits_per_bullet = 0
	assert_true(_has(sp.get_setup_warnings(), "split_data.stages[0] keeps the parent and has no max_splits_per_bullet: a bullet splits again on every bounce, surviving hit, homing reach or graze."), "unlimited survivor named")
	stage.max_splits_per_bullet = 40000
	assert_true(_has(sp.get_setup_warnings(), "split_data can turn one fired bullet into 120000 bullets"), "the size estimate counts every split a survivor may make (3 x 40000)")


const ORPHAN_POLICIES := [
	BulletSpawner2D.ORPHANED_VOLLEYS_KEEP_FLYING,
	BulletSpawner2D.ORPHANED_VOLLEYS_HAND_TO_FACTORY,
	BulletSpawner2D.ORPHANED_VOLLEYS_CLEAR,
	BulletSpawner2D.ORPHANED_VOLLEYS_REMOVE,
]


## Two parents split into two long-lived children each (On Clear splits too:
## the orphan cleanup must never use it).
func _orphan_chain() -> BulletSplitData2D:
	var chain := _chain(2)
	chain.stages[0].split_on_clear = true
	chain.stages[0].child_data = H.make_volley_data(1, 0.0, 30.0)
	return chain


## Runs one orphan case; returns [factory splits, live bullets, On Split effects].
func _orphan_case(policy: int, timing: String) -> Array:
	factory_splits.clear()
	factory.debug_clear_effect_log()
	factory.debug_set_effect_log_enabled(true)
	var sp := _split_spawner(_orphan_chain(), 2, DT * 0.5 if timing != "before_capture" else 30.0)
	sp.spawn_data.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_ON_SPLIT)]
	sp.orphaned_volleys = (policy as BulletSpawner2D.OrphanedVolleys)
	if timing == "carry_over":
		factory.split_max_children_per_sweep = 2 # one parent's children per sweep
	var trap_split: BulletVolley2D = null
	if timing == "during_flush":
		# A factory volley ticked (and split) BEFORE the spawner's: its
		# bullet_split handler frees the spawner while the spawner's splits
		# still wait in the running flush.
		var trap_data := H.make_volley_data(1, 0.0, DT * 0.5)
		trap_split = factory.spawn_volley(trap_data)
		var trap_chain := _chain(1)
		trap_chain.stages[0].child_data = H.make_volley_data(1, 0.0, 30.0)
		trap_split.split_set_data(trap_chain, trap_data)
	var v := _fire(sp)
	match timing:
		"during_flush":
			var doomed := [sp]
			factory.bullet_split.connect(func(_p, _c, _ch, _d) -> void:
				if is_instance_valid(doomed[0]):
					doomed[0].free(), CONNECT_ONE_SHOT)
			step_factory(3)
		"before_capture":
			sp.free() # the parents are orphans before they ever split
			v.set_life_time_left(0.001) # the survivors (Keep / Hand) split now
			step_factory(3)
		"between":
			# A factory volley ticked after the spawner's: its expiry handler
			# frees the spawner after the parents' splits were recorded and
			# before the flush spawns them.
			var trap_data := H.make_volley_data(1, 0.0, DT * 0.5)
			trap_data.is_life_time_over_signal_enabled = true
			var trap := factory.spawn_volley(trap_data)
			var doomed := [sp]
			factory.life_time_over.connect(func(volley, _i) -> void:
				if volley == trap and is_instance_valid(doomed[0]):
					doomed[0].free(), CONNECT_ONE_SHOT)
			step_factory(3)
		"carry_over":
			step_factory(1) # the first parent's children spawn, the second waits
			sp.free()
			step_factory(3)
	factory.split_max_children_per_sweep = 0
	var effects := 0
	for e in factory.debug_get_effect_log():
		if int(e.get("trigger", -1)) == EffectLayerData2D.EFFECT_ON_SPLIT:
			effects += 1
	return [factory_splits.size(), factory.get_active_bullet_count(), effects]


## orphaned_volleys decides what a freed spawner's queued splits become, at
## every moment it can be freed: before its bullets split, between a split
## being recorded and spawned, and with splits carried over to a later sweep.
## Keep Flying: silent children fly. Hand To Factory: factory-owned children,
## reported on the factory. Clear / Remove: nothing of the spawner survives,
## and the cleanup itself never splits.
func test_orphan_policies_reach_every_queued_split() -> void:
	# [factory splits, live bullets, On Split effects at the parents]
	var expected := {
		"before_capture": [[0, 4, 2], [2, 4, 2], [0, 0, 0], [0, 0, 0]],
		"between": [[0, 4, 2], [2, 4, 2], [0, 0, 2], [0, 0, 2]],
		"carry_over": [[0, 4, 2], [1, 4, 2], [0, 0, 2], [0, 0, 2]],
		# + the factory volley's own split (one report, one child)
		"during_flush": [[1, 5, 2], [3, 5, 2], [1, 1, 2], [1, 1, 2]],
	}
	var problems: Array = []
	for timing in expected:
		for p in ORPHAN_POLICIES.size():
			var got := _orphan_case(ORPHAN_POLICIES[p], timing)
			var want: Array = expected[timing][p]
			if got != want:
				problems.append("%s / policy %d: got %s, want %s" % [timing, p, got, want])
			factory.free_active_bullets()
			await idle(1)
	assert_eq("\n".join(problems), "", "every policy at every moment")



## A split queued (carried over by split_max_children_per_sweep) belongs to
## whoever owns its parent volley when it spawns: detach_from_spawner hands
## the waiting children to the factory, adopt_live_volley to the spawner.
func test_queued_splits_follow_an_ownership_change() -> void:
	var chain := _chain(2, false)
	chain.stages[0].split_after_sec = DT * 0.5
	chain.stages[0].parent_survives = true
	chain.stages[0].child_data = H.make_volley_data(1, 0.0, 30.0)
	factory.split_max_children_per_sweep = 2 # one parent's children per sweep
	var sp := _split_spawner(chain, 2, 30.0)
	var v := _fire(sp)
	step_factory(1)
	assert_eq([spawner_splits.size(), factory_splits.size()], [1, 0], "the first parent's children spawned, the second waits")
	assert_true(v.detach_from_spawner(), "detached while its split waits")
	step_factory(1)
	assert_eq([spawner_splits.size(), factory_splits.size()], [1, 1], "the waiting children are the factory's")
	assert_eq(int((factory_splits[0][2] as BulletVolley2D).debug_get_volley_info()["owner_spawner_id"]), 0, "factory-owned")

	# The reverse: a factory volley adopted while its split waits.
	spawner_splits.clear()
	factory_splits.clear()
	var data := H.make_volley_data(2, 0.0, 30.0)
	var fv: BulletVolley2D = factory.spawn_volley(data)
	fv.split_set_data(chain, data)
	step_factory(1)
	assert_eq([spawner_splits.size(), factory_splits.size()], [0, 1], "the factory volley's first children spawned")
	assert_true(sp.adopt_live_volley(fv), "adopted while its split waits")
	step_factory(1)
	assert_eq([spawner_splits.size(), factory_splits.size()], [1, 1], "the waiting children are the spawner's")
	assert_eq(int((spawner_splits[0][2] as BulletVolley2D).debug_get_volley_info()["owner_spawner_id"]), sp.get_instance_id(), "spawner-owned")
	factory.split_max_children_per_sweep = 0


## Graze, sound, flock and split are armed BEFORE pre_shoot: its handler sees
## an armed volley, and what the handler sets instead sticks (the spawner's
## arming never overwrites it afterwards).
func test_pre_shoot_sees_the_arming_and_its_own_arming_sticks() -> void:
	var sp := _split_spawner(_chain(2), 1, 5.0)
	sp.flock_enabled = true
	sp.flock = H.make_flock(1.0)
	sp.graze_enabled = true
	sp.graze_zones = [H.make_graze_zone([20.0])]
	sp.graze_node_group = &"pre_shoot_grazers"
	sp.sound_enabled = true
	sp.sound_effects = [H.make_sound(BulletSoundData2D.SOUND_ON_HIT)]
	var mine_chain := _chain(3)
	var mine_flock := H.make_flock(2.0)
	var mine_sound := H.make_sound(BulletSoundData2D.SOUND_ON_CLEAR)
	var seen: Array = []
	sp.pre_shoot.connect(func(volley: BulletVolley2D, _n: int) -> void:
		seen.append([volley.split_get_data() == sp.split_data, volley.flock_get() == sp.flock, int(volley.debug_get_graze_info()["zone_slots"]), volley.sound_get_effects().size()])
		volley.split_set_data(mine_chain, H.make_volley_data(1, 0.0, 5.0))
		volley.flock_join(mine_flock)
		volley.graze_set_zones([H.make_graze_zone([10.0]), H.make_graze_zone([30.0])], &"mine")
		volley.sound_set_effects([mine_sound]))
	var v := _fire(sp)
	expect_no_errors()
	assert_eq(seen, [[true, true, 1, 1]], "pre_shoot sees every feature armed")
	assert_eq(v.split_get_data(), mine_chain, "the handler's chain stuck")
	assert_eq(v.flock_get(), mine_flock, "the handler's flock stuck")
	assert_eq(int(v.debug_get_graze_info()["zone_slots"]), 2, "the handler's zones stuck")
	assert_eq(v.sound_get_effects(), [mine_sound], "the handler's sounds stuck")



## Seeded splits are salted with the shot number and the parent's earlier
## splits: two shots of one spawner split differently, a surviving parent's
## second split differs from its first, and the same seed with the same
## events (a fresh world) repeats exactly.
func test_seeded_splits_differ_per_shot_and_per_repeat_split() -> void:
	var runs: Array = []
	for run in 2:
		if run > 0:
			factory.free()
			factory = BulletFactory2D.new()
			add_child_autofree(factory)
			await idle(1)
		var chain := _chain(4, false)
		var stage: BulletSplitStage2D = chain.stages[0]
		stage.direction_mode = BulletSplitStage2D.DIRECTION_RANDOM_IN_SPREAD
		stage.seed = 5
		stage.parent_survives = true
		stage.max_splits_per_bullet = 0
		stage.child_data = H.make_volley_data(1, 0.0, 30.0)
		var sp := _split_spawner(chain, 1, 30.0)
		var children: Array = []
		sp.bullet_split.connect(func(_p, _c, ch, _d) -> void: children.append(ch))
		var first := _fire(sp)
		var second := _fire(sp)
		first.split_bullet(0)
		second.split_bullet(0)
		step_factory(1)
		first.split_bullet(0) # the surviving parent's second split
		step_factory(1)
		var angles: Array = []
		for ch in children:
			var a: Array = []
			for i in ch.get_amount_bullets():
				a.append(snappedf(ch.get_bullet_direction(i).angle(), 0.0001))
			angles.append(a)
		runs.append(angles)
		sp.free()
	assert_eq(runs[0].size(), 3, "three splits")
	assert_ne(runs[0][0], runs[0][1], "the second shot splits another way")
	assert_ne(runs[0][0], runs[0][2], "a repeat split of one parent splits another way")
	assert_eq(runs[0], runs[1], "same seed, same events: the same splits")


## A stage edit is a chain edit: the chain relays its stages' `changed` (only
## the stages it holds now), and the spawner listens to its chain (only the
## one it holds now), like graze zones.
func test_stage_edits_reach_the_chain_and_the_spawner() -> void:
	var chain := _chain(2)
	var stage: BulletSplitStage2D = chain.stages[0]
	var seen := [0]
	chain.changed.connect(func() -> void: seen[0] += 1)
	stage.count = 5
	assert_eq(seen[0], 1, "the chain re-emits its stage's changed")
	var old_stage := stage
	chain.stages = [BulletSplitStage2D.new()]
	seen[0] = 0
	old_stage.count = 6
	assert_eq(seen[0], 0, "a replaced stage is no longer relayed")
	var sp := make_spawner()
	sp.split_data = chain
	assert_eq(chain.changed.get_connections().filter(func(c): return c["callable"].get_object() == sp).size(), 1, "the spawner listens to its chain")
	sp.split_data = _chain(2)
	assert_eq(chain.changed.get_connections().filter(func(c): return c["callable"].get_object() == sp).size(), 0, "and lets a replaced one go")


func test_orphaned_children_home_like_their_parent() -> void:
	# The spawner set its volleys' homing steering (texture control,
	# smoothing, reach); a split after the spawner is gone hands the
	# children the parent's target AND that steering (they used to get the
	# spawn data's defaults: homing that cannot steer, plus a warning).
	var target := Node2D.new()
	target.position = Vector2(0, 300)
	add(target)
	target.add_to_group(&"orphan_split_targets")
	var chain := _chain(2, false)
	(chain.stages[0] as BulletSplitStage2D).split_after_sec = 0.2
	var sp := _split_spawner(chain, 1, 5.0)
	sp.helper_ring_radius = 0.0
	(sp.spawn_data as BulletVolleyData2D).shared_bullet_speed_data = H.make_speed(120.0)
	(sp.spawn_data as BulletVolleyData2D).all_bullet_speed_data = []
	sp.orphaned_volleys = BulletSpawner2D.ORPHANED_VOLLEYS_HAND_TO_FACTORY
	sp.homing_node_group = &"orphan_split_targets"
	sp.homing_take_control_of_texture_rotation = true
	sp.homing_smoothing = 7.0
	sp.homing_distance_before_reached = 9.0
	sp.homing_retarget_interval_sec = 1000.0
	sp.set_homing_enabled(true)
	var parent := _fire(sp)
	assert_true(parent.homing_take_control_of_texture_rotation, "the spawner steers its volley")
	step_factory(2)
	sp.free() # orphaned before the split
	for k in 15:
		factory.debug_advance_time(DT)
	assert_eq(factory_splits.size(), 1, "the orphan split (handed to the factory)")
	var c: BulletVolley2D = factory_splits[0][2]
	assert_eq(c.shared_homing_deque_get_current_homing_target(), target, "the children chase the parent's target")
	assert_true(c.homing_take_control_of_texture_rotation, "with the parent's texture control")
	assert_almost_eq(c.get_homing_smoothing(), 7.0, 1e-5, "its smoothing")
	assert_almost_eq(c.get_homing_distance_before_reached(), 9.0, 1e-5, "its reach")
	var before: Vector2 = c.get_bullet_direction(0)
	for k in 10:
		factory.debug_advance_time(DT)
	assert_gt(absf(angle_difference(before.angle(), c.get_bullet_direction(0).angle())), 0.05, "and they really turn toward it")
	expect_no_errors("no inert-homing warning")


## A script split chain's LAST reference can drop inside the split live leg:
## re-arming a volley replaces the config a script gave it with split_set_data,
## and dropping that config destroys its Ref to this chain. Its
## NOTIFICATION_PREDELETE is user code that may free the spawner mid-leg, so
## the arm must never read the spawner through the reference it was handed
## (L6: the same shape as the emitter timing resource).
func test_a_split_predelede_freeing_the_spawner_mid_leg_is_survived() -> void:
	var sp := _split_spawner(_chain(), 1, 30.0)
	var volleys: Array = []
	for k in 3:
		volleys.append(_fire(sp))
	for i in volleys.size():
		assert_true((volleys[i] as BulletVolley2D).split_set_data(FreeSpawnerOnPredeleteSplit2D.new()), "volley %d got a script config" % i)
	FreeSpawnerOnPredeleteSplit2D.fired = 0
	FreeSpawnerOnPredeleteSplit2D.victim = sp
	check_factory_after = false
	sp.apply_to_live_volleys(BulletSpawner2D.LIVE_SPLIT)
	assert_gt(FreeSpawnerOnPredeleteSplit2D.fired, 0, "a probe's last reference dropped inside the leg")
	assert_false(is_instance_valid(sp), "the PREDELETE handler freed the spawner")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	for v in volleys:
		assert_true(is_instance_valid(v), "the volleys are alive")
	assert_not_null(quick_volley(2), "the factory still spawns")


## The same shape one step earlier: a split chain's LAST reference can drop
## inside `set_split_data` itself. `split_data = null` drops the member Ref,
## which destroys the probe chain; its NOTIFICATION_PREDELETE is user code
## that may free the spawner. The setter must stop before reading `this`
## again (ASan: heap-use-after-free in connect_split_data / apply_split_config
## otherwise).
func test_a_null_setter_write_whose_predelede_frees_the_spawner_is_survived() -> void:
	var sp := _split_spawner(_chain(), 1, 30.0)
	# No volley armed: the member Ref is the probe's only owner.
	var probe := FreeSpawnerOnPredeleteSplit2D.new()
	sp.split_data = probe
	probe = null
	FreeSpawnerOnPredeleteSplit2D.fired = 0
	FreeSpawnerOnPredeleteSplit2D.victim = sp
	check_factory_after = false
	sp.split_data = null
	assert_gt(FreeSpawnerOnPredeleteSplit2D.fired, 0, "the last Ref dropped inside the setter")
	assert_false(is_instance_valid(sp), "the PREDELETE handler freed the spawner")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_not_null(quick_volley(2), "the factory still spawns")


## And once a volley armed the shared config: the member drop leaves the
## probe to `split_shared->split`, whose own replacement (null) destroys it
## inside apply_split_config. That drop is user code too, so the function
## (and its caller) must re-check the spawner after it.
func test_a_setter_write_whose_armed_config_predelede_frees_the_spawner_is_survived() -> void:
	var sp := _split_spawner(_chain(), 1, 30.0)
	_fire(sp) # arms split_shared; its split Ref now holds the chain
	var probe := FreeSpawnerOnPredeleteSplit2D.new()
	sp.split_data = probe # member AND split_shared->split hold it
	probe = null
	FreeSpawnerOnPredeleteSplit2D.fired = 0
	FreeSpawnerOnPredeleteSplit2D.victim = sp
	check_factory_after = false
	sp.split_data = null # the member drops; apply_split_config's split drop destroys the probe
	assert_gt(FreeSpawnerOnPredeleteSplit2D.fired, 0, "the last Ref dropped inside apply_split_config")
	assert_false(is_instance_valid(sp), "the PREDELETE handler freed the spawner")
	await idle(1)
	assert_true(factory.debug_assert_no_dangling().get("ok", false), "nothing dangles")
	assert_not_null(quick_volley(2), "the factory still spawns")
