extends BlastTest
## BulletWave2D: when its children come, where, how many at once, and that
## copies are whole. Every tick is 1/60 s.
## own process: changes the tick rate, and Godot's frame timing keeps a remainder of it

const TICK := 1.0 / 60.0

var _log: Array = []


func before_each() -> void:
	super.before_each()
	_log = []


func _foe(foe_name := "Foe", at := Vector2.ZERO) -> BulletActor2D:
	var foe := BulletActor2D.new()
	foe.name = foe_name
	foe.position = at
	return foe


func _wave(count := 1, where: Node = null) -> BulletWave2D:
	var wave := BulletWave2D.new()
	for i in count:
		wave.add_child(_foe("Foe%d" % i, Vector2(10 * i, 0)))
	wave.wave_started.connect(func(n): _log.append("start %d" % n))
	wave.wave_cleared.connect(func(n): _log.append("clear %d" % n))
	wave.finished.connect(func(): _log.append("finished"))
	if where == null:
		add(wave)
	else:
		where.add_child(wave)
	return wave


func _kill_all(wave: BulletWave2D) -> void:
	for foe in wave.get_children():
		if foe is BulletHurtbox2D:
			foe.kill()


func test_children_wait_out_of_the_tree_and_never_get_ready() -> void:
	var seen := []
	var script := GDScript.new()
	script.source_code = "extends BulletActor2D\nstatic var log := []\n@onready var gun = %Gun\nfunc _enter_tree():\n\tlog.append('enter')\nfunc _ready():\n\tlog.append(gun)\n"
	script.reload()
	var level := Node2D.new()
	var wave := BulletWave2D.new()
	level.add_child(wave)
	wave.starts = BulletWave2D.STARTS_BY_START
	var foe: Node = BulletActor2D.new()
	foe.set_script(script)
	foe.name = "Boss"
	wave.add_child(foe)
	foe.owner = level
	foe.unique_name_in_owner = true
	var gun := Node2D.new()
	gun.name = "Gun"
	foe.add_child(gun)
	gun.owner = level
	gun.unique_name_in_owner = true
	add(level)
	await idle(3)
	seen = script.get("log")
	assert_eq(seen, [])
	assert_eq(wave.get_child_count(), 0)
	assert_false(foe.is_inside_tree())
	assert_eq(wave.get_alive_count(), 0)
	wave.start()
	await idle(2)
	assert_eq(seen, ["enter", gun])
	assert_eq(foe.get_parent(), wave)
	assert_eq(level.get_node_or_null("%Boss"), foe, "the first one is the child itself, under its own name")
	assert_eq(wave.get_alive_count(), 1)


func test_waves_follow_each_other() -> void:
	var one := _wave(2)
	var two := _wave(1)
	await idle(3)
	assert_eq(_log, ["start 1"])
	assert_eq([one.get_alive_count(), two.get_alive_count()], [2, 0])
	one.get_child(0).kill()
	await idle(3)
	assert_eq([one.get_alive_count(), two.get_alive_count()], [1, 0])
	one.get_child(0).kill()
	await idle(3)
	assert_eq(_log, ["start 1", "clear 1", "finished", "start 1"])
	assert_eq([one.get_alive_count(), two.get_alive_count()], [0, 1])


func test_after_previous_started_counts_the_delay_from_its_start() -> void:
	var one := _wave()
	one.starts = BulletWave2D.STARTS_AFTER_PREVIOUS_CLEARED
	one.delay_sec = 4 * TICK
	var two := _wave()
	two.starts = BulletWave2D.STARTS_AFTER_PREVIOUS_STARTED
	two.delay_sec = 3 * TICK
	await idle(3)
	assert_eq([one.get_alive_count(), two.get_alive_count()], [0, 0])
	await idle(1)
	assert_eq([one.get_alive_count(), two.get_alive_count()], [1, 0])
	await idle(1)
	assert_eq(two.get_alive_count(), 0)
	await idle(1)
	assert_eq([one.get_alive_count(), two.get_alive_count()], [1, 1])


