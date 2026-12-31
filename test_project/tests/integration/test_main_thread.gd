extends BlastTest
## Godot's process_thread_group = Sub Thread, on a plugin node or on a node above
## it (a level in a thread group of its own): the plugin runs on the main thread
## only (docs 12.3). Every node of it takes the group Main Thread when it enters
## the tree, or on its first tick after a switch at runtime, and says so once.
## The fight goes on, and every signal reaches its handler on the main thread.
## A hang here is what the file's time limit reports.
## own process: a hang must not take other files along

const SUB := Node.PROCESS_THREAD_GROUP_SUB_THREAD
const MAIN := Node.PROCESS_THREAD_GROUP_MAIN_THREAD
const TEXT := "runs on the main thread only"
const CLASSES := ["BulletFactory2D", "BulletSpawner2D", "LaserSpawner2D", "BulletHurtbox2D", "BulletPlayer2D",
	"BulletActor2D", "BulletWave2D", "BulletTurret2D", "BulletZone2D", "BulletFormation2D", "BulletHealthBar",
	"BulletAttachment2D", "BulletVolley2D", "LaserVolley2D", "ActorState2D"]

## What a script below a sub thread sees.
class Watch extends Node2D:
	var ticks := 0
	var off_main := 0
	func _physics_process(_delta: float) -> void:
		ticks += 1
		off_main += int(OS.get_thread_caller_id() != OS.get_main_thread_id())

var off_main_signals: Array[String] = []
var heard := {}


func before_each() -> void:
	await super()
	off_main_signals = []
	heard = {}


func _node(cls: String) -> Node:
	var n: Node = ClassDB.instantiate(cls)
	n.name = cls
	if n is BulletHurtbox2D:
		n.collision_layer = 4 | 8 # beams and bullets
		n.hit_radius = 20.0
		n.position = Vector2(60, 0)
		n.max_health = 100000.0
	if n is BulletPlayer2D:
		n.use_default_keys = false
	if n is BulletZone2D:
		n.position = Vector2(900, 0) # it clears bullets
	if n is BulletTurret2D:
		n.target_group = &"thread_foes"
	if n is PatternSpawner2D:
		n.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
		n.helper_bullets_amount = 6
		n.helper_ring_radius = 5.0
		n.shoot_interval_sec = 0.05
	if n is BulletSpawner2D:
		n.homing_enabled = false
		n.spawn_data = H.make_volley_data(6, 300.0, 0.4)
		n.spawn_data.monitorable = true
		n.spawn_data.damage = 1.0
		n.spawn_data.hit_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)]
	if n is LaserSpawner2D:
		n.laser_data = H.make_laser(0.0, 0.0, 0.1)
		n.laser_data.damage = 1.0
	return n


func _hear(...args: Array) -> void:
	heard[args.back()] = int(heard.get(args.back(), 0)) + 1
	if OS.get_thread_caller_id() != OS.get_main_thread_id() and not args.back() in off_main_signals:
		off_main_signals.append(args.back())


func _listen(n: Node) -> void:
	for s in n.get_signal_list():
		if ClassDB.class_get_signal(n.get_class(), s.name) and not ClassDB.class_has_signal("Area2D", s.name) and not ClassDB.class_has_signal("Control", s.name):
			n.connect(s.name, _hear.bind(String(s.name)))


## The one text about it, and no other error or warning.
func _texts(where: String) -> int:
	var said := 0
	for err in get_errors():
		if err.handled:
			continue
		err.handled = true
		if str(err.code).contains(TEXT):
			said += 1
		elif str(err.code).contains("is_current_thread_safe_for_nodes") and where.contains("BulletHealthBar"):
			pass # Godot's Control itself, on the one tick before the move (a plain Control too)
		else:
			fail_test("%s: %s" % [where, str(err.code).left(300)])
	return said