func test_stagger_max_alive_and_max_per_frame() -> void:
	var wave := _wave(5)
	wave.stagger_sec = 3 * TICK
	var counts := []
	for i in 8:
		await idle(1)
		counts.append(wave.get_alive_count())
	assert_eq(counts, [1, 1, 1, 2, 2, 2, 3, 3])
	wave.free() # with the ones it still holds
	var held := _wave(5)
	held.starts = BulletWave2D.STARTS_AT_ONCE
	held.max_alive = 2
	await idle(4)
	assert_eq(held.get_alive_count(), 2)
	held.get_child(0).kill()
	await idle(3)
	assert_eq(held.get_alive_count(), 2)
	assert_eq(held.get_children().map(func(n): return str(n.name)), ["Foe1", "Foe2"])
	held.free()
	var crowd := _wave(5)
	crowd.starts = BulletWave2D.STARTS_AT_ONCE
	crowd.max_per_frame = 2
	counts = []
	for i in 4:
		await idle(1)
		counts.append(crowd.get_alive_count())
	assert_eq(counts, [2, 4, 5, 5])


func test_repeats_bring_fresh_and_tougher_copies() -> void:
	var wave := _wave(2)
	wave.repeat = 3
	wave.repeat_delay_sec = 3 * TICK
	wave.health_scale_per_repeat = 2.0
	await idle(2)
	var health := []
	for round in 3:
		health.append(wave.get_children().map(func(n): return [str(n.name), n.health, n.max_health]))
		_kill_all(wave)
		await idle(1)
		assert_eq(wave.get_alive_count(), 0)
		await idle(5)
	assert_eq(health, [[["Foe0", 10.0, 10.0], ["Foe1", 10.0, 10.0]], [["Foe0", 20.0, 20.0], ["Foe1", 20.0, 20.0]], [["Foe0", 40.0, 40.0], ["Foe1", 40.0, 40.0]]])
	assert_eq(_log, ["start 1", "clear 1", "start 2", "clear 2", "start 3", "clear 3", "finished"])
	assert_eq(wave.get_child_count(), 0, "the dead are gone")


func test_repeat_by_time_overlaps_and_clears_each_round() -> void:
	var wave := _wave(1)
	wave.repeat = 2
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 4 * TICK
	await idle(4)
	assert_eq(wave.get_alive_count(), 1)
	await idle(1)
	assert_eq(wave.get_alive_count(), 2)
	wave.get_child(1).kill()
	await idle(2)
	assert_eq(_log, ["start 1", "start 2", "clear 2"])
	wave.get_child(0).kill()
	await idle(2)
	assert_eq(_log, ["start 1", "start 2", "clear 2", "clear 1", "finished"])


func test_endless_refill_keeps_max_alive() -> void:
	var wave := _wave(1)
	wave.repeat = 0
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 0.0
	wave.max_alive = 4
	await idle(8)
	assert_eq(wave.get_alive_count(), 4)
	for i in 3:
		_kill_all(wave)
		await idle(7)
		assert_eq(wave.get_alive_count(), 4)
		assert_eq(wave.get_child_count(), 4)


func test_an_endless_refill_of_one_kind_is_not_held_back_by_its_rounds() -> void:
	var wave := _wave(1)
	wave.repeat = 0
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 0.0
	wave.max_alive = 30
	wave.max_per_frame = 12
	await idle(1)
	assert_eq(wave.get_alive_count(), 12)
	await idle(2)
	assert_eq(wave.get_alive_count(), 30)
	var warned := _wave(1)
	warned.starts = BulletWave2D.STARTS_AT_ONCE
	warned.repeat = 0
	warned.next_repeat = BulletWave2D.NEXT_BY_TIME
	warned.repeat_delay_sec = 2 * TICK
	warned.spawn_warning_sec = 10 * TICK
	await idle(10)
	assert_eq(warned.get_alive_count(), 0)
	await idle(10)
	assert_eq(warned.get_alive_count(), 5, "announced ones of several rounds at once")
	var broken := BulletWave2D.new()
	broken.starts = BulletWave2D.STARTS_AT_ONCE
	broken.repeat = 0
	broken.next_repeat = BulletWave2D.NEXT_BY_TIME
	broken.repeat_delay_sec = 0.0
	broken.max_alive = 3
	broken.max_per_frame = 0
	var script := GDScript.new()
	script.source_code = "extends Node2D\nfunc _ready():\n\tqueue_free()\n"
	script.reload()
	var ghost := Node2D.new()
	ghost.set_script(script)
	broken.add_child(ghost)
	add(broken)
	await idle(3)
	assert_eq(broken.get_alive_count(), 0, "who never stays does not hang the frame")


func test_what_counts_as_dead() -> void:
	var wave := BulletWave2D.new()
	var body := CharacterBody2D.new()
	var hurtbox := BulletHurtbox2D.new()
	hurtbox.on_death = BulletHurtbox2D.DEATH_NOTHING
	body.add_child(hurtbox)
	wave.add_child(body)
	var plain := Node2D.new()
	wave.add_child(plain)
	var not_2d := Node.new()
	wave.add_child(not_2d)
	watch_signals(wave)
	add(wave)
	await idle(2)
	assert_eq(wave.get_alive_count(), 3)
	hurtbox.kill()
	assert_eq(wave.get_alive_count(), 2, "its hurtbox died, the corpse stays")
	plain.queue_free()
	assert_eq(wave.get_alive_count(), 1)
	wave.remove_child(not_2d)
	assert_eq(wave.get_alive_count(), 0)
	await idle(2)
	assert_signal_emit_count(wave, "wave_cleared", 1)
	assert_signal_emit_count(wave, "finished", 1)
	assert_eq(body.get_parent(), wave)
	not_2d.free()
	wave.restart()
	await idle(3)
	assert_false(is_instance_valid(body), "restart() clears corpses away")
	assert_eq(wave.get_alive_count(), 3)


func test_copies_keep_what_ties_them_to_the_level() -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletActor2D\n@export var hero: Node2D\n@export var gun: Node\n@export var list: Array[Node2D]\nvar seen = []\nfunc _ready():\n\tseen = [hero, gun == get_node('Gun'), list.size(), list[0]]\n"
	script.reload()
	var hero := Node2D.new()
	add(hero)
	var wave := BulletWave2D.new()
	wave.repeat = 2
	wave.repeat_delay_sec = 0.0
	var foe: Node = BulletActor2D.new()
	foe.set_script(script)
	foe.name = "Foe"
	var gun := Node2D.new()
	gun.name = "Gun"
	foe.add_child(gun)
	wave.add_child(foe)
	foe.set("hero", hero)
	foe.set("gun", gun)
	var list: Array[Node2D] = [hero, gun]
	foe.set("list", list)
	foe.add_to_group(&"enemies")
	var deaths := []
	foe.died.connect(func(_by): deaths.append(1))
	add(wave)
	await idle(2)
	assert_eq(foe.get("seen"), [hero, true, 2, hero])
	foe.kill()
	await idle(3)
	var copy := wave.get_child(0)
	assert_ne(copy, foe)
	assert_eq(copy.get("seen"), [hero, true, 2, hero])
	assert_eq(copy.get("list")[1], copy.get_node("Gun"))
	assert_true(copy.is_in_group(&"enemies"))
	copy.kill()
	assert_eq(deaths, [1, 1])


func test_places() -> void:
	var hero := Node2D.new()
	hero.position = Vector2(300, 200)
	hero.add_to_group(&"heroes")
	add(hero)
	var ring := _wave(4)
	ring.spawn_place = BulletWave2D.PLACE_RING_AROUND_TARGET
	ring.target_group = &"heroes"
	ring.ring_radius = 100.0
	ring.position = Vector2(50, 0)
	ring.rotation = 1.0
	await idle(2)
	var spots := ring.get_children().map(func(n): return n.global_position)
	for i in 4:
		assert_almost_eq(spots[i].distance_to(hero.position), 100.0, 0.01)
		assert_almost_eq(spots[i].distance_to(spots[(i + 1) % 4]), 100.0 * sqrt(2.0), 0.01, "evenly around")
	var box := _wave(30)
	box.starts = BulletWave2D.STARTS_AT_ONCE
	box.max_per_frame = 0
	box.seed = 7
	box.spawn_place = BulletWave2D.PLACE_RANDOM_IN_RECT
	box.spawn_rect = Rect2(10, 20, 30, 40)
	box.position = Vector2(1000, 0)
	await idle(1)
	assert_eq(box.get_alive_count(), 30, "no limit per frame")
	var spread := Rect2(box.get_child(0).position, Vector2.ZERO)
	for foe in box.get_children():
		assert_true(box.spawn_rect.grow(0.01).has_point(foe.position), str(foe.position))
		spread = spread.expand(foe.position)
	assert_gt(spread.get_area(), 600.0)
	var first := box.get_children().map(func(n): return n.position)
	box.restart()
	await idle(3)
	assert_eq(box.get_children().map(func(n): return n.position), first, "the same seed, the same places")