func _gun_at_the_origin() -> BulletSpawner2D:
	var gun := _node("BulletSpawner2D") as BulletSpawner2D
	gun.name = "Gun"
	gun.body_entered.connect(func(_b, _v, _i): pass)
	gun.area_entered.connect(func(_b, _v, _i): pass)
	add(gun)
	return gun


func test_each_class_alone(cls: String = use_parameters(CLASSES)) -> void:
	if cls == "BulletFactory2D":
		factory.queue_free()
		check_factory_after = false
		await idle(1)
	var n := _node(cls)
	n.process_thread_group = SUB
	add(n)
	assert_eq(n.process_thread_group, MAIN, "at once, when it enters")
	assert_eq(_texts("enter"), 1, "said once")
	_gun_at_the_origin()
	await physics(20)
	assert_eq(_texts("fight"), 0, "and nothing goes wrong")


func test_a_level_in_a_thread_of_its_own() -> void:
	factory.queue_free()
	check_factory_after = false
	await idle(1)
	var level := Node2D.new()
	level.process_thread_group = SUB
	var watch := Watch.new()
	level.add_child(watch)
	var all: Array[Node] = []
	for cls in CLASSES:
		if cls in ["BulletVolley2D", "LaserVolley2D", "ActorState2D"]:
			continue
		all.append(_node(cls))
		level.add_child(all.back())
	for n in all:
		_listen(n)
	add(level)
	assert_eq(_texts("enter"), all.size(), "each class once")
	await physics(40)
	assert_eq(_texts("fight"), 0)
	for n in all:
		assert_eq(n.process_thread_group, MAIN, n.name)
	assert_gt(watch.ticks, 30)
	assert_eq(watch.off_main, watch.ticks, "the level's own script keeps its thread")
	assert_eq(level.process_thread_group, SUB)
	assert_eq(off_main_signals, [] as Array[String], "every handler runs on the main thread")
	for s in ["volley_fired", "laser_fired", "damaged", "status_started", "laser_hit"]:
		assert_gt(int(heard.get(s, 0)), 0, s)


## 300 enemies below one level: one line, not 300. What stands below a node that
## has moved to the main thread is there already.
func test_a_crowd_says_it_once() -> void:
	var level := Node2D.new()
	level.process_thread_group = SUB
	for i in 30:
		var foe := _node("BulletActor2D")
		foe.add_child(BulletHealthBar.new())
		level.add_child(foe)
	add(level)
	assert_eq(_texts("crowd"), 1)
	assert_eq(level.get_child(7).get_child(0).process_thread_group, Node.PROCESS_THREAD_GROUP_INHERIT)


## Godot tells nobody about a switch: the next tick finds out.
func test_switched_while_it_runs(cls: String = use_parameters(["BulletFactory2D", "BulletSpawner2D", "LaserSpawner2D", "BulletHurtbox2D", "BulletPlayer2D", "BulletActor2D", "BulletWave2D", "BulletTurret2D", "BulletHealthBar"])) -> void:
	if cls == "BulletFactory2D":
		factory.queue_free()
		check_factory_after = false
		await idle(1)
	for over in [false, true]:
		var level := Node2D.new()
		var n: Node = _node(cls)
		if cls == "BulletWave2D" or cls == "BulletTurret2D":
			n.position = Vector2(300, 300)
		if cls == "BulletHealthBar":
			var box := _node("BulletHurtbox2D")
			box.add_child(n)
			level.add_child(box)
			n.trail_sec = 5.0 # it ticks while its trail runs
		else:
			level.add_child(n)
		add(level)
		var gun := _gun_at_the_origin()
		await physics(12)
		(level if over else n).process_thread_group = SUB
		await physics(20)
		var where := "%s, %s switched" % [cls, "the level" if over else "itself"]
		var ticks_itself: bool = n.is_physics_processing() or n.is_processing() or n.is_processing_internal()
		if ticks_itself:
			assert_eq(n.process_thread_group, MAIN if not (cls == "BulletHealthBar" and over) else Node.PROCESS_THREAD_GROUP_INHERIT, where)
		var said := _texts(where)
		if ticks_itself:
			assert_gt(said, 0, where)
		gun.free()
		level.free()
		await idle(2)