func test_outside_the_screen_with_a_camera() -> void:
	var camera := Camera2D.new()
	camera.position = Vector2(1200, 800)
	camera.zoom = Vector2(2, 2)
	add(camera)
	camera.make_current()
	camera.force_update_scroll()
	var wave := _wave(40)
	wave.max_per_frame = 0
	wave.spawn_place = BulletWave2D.PLACE_OUTSIDE_THE_SCREEN
	wave.screen_margin = 25.0
	await idle(1)
	var screen: Rect2 = wave.get_canvas_transform().affine_inverse() * wave.get_viewport_rect()
	var sides := {}
	for foe in wave.get_children():
		assert_false(screen.grow(24.9).has_point(foe.global_position))
		assert_true(screen.grow(25.1).has_point(foe.global_position))
		sides[[signf(foe.global_position.x - screen.get_center().x) if absf(foe.global_position.x - screen.get_center().x) > screen.size.x / 2 else 0.0, signf(foe.global_position.y - screen.get_center().y) if absf(foe.global_position.y - screen.get_center().y) > screen.size.y / 2 else 0.0]] = true
	assert_gt(sides.size(), 3, "from every side")


func test_a_warning_comes_before_the_enemy() -> void:
	var wave := _wave(3)
	wave.max_alive = 2
	wave.spawn_warning_sec = 4 * TICK
	wave.position = Vector2(100, 0)
	var marks := []
	wave.about_to_spawn.connect(func(place): marks.append(place))
	await idle(1)
	assert_eq(marks, [Vector2(100, 0), Vector2(110, 0)], "announced ones count as alive")
	assert_eq(wave.get_child_count(), 0)
	wave.position = Vector2.ZERO
	await idle(3)
	assert_eq(wave.get_child_count(), 0)
	await idle(1)
	assert_eq(wave.get_children().map(func(n): return n.global_position), marks, "where the mark was, wherever the wave went")
	wave.free() # with the one it still holds


func test_pause_and_time_scale() -> void:
	var wave := _wave(1)
	wave.delay_sec = 6 * TICK
	factory.time_scale = 0.5
	factory.set_time_scale_for_mask(0xffffffff, 0.0)
	await idle(11)
	assert_eq(wave.get_alive_count(), 0)
	factory.is_factory_processing_bullets = false
	await idle(10)
	assert_eq(wave.get_alive_count(), 0)
	factory.is_factory_processing_bullets = true
	await idle(1)
	assert_eq(wave.get_alive_count(), 1)


func test_stop_start_and_restart() -> void:
	var one := _wave(3)
	one.stagger_sec = 2 * TICK
	var two := _wave(1)
	await idle(2)
	one.stop()
	await idle(6)
	assert_eq(one.get_alive_count(), 1)
	assert_eq(_log, ["start 1"])
	_kill_all(one)
	await idle(3)
	assert_eq(_log, ["start 1", "clear 1", "finished", "start 1"], "a stopped wave whose last one died lets the next go on")
	one.start()
	one.start()
	await idle(8)
	assert_eq(one.get_alive_count(), 3)
	var old := two.get_child(0)
	one.restart()
	two.restart()
	assert_eq([one.get_alive_count(), two.get_alive_count()], [0, 0])
	await idle(4)
	assert_false(is_instance_valid(old))
	assert_eq([one.get_alive_count(), two.get_alive_count()], [2, 0], "all of it from the beginning")
	var never := _wave(1)
	never.starts = BulletWave2D.STARTS_BY_START
	var after := _wave(1)
	await idle(3)
	assert_eq(after.get_alive_count(), 0)
	never.stop()
	await idle(3)
	assert_eq([never.get_alive_count(), after.get_alive_count()], [0, 1])
	never.free()


func test_children_added_before_it_begins_are_taken_and_later_ones_are_not() -> void:
	var wave := _wave(0)
	wave.starts = BulletWave2D.STARTS_BY_START
	var foe := _foe()
	wave.add_child(foe)
	await idle(2)
	assert_false(foe.is_inside_tree())
	wave.start()
	await idle(2)
	assert_true(foe.is_inside_tree())
	var gem := Node2D.new()
	wave.add_child(gem)
	foe.kill()
	await idle(3)
	assert_eq(_log, ["start 1", "clear 1", "finished"], "what was dropped below it is not an enemy")
	wave.start()
	await idle(2)
	assert_true(gem.is_inside_tree())
	assert_eq(wave.get_alive_count(), 1)


func test_handlers_may_end_everything() -> void:
	for signal_name in ["wave_started", "about_to_spawn", "enemy_spawned", "wave_cleared", "finished"]:
		for what in ["queue_free", "stop", "restart", "leave", "free_next", "free_factory_child"]:
			var level := Node2D.new()
			add_child(level)
			var wave := _wave(2, level)
			var next := _wave(1, level)
			if signal_name == "about_to_spawn":
				wave.spawn_warning_sec = TICK
			var fired := [0]
			var act := func(_x = null) -> void:
				fired[0] += 1
				if fired[0] > 1:
					return
				match what:
					"queue_free":
						wave.queue_free()
					"stop":
						wave.stop()
					"restart":
						wave.restart()
					"leave":
						level.remove_child(wave)
						wave.queue_free()
					"free_next":
						next.queue_free()
					"free_factory_child":
						for foe in wave.get_children():
							foe.queue_free()
			wave.connect(signal_name, act)
			await idle(4)
			if is_instance_valid(wave) and wave.is_inside_tree():
				_kill_all(wave)
			await idle(4)
			assert_gt(fired[0], 0, "%s was heard" % signal_name)
			level.queue_free()
			await idle(1)


func test_an_enemy_that_ends_its_wave_in_ready() -> void:
	for call in ["restart()", "stop()", "queue_free()", "get_parent().remove_child.call_deferred(get_parent())"]:
		var script := GDScript.new()
		script.source_code = "extends BulletActor2D\nstatic var times := 0\nfunc _ready():\n\ttimes += 1\n\tif times == 1: get_parent().%s\n" % call
		script.reload()
		var wave := BulletWave2D.new()
		var foe: Node = BulletActor2D.new()
		foe.set_script(script)
		wave.add_child(foe)
		wave.add_child(_foe())
		add_child(wave)
		await idle(5)
		if is_instance_valid(wave):
			assert_lt(wave.get_alive_count(), 3)
			wave.queue_free()
		await idle(1)


func test_refused_values_and_warnings() -> void:
	var wave := _wave(0)
	wave.stagger_sec = -1.0
	expect_error("BulletWave2D: stagger_sec must be a finite number >= 0, keeping the old value.")
	wave.health_scale_per_repeat = 0.0
	expect_error("BulletWave2D: health_scale_per_repeat must be a finite number > 0, keeping the old value.")
	wave.spawn_rect = Rect2(0, 0, -5, 2)
	expect_error("BulletWave2D: spawn_rect must be finite with a size >= 0, keeping the old value.")
	assert_eq([wave.stagger_sec, wave.health_scale_per_repeat, wave.spawn_rect.size], [0.0, 1.0, Vector2(400, 200)])
	assert_eq(wave.get_setup_warnings().size(), 1)
	wave.repeat = 0
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 0.0
	assert_eq(wave.get_setup_warnings().size(), 2)
	wave.max_alive = 5
	assert_eq(wave.get_setup_warnings().size(), 1)
	var after := _wave(1)
	assert_eq(after.get_setup_warnings().size(), 1)
	after.starts = BulletWave2D.STARTS_AT_ONCE
	assert_eq(after.get_setup_warnings().size(), 0)


func test_preview_of_the_place() -> void:
	var wave := _wave(1)
	wave.preview_during_runtime = true
	assert_false(wave.debug_get_preview()["visible"])
	wave.spawn_place = BulletWave2D.PLACE_RANDOM_IN_RECT
	assert_true(wave.debug_get_preview()["visible"])
	wave.spawn_place = BulletWave2D.PLACE_OUTSIDE_THE_SCREEN
	assert_false(wave.debug_get_preview()["visible"])


func test_the_rest_of_a_tick_is_never_lost() -> void:
	var before := Engine.physics_ticks_per_second
	var sent := {}
	for hz: int in [30, 60, 240]:
		Engine.physics_ticks_per_second = hz
		var by_time := _wave(1)
		by_time.starts = BulletWave2D.STARTS_AT_ONCE
		by_time.repeat = 0
		by_time.next_repeat = BulletWave2D.NEXT_BY_TIME
		by_time.repeat_delay_sec = 0.11
		var one_by_one := _wave(60)
		one_by_one.starts = BulletWave2D.STARTS_AT_ONCE
		one_by_one.delay_sec = 0.11
		one_by_one.stagger_sec = 0.11
		one_by_one.spawn_warning_sec = 0.11
		for i in int(hz * 4.4):
			await get_tree().physics_frame
		sent[hz] = [by_time.get_alive_count(), one_by_one.get_alive_count()]
		by_time.free()
		one_by_one.free()
	Engine.physics_ticks_per_second = before
	for hz in sent:
		assert_between(sent[hz][0], 40, 41, "rounds by time at %d ticks" % hz)
		assert_between(sent[hz][1], 38, 39, "delay, stagger and warning at %d ticks" % hz)