func test_moved_below_a_thread_and_out_again() -> void:
	var level := Node2D.new()
	level.process_thread_group = SUB
	add(level)
	var foe := _node("BulletActor2D")
	add(foe)
	_gun_at_the_origin()
	await physics(5)
	assert_eq(foe.process_thread_group, Node.PROCESS_THREAD_GROUP_INHERIT)
	assert_eq(_texts("before"), 0)
	foe.reparent(level)
	assert_eq(foe.process_thread_group, MAIN)
	await physics(10)
	assert_eq(_texts("below"), 1)
	foe.reparent(self)
	level.reparent(factory)
	await physics(10)
	assert_eq(_texts("out"), 0)
	level.reparent(self)


## A node of its own choice stays as it is: Main Thread, or nothing to inherit.
func test_other_groups_are_left_alone() -> void:
	for group in [Node.PROCESS_THREAD_GROUP_INHERIT, MAIN]:
		var level := Node2D.new()
		level.process_thread_group = MAIN
		var foe := _node("BulletActor2D")
		foe.process_thread_group = group
		level.add_child(foe)
		add(level)
		await physics(3)
		assert_eq(foe.process_thread_group, group)
	assert_eq(_texts("no sub thread"), 0)


## From another thread: only what Godot queues for the main thread.
func test_deferred_calls_from_a_thread() -> void:
	for flags in [0, Node.FLAG_PROCESS_THREAD_MESSAGES, Node.FLAG_PROCESS_THREAD_MESSAGES_PHYSICS, Node.FLAG_PROCESS_THREAD_MESSAGES_ALL]:
		heard = {}
		var level := Node2D.new()
		level.process_thread_group = SUB
		var gun := _node("BulletSpawner2D")
		gun.shooting_enabled = false
		gun.process_thread_messages = flags
		gun.volley_fired.connect(_hear.bind("volley_fired"))
		level.add_child(gun)
		add(level)
		_texts("enter")
		var thread := Thread.new()
		thread.start(func() -> void:
			gun.call_deferred("shoot_once")
			gun.set_deferred("helper_bullets_amount", 9)
			gun.call_deferred_thread_group("shoot_once")
			gun.set_deferred_thread_group("helper_ring_radius", 33.0)
			gun.call_thread_safe("shoot_once")
			gun.notify_deferred_thread_group(Node2D.NOTIFICATION_TRANSFORM_CHANGED))
		thread.wait_to_finish()
		await physics(4)
		assert_eq(int(heard.get("volley_fired", 0)), 3, "flags %d" % flags)
		assert_eq(gun.helper_bullets_amount, 9)
		assert_eq(gun.helper_ring_radius, 33.0)
		assert_eq(off_main_signals, [] as Array[String])
		assert_eq(_texts("flags %d" % flags), 0)
		level.queue_free()
		await idle(1)


## The other classes say it in the scene dock only (Godot binds no way to ask).
func test_the_setup_warnings_name_it() -> void:
	for cls in ["BulletSpawner2D", "LaserSpawner2D"]:
		var level := Node2D.new()
		var n := _node(cls) as PatternSpawner2D
		level.add_child(n)
		assert_false("\n".join(n.get_setup_warnings()).contains(TEXT), cls)
		level.process_thread_group = SUB
		assert_true("\n".join(n.get_setup_warnings()).contains(TEXT), cls + " below")
		level.process_thread_group = Node.PROCESS_THREAD_GROUP_INHERIT
		n.process_thread_group = SUB
		assert_true("\n".join(n.get_setup_warnings()).contains(TEXT), cls + " itself")
		level.free()
	_texts("out of the tree")