func test_stop_during_copy_init_still_finishes_wave() -> void:
	var stopper := GDScript.new()
	stopper.source_code = "extends BulletActor2D\nstatic var target_wave: BulletWave2D\nstatic var count := 0\nfunc _init():\n\tcount += 1\n\tif count == 2 and target_wave != null:\n\t\ttarget_wave.stop()\n"
	stopper.reload()
	var level := Node2D.new()
	var wave := BulletWave2D.new()
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	wave.repeat = 2
	wave.repeat_delay_sec = 0.0
	var foe: Node = BulletActor2D.new()
	foe.set_script(stopper)
	wave.add_child(foe)
	var after := _wave(1, level)
	stopper.set("target_wave", wave)
	var events := []
	wave.wave_cleared.connect(func(n): events.append("clear %d" % n))
	wave.finished.connect(func(): events.append("finished"))
	level.add_child(wave)
	level.move_child(wave, 0)
	add(level)
	await idle(2)
	assert_eq(wave.get_alive_count(), 1)
	_kill_all(wave)
	await idle(5)
	assert_eq(events, ["clear 1", "clear 2", "finished"])
	assert_eq(after.get_alive_count(), 1, "next wave starts after stopped round clears")
	stopper.set("target_wave", null)


func test_copies_keep_container_refs_and_internal_signals() -> void:
	var script := GDScript.new()
	script.source_code = """extends BulletActor2D
@export var any_outer = null
@export var any_inner = null
@export var arr: Array = []
@export var nested: Array = []
@export var dict: Dictionary = {}
@export var typed_dict: Dictionary[String, Node2D] = {}
signal ping(x)
var ping_sum := 0
var ping_part: Node = null
var ping_count := 0
func _on_ping(x, bonus, p):
	ping_sum += x + bonus
	ping_part = p
func _on_ping_unbound():
	ping_count += 1
"""
	script.reload()
	var hero := Node2D.new()
	add(hero)
	var wave := BulletWave2D.new()
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	wave.repeat = 3
	wave.repeat_delay_sec = 2 * TICK
	var foe: Node = BulletActor2D.new()
	foe.set_script(script)
	foe.name = "Foe"
	var part := Node2D.new()
	part.name = "Part"
	foe.add_child(part)
	var a := Node.new()
	a.name = "A"
	var b := Node2D.new()
	b.name = "B"
	foe.add_child(a)
	foe.add_child(b)
	foe.set("any_outer", hero)
	foe.set("any_inner", part)
	foe.set("arr", [hero, part])
	foe.set("nested", [[hero, part]])
	foe.set("dict", {"h": hero, "p": part, hero: "hk", part: "pk", "nest": [hero, part]})
	var td: Dictionary[String, Node2D] = {"h": hero, "p": part}
	foe.set("typed_dict", td)
	foe.ping.connect(foe._on_ping.bind(5, part))
	foe.ping.connect(foe._on_ping_unbound.unbind(1))
	a.renamed.connect(b.hide)
	wave.add_child(foe)
	add(wave)
	for round_idx in 3:
		await idle(4)
		var cur := wave.get_child(0)
		var cur_part := cur.get_node("Part")
		assert_same(cur.get("any_outer"), hero, "round %d any_outer" % round_idx)
		assert_same(cur.get("any_inner"), cur_part, "round %d any_inner" % round_idx)
		assert_eq(cur.get("arr"), [hero, cur_part], "round %d untyped array" % round_idx)
		assert_eq(cur.get("nested"), [[hero, cur_part]], "round %d nested array" % round_idx)
		var d: Dictionary = cur.get("dict")
		assert_same(d.get("h"), hero, "round %d dict outer val" % round_idx)
		assert_same(d.get("p"), cur_part, "round %d dict inner val" % round_idx)
		assert_eq(d.get(hero), "hk", "round %d dict outer key" % round_idx)
		assert_eq(d.get(cur_part), "pk", "round %d dict inner key" % round_idx)
		assert_eq(d.get("nest"), [hero, cur_part], "round %d dict nested" % round_idx)
		var ctd: Dictionary = cur.get("typed_dict")
		assert_same(ctd.get("h"), hero, "round %d typed_dict outer" % round_idx)
		assert_same(ctd.get("p"), cur_part, "round %d typed_dict inner" % round_idx)
		cur.ping.emit(3)
		assert_eq(cur.get("ping_sum"), 8, "round %d internal bound signal" % round_idx)
		assert_same(cur.get("ping_part"), cur_part, "round %d internal bound inner node arg" % round_idx)
		assert_eq(cur.get("ping_count"), 1, "round %d internal unbound signal" % round_idx)
		cur.get_node("A").name = "A2"
		assert_false(cur.get_node("B").visible, "round %d internal cross-child signal" % round_idx)
		cur.kill()
		await idle(2)


func test_repeat_zero_delay_keeps_name_over_dying_copy() -> void:
	var level := Node2D.new()
	var wave := BulletWave2D.new()
	wave.name = "BossWave"
	wave.starts = BulletWave2D.STARTS_BY_START
	wave.repeat = 3
	wave.repeat_delay_sec = 0.0
	var boss := BulletActor2D.new()
	boss.name = "Boss"
	wave.add_child(boss)
	level.add_child(wave)
	var hud := CanvasLayer.new()
	var bar := BulletHealthBar.new()
	bar.hurtbox_path = NodePath("../../BossWave/Boss")
	hud.add_child(bar)
	level.add_child(hud)
	var spawned: Array[Node] = []
	wave.enemy_spawned.connect(func(n: Node): spawned.append(n))
	add(level)
	wave.start()
	for round_idx in 3:
		await idle(3)
		assert_eq(spawned.size(), round_idx + 1, "round %d spawned" % round_idx)
		var cur := spawned[round_idx]
		assert_eq(cur.name, &"Boss", "round %d keeps original name" % round_idx)
		assert_same(bar.get_hurtbox(), cur, "round %d health bar follows Boss path" % round_idx)
		if round_idx < 2:
			await get_tree().physics_frame
			cur.kill()
	await idle(2)


func test_lowering_spawn_warning_does_not_stall_behind_longer_warning() -> void:
	var wave := _wave(2)
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	wave.stagger_sec = 2 * TICK
	wave.spawn_warning_sec = 10 * TICK
	var arrived: Array[String] = []
	wave.about_to_spawn.connect(func(_place: Vector2):
		if wave.spawn_warning_sec > 5 * TICK:
			wave.spawn_warning_sec = 2 * TICK
	)
	wave.enemy_spawned.connect(func(n: Node): arrived.append(str(n.name)))
	await idle(6)
	assert_eq(arrived, ["Foe1"], "shorter warning arrives without waiting for earlier longer warning")
	await idle(7)
	assert_eq(arrived, ["Foe1", "Foe0"])


func test_sub_tick_warning_and_repeat_delay_match_across_tick_rates() -> void:
	var before := Engine.physics_ticks_per_second
	var results := {}
	for hz: int in [30, 60, 120, 240]:
		Engine.physics_ticks_per_second = hz
		await get_tree().physics_frame
		var warned := _wave(2)
		warned.starts = BulletWave2D.STARTS_AT_ONCE
		warned.delay_sec = 0.01
		warned.stagger_sec = 0.01
		warned.spawn_warning_sec = 0.01
		var fast_repeat := _wave(1)
		fast_repeat.starts = BulletWave2D.STARTS_AT_ONCE
		fast_repeat.delay_sec = 0.05
		fast_repeat.repeat = 0
		fast_repeat.next_repeat = BulletWave2D.NEXT_BY_TIME
		fast_repeat.repeat_delay_sec = 0.02
		fast_repeat.max_per_frame = 0
		var early_ticks := int(round(hz / 30.0))
		var total_ticks := int(round(hz * 0.5))
		var warned_at_early := 0
		for tick in total_ticks:
			await get_tree().physics_frame
			if tick + 1 == early_ticks:
				warned_at_early = warned.get_alive_count()
		results[hz] = [warned_at_early, fast_repeat.get_alive_count()]
		warned.free()
		fast_repeat.free()
	Engine.physics_ticks_per_second = before
	await get_tree().physics_frame
	for hz in results:
		assert_eq(results[hz][0], 2, "sub-tick delay+stagger+warning at %d Hz" % hz)
		assert_eq(results[hz][1], 23, "sub-tick NEXT_BY_TIME repeat_delay at %d Hz" % hz)


func test_copies_keep_resources_of_their_own_beside_a_node_reference() -> void:
	var script := GDScript.new()
	script.source_code = "extends BulletActor2D\n@export var list: Array = []\n@export var table: Dictionary = {}\n"
	script.reload()
	var hero := Node2D.new()
	add(hero)
	var own := Gradient.new()
	own.resource_local_to_scene = true
	var wave := BulletWave2D.new()
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	wave.repeat = 3
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = TICK
	var foe: Node = BulletActor2D.new()
	foe.set_script(script)
	foe.set("list", [hero, own])
	foe.set("table", {"hero": hero, "own": own})
	wave.add_child(foe)
	add(wave)
	await idle(6)
	assert_eq(wave.get_child_count(), 3)
	var lists := {}
	var tables := {}
	for copy in wave.get_children():
		assert_same(copy.get("list")[0], hero)
		assert_same(copy.get("table")["hero"], hero)
		lists[copy.get("list")[1]] = true
		tables[copy.get("table")["own"]] = true
	assert_eq([lists.size(), tables.size()], [3, 3], "each has its own")


func test_a_hardly_measurable_delay_is_one_round_a_tick() -> void:
	var wave := _wave(1)
	wave.starts = BulletWave2D.STARTS_AT_ONCE
	wave.repeat = 200 # (without an end this would hang)
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 1e-10
	wave.max_per_frame = 0
	await idle(5)
	assert_between(wave.get_alive_count(), 3, 6, "as with a delay of 0")


func test_nested_wave_counts_as_gone_when_finished() -> void:
	var inner := BulletWave2D.new()
	inner.add_child(_foe())
	inner.add_child(_foe())
	var outer := BulletWave2D.new()
	outer.add_child(inner)
	var after := BulletWave2D.new()
	after.add_child(_foe())
	var events: Array = []
	outer.wave_cleared.connect(func(n: int) -> void: events.append("outer_clear %d" % n))
	outer.finished.connect(func() -> void: events.append("outer_finished"))
	after.wave_started.connect(func(n: int) -> void: events.append("after_start %d" % n))
	add(outer)
	add(after)
	await idle(4)
	assert_eq(outer.get_alive_count(), 1, "outer counts running inner wave as alive")
	assert_eq(inner.get_alive_count(), 2, "inner spawned both foes")
	assert_eq(after.get_alive_count(), 0, "after waits for outer")

	(inner.get_child(0) as BulletHurtbox2D).kill()
	await idle(3)
	assert_eq(outer.get_alive_count(), 1, "outer still waits while one inner foe lives")
	assert_eq(after.get_alive_count(), 0)

	(inner.get_child(0) as BulletHurtbox2D).kill()
	await idle(5)
	assert_true(is_instance_valid(inner) and inner.is_inside_tree(), "finished inner wave may stay in tree")
	assert_eq(outer.get_alive_count(), 0, "outer counts finished inner wave as gone")
	assert_eq(events, ["outer_clear 1", "outer_finished", "after_start 1"])
	assert_eq(after.get_alive_count(), 1, "next sibling wave goes on")

	# Repeated outer wave sends a fresh copy of the nested wave in round 2.
	var rep_inner := BulletWave2D.new()
	rep_inner.add_child(_foe())
	var rep_outer := BulletWave2D.new()
	rep_outer.starts = BulletWave2D.STARTS_AT_ONCE
	rep_outer.repeat = 2
	rep_outer.repeat_delay_sec = 0.0
	rep_outer.add_child(rep_inner)
	var rep_events: Array = []
	rep_outer.wave_cleared.connect(func(n: int) -> void: rep_events.append("clear %d" % n))
	rep_outer.finished.connect(func() -> void: rep_events.append("finished"))
	add(rep_outer)
	await idle(4)
	assert_eq(rep_outer.get_child_count(), 1)
	assert_eq(rep_inner.get_alive_count(), 1)
	(rep_inner.get_child(0) as BulletHurtbox2D).kill()
	await idle(6)
	assert_eq(rep_outer.get_child_count(), 2, "round 2 spawns a fresh copy while round 1 inner stays")
	var inner_2 := rep_outer.get_child(1) as BulletWave2D
	assert_eq(inner_2.get_alive_count(), 1, "round 2 inner wave spawns its own foe")
	(inner_2.get_child(0) as BulletHurtbox2D).kill()
	await idle(5)
	assert_eq(rep_events, ["clear 1", "clear 2", "finished"])
	rep_outer.restart()
	await idle(2)
	assert_false(is_instance_valid(rep_inner), "restart frees old nested waves")
	assert_false(is_instance_valid(inner_2), "restart frees copied nested waves")
