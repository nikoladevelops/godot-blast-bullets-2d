extends BlastTest
## BulletFactory2D.collision_culling_enabled: bullets with nothing on their
## mask near them leave the physics space (their shape sleeps) and are back
## before anything can touch them. The contract: the game cannot tell. A culled
## factory and a plain one, given the same bullets in the same world, report
## the same hits in the same frames and in the same order, wherever a target
## comes from (it walks in, jumps in or just appeared).

const LOG_SIGNALS := ["area_entered", "body_entered", "bounce_area_entered", "bounce_body_entered"]

var plain: BulletFactory2D
var hits := {} # factory -> Array of "signal volley bullet target"
var log_frames := false # the physics frame of a hit too
var tags := {} # volley instance id -> its number
var targets: Array[CollisionObject2D] = []
var velocities: Array[Vector2] = []
var kinds := 5 # of targets: 1 = areas only
var rng := RandomNumberGenerator.new()


func before_each() -> void:
	await super()
	_cull(factory)
	plain = BulletFactory2D.new()
	plain.collision_culling_enabled = false
	add(plain)
	await idle()
	hits = {}
	log_frames = false
	tags = {}
	targets = []
	velocities = []


func after_each() -> void:
	Engine.physics_ticks_per_second = 60
	await super()


## Culls every bullet of `f`, also where it does not pay.
func _cull(f: BulletFactory2D) -> void:
	f.collision_culling_enabled = true
	f.collision_culling_min_bullets = 0
	f.debug_set_collision_culling_always(true)


func _stats(f: BulletFactory2D = factory) -> Dictionary:
	return f.debug_get_collision_culling_stats()


func _log_hits(f: BulletFactory2D) -> void:
	hits[f] = []
	for s: String in LOG_SIGNALS:
		f.connect(s, func(target: Object, volley: BulletVolley2D, i: int) -> void:
			var tag = tags.get(volley.get_instance_id())
			var hit := "%s volley %s bullet %d %s" % [s, tag, i, target.name]
			hits[f].append(hit + " in physics frame %d" % Engine.get_physics_frames() if log_frames else hit))


## The same bullets in both factories.
func _spawn_twins(data: BulletVolleyData2D, tag: int) -> Array[BulletVolley2D]:
	var pair: Array[BulletVolley2D] = [factory.spawn_volley(data), plain.spawn_volley(data)]
	for v in pair:
		tags[v.get_instance_id()] = tag
	return pair


func _target(kind: int, pos: Vector2, layer: int, shape: Shape2D, always_found := false) -> CollisionObject2D:
	var t: CollisionObject2D
	match kind:
		0: t = Area2D.new()
		1: t = AnimatableBody2D.new()
		2: t = CharacterBody2D.new()
		4: t = RigidBody2D.new()
		_: t = StaticBody2D.new()
	t.name = "Target%d" % targets.size()
	t.position = pos
	t.collision_layer = layer
	t.collision_mask = 0
	if t is AnimatableBody2D:
		(t as AnimatableBody2D).sync_to_physics = false
	if t is RigidBody2D:
		(t as RigidBody2D).gravity_scale = 0.0 # (while it falls, Godot overwrites a new position)
	if t is Area2D:
		(t as Area2D).monitorable = rng.randf() < 0.5 or always_found # (set later, Godot does not pair a resting area again)
	var cs := CollisionShape2D.new()
	cs.shape = shape
	t.add_child(cs)
	add(t)
	targets.append(t)
	velocities.append(Vector2.ZERO)
	return t


func _circle_at(pos: Vector2, layer := 4, radius := 16.0) -> Area2D:
	return _target(0, pos, layer, H.make_circle_shape(radius), true) as Area2D


func _random_shape(reach: float) -> Shape2D:
	match rng.randi() % 3:
		0: return H.make_circle_shape(rng.randf_range(2.0, reach))
		1:
			var r := RectangleShape2D.new()
			r.size = Vector2(rng.randf_range(4.0, reach * 2.0), rng.randf_range(4.0, reach * 2.0))
			return r
	var c := CapsuleShape2D.new()
	c.radius = rng.randf_range(2.0, reach * 0.4)
	c.height = c.radius * 2.0 + rng.randf_range(0.0, reach)
	return c


func _random_volley() -> BulletVolleyData2D:
	var n := rng.randi_range(1, 40)
	var d := H.make_volley_data(n, [0.0, 90.0, 400.0, 1500.0, 6000.0][rng.randi() % 5], rng.randf_range(0.3, 2.5))
	var poses: Array[Transform2D] = []
	var center := Vector2(rng.randf_range(0, 2400), rng.randf_range(0, 1600))
	var turn := rng.randf() * TAU
	var size := rng.randf_range(0.5, 3.0)
	for i in n:
		poses.append(Transform2D(turn + TAU * i / n, Vector2(size, size * rng.randf_range(0.7, 1.4)), 0.0, center))
	d.transforms = poses
	d.collision_shape = _random_shape(24.0)
	d.collision_shape_offset = Vector2(rng.randf_range(-20, 20), 0) if rng.randf() < 0.3 else Vector2.ZERO
	d.collision_layer = [0, 1, 4][rng.randi() % 3] # 4: on the targets' own layer
	d.collision_mask = [2, 4, 8, 6, 15, 0][rng.randi() % 6]
	d.bullet_max_collision_count = 0
	d.monitorable = rng.randf() < 0.3
	d.continuous_collision = rng.randf() < 0.3
	d.rotate_only_textures = rng.randf() < 0.3
	if rng.randf() < 0.3:
		d.bounce_mask = d.collision_mask
	if rng.randf() < 0.2:
		d.scale_in_sec = 0.4
		d.scale_in_from = 0.2
	return d


## What a game does to its targets: they move, jump across the level, leave
## and come back, join late, and blink their collision layer (i-frames).
## While the tree is paused nothing joins or leaves the physics space: Godot then
## looks at all its pairs again, and a hit it still holds back is lost once the two
## have parted (plain nodes too; one found for a sleeping bullet is never lost).
func _move_targets(jumps := true) -> void:
	var stepping := not get_tree().paused and jumps
	if stepping and rng.randf() < 0.05:
		_target(rng.randi() % kinds, Vector2(rng.randf_range(0, 2400), rng.randf_range(0, 1600)), [2, 4, 8][rng.randi() % 3], _random_shape(60.0))
	for k in targets.size():
		var t := targets[k]
		# (Godot notices a static body that moved into a volley at rest only once
		# that volley moves: bullets that wake make it look sooner.)
		if get_tree().paused and t is StaticBody2D and t is not AnimatableBody2D:
			continue
		if stepping and rng.randf() < 0.01:
			if t.is_inside_tree():
				t.set_meta("left_at", t.position)
				t.get_parent().remove_child(t)
			else:
				# (Godot tests a body that comes back somewhere else for one step
				# where it left: a phantom hit the maps know nothing of.)
				if t is PhysicsBody2D:
					t.position = t.get_meta("left_at")
				add_child(t)
		if rng.randf() < 0.02 and jumps:
			t.position = Vector2(rng.randf_range(0, 2400), rng.randf_range(0, 1600))
			continue
		if rng.randf() < 0.05:
			velocities[k] = Vector2.from_angle(rng.randf() * TAU) * rng.randf_range(0.0, 45.0)
			if t is RigidBody2D: # (moved by the physics server itself)
				(t as RigidBody2D).linear_velocity = velocities[k] * 60.0
		if not Rect2(-100, -100, 2600, 1800).has_point(t.position):
			velocities[k] = (Vector2(1200, 800) - t.position).limit_length(40.0)
		if t is not RigidBody2D:
			t.position += velocities[k]
		if stepping and rng.randf() < 0.03 and t.is_inside_tree():
			# Out and in again: Godot itself notices the new layer of a target
			# that already lies on a bullet only once the two have parted (a
			# culled bullet notices it at once).
			t.get_parent().remove_child(t)
			t.collision_layer = [0, 2, 4, 8, 12][rng.randi() % 5]
			add_child(t)


## What a game does to its bullets, the same to both twins.
func _poke(pair: Array[BulletVolley2D]) -> void:
	var a := pair[0]
	var b := pair[1]
	if a.get_active_bullet_count() == 0 or b.get_active_bullet_count() == 0 or tags.get(a.get_instance_id()) != tags.get(b.get_instance_id()):
		return
	var i := rng.randi() % a.get_amount_bullets()
	var op := rng.randi() % 7
	var pos := targets[rng.randi() % targets.size()].position + Vector2(rng.randf_range(-60, 60), 0)
	var size := rng.randf_range(0.5, 4.0)
	var mask: int = [2, 4, 8, 14][rng.randi() % 4]
	for v in pair:
		match op:
			0: v.teleport_bullet(i, pos)
			1: v.disable_bullet(i)
			2: v.enable_bullet(i)
			3: # (Godot reads a new mask once the bullets move)
				v.set_collision_mask(mask)
				v.teleport_shift_all_bullets(Vector2(0, 40))
			4: v.set_bullet_scale(i, Vector2(size, size))
			5: v.teleport_shift_all_bullets(Vector2(size * 10.0, 0))
			6: v.set_bullet_transform(i, Transform2D(size, pos))


func test_a_culled_factory_reports_the_same_hits_in_the_same_frames(seed_value: int = use_parameters(_seeds())) -> void:
	rng.seed = seed_value
	log_frames = true
	_log_hits(factory)
	_log_hits(plain)
	kinds = 1 if seed_value % 3 == 0 else 5
	for k in 14:
		_target(rng.randi() % kinds, Vector2(rng.randf_range(0, 2400), rng.randf_range(0, 1600)), [2, 4, 8][k % 3], _random_shape(40.0))
	var pairs: Array = []
	var total := 0
	var slept := 0
	var wrong := ""
	var paused_for := 0
	var last_pause := -999
	var pause_next := false
	var physics_on := false # in the coming pause (PhysicsServer2D.set_active)
	if seed_value % 2 == 0: # bullets that fly on while the game is paused
		factory.process_mode = Node.PROCESS_MODE_ALWAYS
		plain.process_mode = Node.PROCESS_MODE_ALWAYS
	# Several physics steps in one drawn frame, or less than one. (Dice of its
	# own: the battle of a seed stays what it was.)
	var steps := RandomNumberGenerator.new()
	steps.seed = seed_value
	Engine.physics_ticks_per_second = [60, 120, 60, 180, 30][seed_value % 5]
	for frame in 240:
		await physics(steps.randi_range(1, maxi(Engine.physics_ticks_per_second / 60, 1))) # inside the frame, before the factories tick
		# (Whether physics rests in a pause shows after its first frame: a target
		# that jumped right before it is hit one frame later.)
		var jump := not (pause_next and physics_on)
		if steps.randf() < 0.3 and not get_tree().paused:
			_after_the_sweep(_move_targets.bind(jump))
		else:
			_move_targets(jump)
		if frame % 3 == 0 and frame < 200 and not get_tree().paused:
			pairs.append(_spawn_twins(_random_volley(), frame))
		if rng.randf() < 0.3 and pairs.size() > 0 and not get_tree().paused:
			_poke(pairs[rng.randi() % pairs.size()])
		if rng.randf() < 0.02:
			var speed: float = [0.0, 0.3, 1.0, 1.7][rng.randi() % 4]
			factory.time_scale = speed
			plain.time_scale = speed
		# A paused tree steps no physics, and Godot holds back what the last step
		# found.
		if paused_for > 0:
			paused_for -= 1
			_free_a_shape()
			# In the middle of a frame (Godot itself reports an engine error
			# there when a body moved in the last step).
			if paused_for == 0 and kinds == 1 and not physics_on:
				get_tree().paused = false
		await idle(1)
		if get_tree().paused and paused_for == 0:
			get_tree().paused = false
		elif pause_next:
			get_tree().paused = true
			paused_for = rng.randi_range(1, 4)
			_keep_alive(pairs)
			if physics_on:
				PhysicsServer2D.set_active(true)
		pause_next = not get_tree().paused and rng.randf() < 0.05
		if pause_next:
			physics_on = rng.randf() < 0.3
		if get_tree().paused:
			last_pause = frame
		slept += int(_stats()["asleep"])
		var culled: Array = hits[factory]
		var expected: Array = hits[plain]
		if culled != expected:
			wrong = "frame %d (%d after a pause, physics on in it: %s): only culled %s, only plain %s, or another order" % [frame, frame - last_pause, physics_on, culled.filter(func(h: String) -> bool: return h not in expected), expected.filter(func(h: String) -> bool: return h not in culled)]
			break
		total += expected.size()
		hits[factory].clear()
		hits[plain].clear()
	get_tree().paused = false
	for t in targets:
		if not t.is_inside_tree():
			add_child(t) # (freed with the test)
	assert_eq(wrong, "", "seed %d" % seed_value)
	assert_gt(total, 10 if seed_value < 1000 else 0, "seed %d: bullets hit things" % seed_value) # (a soak meets quiet battles)
	assert_gt(slept, 2000, "seed %d: and most of them slept" % seed_value)


## No bullet ends in a pause of 4 frames: it would leave the physics space (see
## _move_targets).
func _keep_alive(pairs: Array) -> void:
	for pair in pairs:
		for v: BulletVolley2D in pair:
			if v.get_active_bullet_count() > 0 and v.get_life_time_left() < 0.2:
				v.set_life_time_left(0.2)


## Any physics object that is freed makes Godot take in every shape that was
## enabled or moved, also while no step runs.
func _free_a_shape() -> void:
	PhysicsServer2D.free_rid(PhysicsServer2D.circle_shape_create())


## A sleeping bullet that is put somewhere, or stopped on a target, sleeps on
## while Godot holds the hit of another bullet back.
func test_a_pause_never_loses_the_hit_of_the_last_step(what: String = use_parameters(["nothing", "freed", "teleport", "teleport before", "scale", "mask", "fast bullet"])) -> void:
	for f: BulletFactory2D in [factory, plain]:
		f.process_mode = Node.PROCESS_MODE_ALWAYS # its bullets fly on
	_log_hits(factory)
	_log_hits(plain)
	_circle_at(Vector2(60, 0), 4, 10.0)
	# Bullet 0 flies through the target, the others far away from it.
	var d := H.make_volley_data(12, 1200.0, 60.0)
	var poses: Array[Transform2D] = []
	for i in 12:
		poses.append(Transform2D(0.0, Vector2(0, -900.0 * i)))
	d.transforms = poses
	d.collision_shape = H.make_circle_shape(6.0)
	d.collision_mask = 4
	d.bullet_max_collision_count = 0
	twins = _spawn_twins(d, 1)
	var others := _spawn_twins(_sleepers(), 2)
	if what == "fast bullet": # its path crosses a wall in the pause
		var fast := d.duplicate()
		var pose: Array[Transform2D] = [Transform2D(0.0, Vector2(0, 3000))]
		fast.transforms = pose
		fast.all_bullet_speed_data = H.make_volley_data(1, 6000.0).all_bullet_speed_data
		fast.continuous_collision = true
		_circle_at(Vector2(730, 3000), 4, 10.0)
		_spawn_twins(fast, 3)
	for i in 20:
		await idle(1)
		if absf(twins[1].get_bullet_transform(0).origin.x - 60.0) < 16.0:
			break
	assert_eq(hits[plain], [], "found by the step that just ran, not reported yet")
	var asleep: int = _stats()["asleep"]
	assert_eq(asleep, 20 if what == "fast bullet" else 19, "the others sleep")
	if what == "teleport before":
		for v in others:
			v.teleport_bullet(0, Vector2(-500, -500))
	get_tree().paused = true
	await idle(4)
	for v in others:
		match what:
			"teleport": v.teleport_bullet(0, Vector2(-500, -500))
			"scale": v.set_bullet_scale(0, Vector2(3, 3))
			"mask": v.set_collision_mask(8)
	if what != "nothing":
		_free_a_shape()
	await idle(4)
	assert_eq(hits[plain] + hits[factory], [], "Godot holds its reports back")
	assert_eq(_stats()["asleep"], asleep, "and nobody wakes")
	get_tree().paused = false
	await idle(2)
	assert_eq(hits[plain].filter(func(hit: String) -> bool: return "Target0" in hit).size(), 1, "then the hit arrives")
	assert_eq(hits[factory], hits[plain], "for the culled bullets too")


## A target jumps onto a sleeping bullet right before a pause, and leaves it again
## in the pause or not. The tree goes on between two frames (Godot reports first)
## or in the middle of one (a physics step comes first).
func test_a_hit_on_a_sleeping_bullet_waits_out_a_pause(args: Array = use_parameters([[false, false], [false, true], [true, false], [true, true]])) -> void:
	var leaves: bool = args[0]
	var in_a_frame: bool = args[1]
	_log_hits(factory)
	_log_hits(plain)
	var target := _circle_at(Vector2(900, 900), 4, 10.0)
	var d := _sleepers()
	_spawn_twins(d, 1)
	await idle(6)
	target.position = Vector2(60, -600)
	await idle(1)
	get_tree().paused = true
	assert_gt(_stats()["late_hits"], 0, "found for the sleeping bullet")
	await idle(3)
	assert_eq(hits[factory] + hits[plain], [], "held back like Godot's own")
	if leaves:
		target.position = Vector2(900, 900)
	if in_a_frame:
		await physics()
	get_tree().paused = false
	var frames := {factory: [], plain: []}
	for frame in 6:
		await idle(1)
		for f in frames:
			frames[f].append(hits[f].duplicate())
			hits[f].clear()
	assert_eq(frames[factory], frames[plain], "%s: the same hits in the same frames" % [args])
	assert_eq(frames[plain].any(func(h: Array) -> bool: return h.size() > 0), not (leaves and in_a_frame), "Godot forgets one that ended before it could report it")


## The free way of a bullet ends far from its target (the sweep puts it to sleep
## there), yet every step finds it on the target: continuous collision stopped it
## there again, or the target jumped after it. One contact, one hit.
func test_an_unbroken_contact_is_one_hit(args: Array = use_parameters([["stopped", false], ["stopped", true], ["followed", false], ["followed", true]])) -> void:
	var how: String = args[0]
	var found_awake: bool = args[1] # its first step: Godot reports the hit itself
	_log_hits(factory)
	_log_hits(plain)
	var target := _circle_at(Vector2(1000, 0), 4, 20.0)
	if found_awake:
		_circle_at(Vector2(1190, 40), 4, 4.0) # near where the first way ends
	var d := H.make_volley_data(2, 24000.0, 60.0) # 400 px a tick
	d.all_bullet_speed_data[0].max_speed = 24000.0
	d.all_bullet_speed_data[1].speed = 0.0 # it rests far ahead: the map reaches that far
	d.transforms = [Transform2D(), Transform2D(0.0, Vector2(6000, -900))]
	d.collision_shape = H.make_circle_shape(6.0)
	d.collision_mask = 4
	d.bullet_max_collision_count = 0
	d.continuous_collision = how == "stopped"
	twins = _spawn_twins(d, 1)
	var slept := 0
	for frame in 12:
		await physics()
		if frame >= 2:
			if how == "stopped": # it backs off, out of touch with where the bullet is
				target.position.x += 30.0
				target.force_update_transform() # (the sweep looks for it there)
			else:
				_after_the_sweep(func() -> void: target.position = twins[1].get_bullet_transform(0).origin)
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d" % frame)
		slept += int(_stats()["asleep"] == 2)
	assert_eq(hits[plain].size(), 1, "one contact for Godot")
	assert_gt(slept, 3, "the bullet slept through part of it")


func test_a_bullet_that_grows_after_the_sweep_hits_a_moving_body_at_once() -> void:
	_log_hits(factory)
	_log_hits(plain)
	factory.collision_culling_margin = 0.0
	var body := _target(2, Vector2(-900, -600), 4, H.make_circle_shape(30.0))
	var d := H.make_volley_data(1, 0.0, 60.0)
	d.transforms = [Transform2D(0.0, Vector2(0, -600))]
	d.collision_shape = H.make_circle_shape(6.0)
	d.collision_mask = 4
	d.bullet_max_collision_count = 0
	twins = _spawn_twins(d, 1)
	var grown := [-1] # the physics frame it grew in
	var hit_at := -1
	for frame in 45:
		await physics()
		body.position.x += 20.0
		if is_equal_approx(body.position.x, -120.0): # too far off for a sweep
			_after_the_sweep(func() -> void: # of this frame
				assert_eq(_stats()["asleep"], 1, "asleep")
				grown[0] = Engine.get_physics_frames()
				for v in twins:
					v.set_bullet_scale(0, Vector2(20, 20)))
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d" % frame)
		if hit_at < 0 and hits[plain].size() > 0:
			hit_at = Engine.get_physics_frames()
	assert_eq(hit_at, grown[0] + 1, "found by the step of the frame it grew in")


func test_bullets_hit_in_a_paused_tree_whose_physics_runs(fly: bool = use_parameters([true, false])) -> void:
	_log_hits(factory)
	_log_hits(plain)
	var target := _circle_at(Vector2(500, 0), 4, 20.0)
	target.process_mode = Node.PROCESS_MODE_ALWAYS
	twins = _spawn_twins(_sleepers(), 1)
	await idle(10)
	assert_eq(_stats()["asleep"], 8, "all of them sleep")
	if fly:
		factory.process_mode = Node.PROCESS_MODE_ALWAYS
		plain.process_mode = Node.PROCESS_MODE_ALWAYS
	get_tree().paused = true
	PhysicsServer2D.set_active(true)
	await idle(3)
	var frames := {factory: [], plain: []}
	for frame in 60: # the target flies through them, faster than the margin
		target.position = Vector2(120, -1200 + 20 * frame)
		await idle(1)
		for f in frames:
			for hit in hits[f]:
				frames[f].append([frame, hit])
			hits[f].clear()
	get_tree().paused = false
	await idle(2)
	for f in frames:
		for hit in hits[f]:
			frames[f].append([99, hit])
	assert_gt(frames[plain].size(), 0, "the target reached some")
	assert_eq(frames[factory], frames[plain], "the same hits in the same frames")


func _seeds() -> Array:
	if OS.get_environment("CULL_ONLY") != "": # "2063,2089"
		return Array(OS.get_environment("CULL_ONLY").split(",")).map(func(s: String) -> int: return int(s))
	var out := [1, 2, 3, 4, 5, 6, 40524, 41179, 60874] # (the last ones told culled bullets from others once)
	var from := maxi(int(OS.get_environment("CULL_FROM")), 1000) # (soaks in parallel)
	for k in int(OS.get_environment("CULL_SEEDS")):
		out.append(from + k)
	return out


## Bullets on their way right (100 px/s), 200 px above everything.
func _sleepers(n := 8) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, 100.0, 60.0)
	var poses: Array[Transform2D] = []
	for i in n:
		poses.append(Transform2D(0.0, Vector2(30.0 * i, -600.0)))
	d.transforms = poses
	d.collision_shape = H.make_circle_shape(6.0)
	d.collision_mask = 4
	d.bullet_max_collision_count = 0
	return d


## Runs a callback in the physics frame, after the factories moved their
## bullets and before the physics step tests them.
class AfterSweep extends Node:
	var todo: Callable

	func _init() -> void:
		process_physics_priority = 1000

	func _physics_process(_delta: float) -> void:
		if todo.is_valid():
			var run := todo
			todo = Callable()
			run.call()


func _after_the_sweep(run: Callable) -> void:
	var late := AfterSweep.new()
	late.todo = run
	add(late)


## Everything that puts a sleeping bullet next to a target, by name.
var actions := {
	"teleport": func(v: BulletVolley2D) -> void: v.teleport_bullet(3, Vector2(500, 0)),
	"teleport all": func(v: BulletVolley2D) -> void: v.teleport_shift_all_bullets(Vector2(400, 600)),
	"factory teleport": func(v: BulletVolley2D) -> void: (factory if v == twins[0] else plain).teleport_shift_all_bullets(Vector2(400, 600)),
	"set transform": func(v: BulletVolley2D) -> void: v.set_bullet_transform(2, Transform2D(0.3, Vector2(500, 5))),
	"scale up": func(v: BulletVolley2D) -> void: v.set_bullet_scale(1, Vector2(120, 120)),
	"bigger shape": func(v: BulletVolley2D) -> void: v.set_collision_shape_runtime(H.make_circle_shape(800.0)),
	"other shape": func(v: BulletVolley2D) -> void:
		var r := RectangleShape2D.new()
		r.size = Vector2(1500, 1300)
		v.set_collision_shape_runtime(r),
	"out and back": func(v: BulletVolley2D) -> void:
		v.disable_bullet(4)
		v.teleport_bullet(4, Vector2(500, 0))
		v.enable_bullet(4),
	"fast": func(v: BulletVolley2D) -> void: v.bullet_set_velocity(0, Vector2(1200, 1500)),
	"new mask": func(v: BulletVolley2D) -> void:
		v.set_collision_mask(16)
		v.teleport_shift_all_bullets(Vector2(0, 40)),
	"new mask from an array": func(v: BulletVolley2D) -> void:
		v.set_collision_mask_from_array([5])
		v.teleport_shift_all_bullets(Vector2(0, 40)),
}
var twins: Array[BulletVolley2D] = []


func test_a_sleeping_bullet_wakes_for(args: Array = use_parameters(_action_cases())) -> void:
	var what: String = args[0]
	_log_hits(factory)
	_log_hits(plain)
	_circle_at(Vector2(500, 0), 4, 20.0)
	_circle_at(Vector2(250, -560), 16, 20.0) # only a new mask finds it
	twins = _spawn_twins(_sleepers(), 1)
	await idle(10)
	assert_eq(_stats()["asleep"], 8, "all of them sleep")
	assert_eq(hits[plain], [], "nothing hit yet")
	var act := func() -> void:
		for v in twins:
			(actions[what] as Callable).call(v)
	if args[1]:
		_after_the_sweep(act)
	else:
		act.call()
	var frames := {factory: [], plain: []}
	for frame in 30:
		await idle(1)
		for f: BulletFactory2D in frames:
			frames[f].append(hits[f].duplicate())
			hits[f].clear()
	assert_eq(frames[factory], frames[plain], "the same hits in the same frames")
	assert_ne(str(frames[plain]).find("Target"), -1, "something was hit")


func _action_cases() -> Array:
	var out: Array = []
	for what: String in actions:
		out.append([what, false])
		if not what.contains("shape"): # (a shape change is refused inside a physics frame's flush only: covered idle)
			out.append([what, true])
	return out


## Frozen while asleep, woken after the bullets moved next to a target that
## came to it: its hitbox must be where the bullet is, not where it fell
## asleep.
func test_a_bullet_taken_out_asleep_comes_back_where_it_is() -> void:
	_log_hits(factory)
	_log_hits(plain)
	var target := _circle_at(Vector2(2000, 0), 4, 20.0)
	twins = _spawn_twins(_sleepers(), 1)
	await idle(60) # 100 px away from where it fell asleep
	for v in twins:
		v.disable_bullet(7)
	target.position = twins[0].get_bullet_transform(7).origin
	await idle(6)
	_after_the_sweep(func() -> void:
		for v in twins:
			v.enable_bullet(7))
	for frame in 4:
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d" % frame)
	assert_has(hits[plain], "area_entered volley 1 bullet 7 Target0", "hit where it stood")


## The map looked for the old mask: a new one wakes the bullets in the same
## frame (a plain resting bullet is not even paired again by Godot).
func test_a_new_mask_finds_what_a_sleeping_bullet_rests_on(from_array: bool = use_parameters([false, true])) -> void:
	_log_hits(factory)
	_circle_at(Vector2(0, -600), 16, 20.0)
	var d := _sleepers(1)
	d.all_bullet_speed_data = [H.make_speed(0.0)]
	var v := factory.spawn_volley(d)
	tags[v.get_instance_id()] = 1
	await idle(6)
	assert_eq(_stats()["asleep"], 1, "nothing on its mask")
	_after_the_sweep(func() -> void:
		if from_array:
			v.set_collision_mask_from_array([5])
		else:
			v.set_collision_mask(16))
	await idle(2) # that frame's step tests it, the next tick reports it
	assert_eq(hits[factory], ["area_entered volley 1 bullet 0 Target0"], "hit at once")


## Continuous collision places a bullet on the target it would have jumped
## over, far from where its step ended (in a clear cell).
func test_a_fast_bullet_stopped_on_a_target_is_awake_there() -> void:
	_log_hits(factory)
	_log_hits(plain)
	_circle_at(Vector2(1000, 0), 4, 10.0)
	var d := _sleepers(1)
	d.transforms = [Transform2D(0.0, Vector2(-3000, 0))]
	d.all_bullet_speed_data = [H.make_speed(36000.0, 36000.0)]
	d.continuous_collision = true
	_spawn_twins(d, 1)
	for frame in 12:
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d" % frame)
	assert_eq(hits[plain].size(), 1, "it stopped on the target")


## Bullets that appear after the sweep are tested by this frame's step: born
## asleep only where nothing can touch them, whatever their size.
func test_bullets_born_after_the_sweep_are_tested_at_once(big: bool = use_parameters([false, true])) -> void:
	_log_hits(factory)
	_log_hits(plain)
	_circle_at(Vector2(500, 0), 4, 20.0)
	var around := _sleepers() # the map covers the target
	around.transforms = range(8).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(150.0 * i, -300.0 + 600.0 * (i % 2))))
	_spawn_twins(around, 1)
	await idle(6)
	var d := _sleepers(2)
	d.transforms = [Transform2D(0.0, Vector2(100, 0) if big else Vector2(490, 0)), Transform2D(0.0, Vector2(900, 200))]
	d.collision_shape = H.make_circle_shape(390.0 if big else 6.0)
	_after_the_sweep(func() -> void: _spawn_twins(d, 2))
	for frame in 5:
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d" % frame)
	assert_has(hits[plain], "area_entered volley 2 bullet 0 Target0", "hit")


func test_a_pause_wakes_every_bullet_and_the_resume_reports_what_walked_in() -> void:
	_log_hits(factory)
	_log_hits(plain)
	_spawn_twins(_sleepers(), 1)
	await idle(10)
	assert_eq(_stats()["asleep"], 8, "asleep")
	for f: BulletFactory2D in [factory, plain]:
		f.set_is_factory_processing_bullets(false)
	assert_eq(_stats()["asleep"], 0, "a pause brings them all back")
	_circle_at(Vector2(60, -600), 4, 40.0)
	await idle(6)
	assert_eq(hits[factory] + hits[plain], [], "parked while paused")
	for f: BulletFactory2D in [factory, plain]:
		f.set_is_factory_processing_bullets(true)
	await idle(3)
	assert_gt(hits[plain].size(), 0, "reported on resume")
	assert_eq(hits[factory], hits[plain], "the same")


func test_a_factory_that_stops_sweeping_leaves_its_bullets_awake(how: String = use_parameters(["process mode", "out of the tree"])) -> void:
	factory.spawn_volley(_sleepers())
	await idle(10)
	assert_eq(_stats()["asleep"], 8, "asleep")
	if how == "process mode":
		factory.process_mode = Node.PROCESS_MODE_DISABLED
		await idle(3)
	else:
		remove_child(factory)
	assert_eq(_stats()["asleep"], 0, "nobody would wake them later")
	assert_false(_stats()["running"], "no map is measured")
	if how == "process mode":
		factory.process_mode = Node.PROCESS_MODE_INHERIT
	else:
		add_child(factory)
	await idle(4)
	assert_eq(_stats()["asleep"], 8, "and asleep again once it sweeps")


func test_turning_it_off_wakes_every_bullet_at_once() -> void:
	factory.spawn_volley(_sleepers())
	await idle(10)
	assert_eq(_stats()["asleep"], 8, "asleep")
	factory.collision_culling_enabled = false
	assert_eq(_stats()["asleep"], 0, "awake")
	await idle(3)
	assert_eq([_stats()["asleep"], _stats()["running"]], [0, false], "and they stay awake")


## Script code inside the sweep may switch it off: a hit handler (between two
## volleys) or a transform notification (in the middle of one volley's move).
func test_turning_it_off_inside_the_sweep(from_handler: bool = use_parameters([true, false])) -> void:
	var script := GDScript.new()
	script.source_code = """extends BulletAttachment2D
var on_move: Callable
func _ready() -> void:
	set_notify_local_transform(true)
func _notification(what: int) -> void:
	if what == NOTIFICATION_LOCAL_TRANSFORM_CHANGED and on_move.is_valid():
		on_move.call()
"""
	script.reload()
	var scene := PackedScene.new()
	var node: Node = script.new()
	scene.pack(node)
	node.free()
	var switched := [0]
	var switch := func() -> void:
		switched[0] += 1
		factory.collision_culling_enabled = false
	_circle_at(Vector2(560, 300), 4, 20.0)
	var volleys: Array = []
	for k in 3:
		var d := _sleepers(12)
		if k == 1:
			d.transforms[5] = Transform2D(0.0, Vector2(480, 300)) # the one that hits
			d.shared_bullet_attachment = scene
		volleys.append(factory.spawn_volley(d))
	factory.area_entered.connect(func(_a, _v, _i) -> void:
		if from_handler:
			switch.call())
	await idle(10)
	assert_gt(_stats()["asleep"], 30, "nearly all asleep")
	if not from_handler:
		(volleys[1].bullet_get_attachment(6) as Object).set("on_move", switch)
	for frame in 90:
		await idle(1)
		if switched[0] > 0:
			break
	assert_gt(switched[0], 0, "switched off inside the sweep")
	await idle(1)
	assert_eq([_stats()["asleep"], _stats()["running"]], [0, false], "every bullet is awake again")
	assert_eq(factory.debug_assert_no_dangling()["ok"], true, "consistent")


func test_frozen_bullets_are_hit_by_what_walks_into_them() -> void:
	_log_hits(factory)
	_log_hits(plain)
	_spawn_twins(_sleepers(), 1)
	await idle(10)
	factory.time_scale = 0.0
	plain.time_scale = 0.0
	var walker := _circle_at(Vector2(100, -300), 4, 20.0)
	for frame in 20:
		walker.position.y -= 20.0
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d: the same hits" % frame)
	assert_gt(hits[plain].size(), 0, "it walked into some")


## Godot 4.5 and 4.6 forget a position written to a RigidBody2D (plain nodes too).
func _put(t: CollisionObject2D, at: Vector2) -> void:
	t.position = at
	if t is RigidBody2D:
		PhysicsServer2D.body_set_state(t.get_rid(), PhysicsServer2D.BODY_STATE_TRANSFORM, Transform2D(0.0, at))


## How a target gets onto bullets that sleep, in one step.
var arrivals := {
	"jumps": func(t: CollisionObject2D) -> void: _put(t, Vector2(100, -600)),
	"appears": func(t: CollisionObject2D) -> void:
		_put(t, Vector2(100, -600))
		add_child(t),
	"is switched on": func(t: CollisionObject2D) -> void: (t.get_child(0) as CollisionShape2D).disabled = false,
	"changes its layer": func(t: CollisionObject2D) -> void:
		_put(t, Vector2(100, -601))
		t.collision_layer = 4,
}
## And how it gets off them again.
var departures := {
	"jumps": func(t: CollisionObject2D) -> void: _put(t, Vector2(100, 5000)),
	"appears": func(t: CollisionObject2D) -> void: t.get_parent().remove_child(t),
	"is switched on": func(t: CollisionObject2D) -> void: (t.get_child(0) as CollisionShape2D).disabled = true,
	"changes its layer": func(t: CollisionObject2D) -> void:
		_put(t, Vector2(100, -5000))
		t.collision_layer = 1 << 9,
}


## Bullets that fly on before the next step are hit all the same, bullets it
## rests on are hit once, and what leaves and comes back hits again.
func test_a_target_that_lands_on_sleeping_bullets_hits_them_at_once(args: Array = use_parameters(_arrival_cases())) -> void:
	var how: String = args[0]
	var kind: int = args[1]
	var fast: bool = args[2]
	_log_hits(factory)
	_log_hits(plain)
	var t := _target(kind, Vector2(100, 5000), 4, H.make_circle_shape(30.0), true)
	if how == "is switched on":
		t.position = Vector2(100, -600)
	departures[how].call(t)
	var d := _sleepers()
	d.collision_dedup_by_object = args[3]
	d.monitorable = kind == 3 # (Godot shows a static body to nothing else)
	d.collision_layer = 0
	for pair in [_spawn_twins(d, 1), _spawn_twins(d, 2)]:
		for v: BulletVolley2D in pair:
			for i in v.get_amount_bullets():
				v.bullet_set_velocity(i, Vector2(0, 6000) if fast else Vector2(1, 0))
				v.teleport_bullet(i, Vector2(30.0 * i, -600.0 - (1000.0 if fast else 0.0)))
	await idle(10 if not fast else 5)
	assert_eq(_stats()["awake"], 0, "all asleep")
	var frames := []
	for frame in 12:
		match frame:
			2, 8: arrivals[how].call(t)
			6: departures[how].call(t)
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d: the same hits so far" % frame)
		frames.append(hits[plain].size())
	assert_gt(frames[-1], 0, "it was hit: %s" % [frames])
	assert_eq(factory.debug_assert_no_dangling()["ok"], true, "consistent")


## A bullet switched off and on again before the hit is reported starts over: the
## next step finds the target, not the last one.
func test_a_bullet_woken_before_its_hit_is_reported_starts_over() -> void:
	_log_hits(factory)
	_log_hits(plain)
	var t := _target(0, Vector2(100, 5000), 4, H.make_circle_shape(30.0), true)
	var twins := _spawn_twins(_sleepers(), 1)
	for v: BulletVolley2D in twins:
		for i in v.get_amount_bullets():
			v.bullet_set_velocity(i, Vector2(1, 0))
			v.teleport_bullet(i, Vector2(30.0 * i, -600.0))
	await idle(10)
	assert_eq(_stats()["awake"], 0, "all asleep")
	t.position = Vector2(100, -600)
	await idle(1)
	var restart := func() -> void: # (at the end of the frame the step found it in)
		for v: BulletVolley2D in twins:
			v.disable_bullet(3)
			v.enable_bullet(3)
	restart.call_deferred()
	for frame in 6:
		await idle(1)
		assert_eq(hits[factory], hits[plain], "frame %d: the same hits so far" % frame)
	assert_gt(hits[plain].size(), 1, "it was hit")


func _arrival_cases() -> Array:
	var out := []
	for how: String in arrivals:
		for kind in 5:
			for fast: bool in [false, true]:
				out.append([how, kind, fast, kind != 1])
	return out


## Godot looks at 2048 shapes per query and picks them before the mask: a
## level full of other shapes must not make a box look empty.
func test_a_target_among_thousands_of_other_shapes_is_never_overlooked() -> void:
	_log_hits(factory)
	_log_hits(plain)
	var level := StaticBody2D.new()
	level.collision_layer = 1 << 7
	level.collision_mask = 0
	var tile := RectangleShape2D.new()
	tile.size = Vector2(14, 14)
	for i in 6400:
		var id := level.create_shape_owner(level)
		level.shape_owner_set_transform(id, Transform2D(0.0, Vector2(16 * (i % 80), -900 + 16 * floori(i / 80.0))))
		level.shape_owner_add_shape(id, tile)
	add(level)
	_circle_at(Vector2(420, -600), 4, 20.0)
	await idle(3)
	_spawn_twins(_sleepers(), 1)
	var scattered := _sleepers(4) # a wide map starts from boxes that hold the whole level
	scattered.transforms = [Transform2D(0.0, Vector2(-6000, -4000)), Transform2D(0.0, Vector2(6000, -4000)), Transform2D(0.0, Vector2(-6000, 4000)), Transform2D(0.0, Vector2(6000, 4000))]
	_spawn_twins(scattered, 2)
	for frame in 300:
		await idle(1)
		if hits[factory] != hits[plain]:
			break
	assert_eq(hits[plain].size(), 8, "every bullet met the target")
	assert_eq(hits[factory], hits[plain], "culled ones too")


## Hitboxes past 128 px are never culled, and enough of them on one spot hide
## every target there from Godot's queries, wherever their centers are.
func test_a_target_under_thousands_of_huge_hitboxes_is_never_overlooked() -> void:
	_log_hits(factory)
	_log_hits(plain)
	_circle_at(Vector2(420, -600), 4, 20.0)
	var huge := H.make_volley_data(2200, 0.0, 60.0)
	huge.transforms = range(2200).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(420, -600) + Vector2.from_angle(TAU * i / 2200.0) * 420.0))
	huge.collision_shape = H.make_circle_shape(500.0)
	huge.collision_mask = 1 << 9 # nothing is on it
	_spawn_twins(huge, 1)
	_spawn_twins(_sleepers(), 2)
	for frame in 300:
		await idle(1)
		if hits[factory] != hits[plain]:
			break
	assert_eq(hits[plain].size(), 8, "every small bullet met the target")
	assert_eq(hits[factory], hits[plain], "culled ones too, in the same frames")


## Every shape Godot has, turned, stretched and skewed: BlastTest asks Godot
## again about each cell a map calls clear (debug_set_collision_culling_verify)
## and an internal error fails the test. `most` is the share of the map one
## shape may mark: a map that marks everything would never fail either.
const SHAPE_KINDS := {
	"circle": 0.35, "rectangle": 0.35, "capsule": 0.35, "segment": 0.35, "separation ray": 0.35, "convex": 0.35,
	"crossed convex": 0.45, "concave": 0.35, "boundary": 1.0,
}


func _shape_of(kind: String, size: float) -> Shape2D:
	match kind:
		"circle": return H.make_circle_shape(size)
		"rectangle":
			var r := RectangleShape2D.new()
			r.size = Vector2(size * 2.0, rng.randf_range(1.0, size))
			return r
		"capsule":
			var c := CapsuleShape2D.new()
			c.radius = size * rng.randf_range(0.1, 0.9)
			c.height = size * 2.0
			return c
		"segment":
			var s := SegmentShape2D.new()
			s.a = Vector2(rng.randf_range(-size, 0.0), 0.0)
			s.b = Vector2(size, rng.randf_range(-size, size))
			return s
		"separation ray":
			var ray := SeparationRayShape2D.new()
			ray.length = size * 2.0
			return ray
		"boundary":
			var b := WorldBoundaryShape2D.new()
			b.normal = Vector2.from_angle(rng.randf() * TAU)
			b.distance = rng.randf_range(-size, size)
			return b
	var points := PackedVector2Array()
	for i in 7:
		points.append(Vector2.from_angle(TAU * i / 7.0) * size)
	if kind == "crossed convex": # Godot complains and takes it
		points = PackedVector2Array([points[0], points[3], points[1], points[5]])
	if kind != "concave":
		var convex := ConvexPolygonShape2D.new()
		convex.points = points
		if kind == "crossed convex":
			expect_errors_containing("Concave polygon is assigned to ConvexPolygonShape2D", 1)
		return convex
	var segments := PackedVector2Array()
	for i in 7:
		segments.append_array([points[i], points[(i + 1) % 7] * 0.5])
	var concave := ConcavePolygonShape2D.new()
	concave.segments = segments
	return concave


func test_the_maps_mark_every_kind_of_shape(kind: String = use_parameters(SHAPE_KINDS.keys())) -> void:
	rng.seed = hash(kind)
	var d := _sleepers(4)
	d.collision_mask = 6
	d.transforms = [Transform2D(0.0, Vector2(0, 0)), Transform2D(0.0, Vector2(3000, 0)), Transform2D(0.0, Vector2(0, 2400)), Transform2D(0.0, Vector2(3000, 2400))]
	handle_events(factory)
	factory.spawn_volley(d)
	var marked_at_all := 0
	for k in 40:
		var size: float = [3.0, 40.0, 300.0][k % 3]
		var t := _target(k % 4 if kind != "separation ray" else 3, Vector2(rng.randf_range(0, 3000), rng.randf_range(0, 2400)), [2, 4][k % 2], _shape_of(kind, size), true)
		t.rotation = rng.randf() * TAU
		var shape: CollisionShape2D = t.get_child(0)
		shape.transform = Transform2D(rng.randf() * TAU, Vector2(rng.randf_range(0.3, 2.0), rng.randf_range(-2.0, -0.3)), rng.randf_range(-0.8, 0.8), Vector2(rng.randf_range(-50, 50), 0.0))
		if k % 5 == 0:
			t.scale = Vector2(1.5, 0.7)
		if kind == "separation ray": # Godot shows a query only rays that enter its box
			t.transform = Transform2D(0.0, Vector2(t.position.x, -3000.0))
			shape.transform = Transform2D(0.0, Vector2(1.0, rng.randf_range(3500.0, 5000.0) / (size * 2.0)), rng.randf_range(-0.2, 0.2), Vector2.ZERO)
		await idle(2)
		var stats := _stats()
		assert_true(stats["painted"], "%d: painted, never asked" % k)
		marked_at_all += int(stats["marked_cells"] > 0)
		assert_lte(float(stats["marked_cells"]), SHAPE_KINDS[kind] * int(stats["cells"]), "%d: only near the shape (size %s)" % [k, size])
		t.free()
	assert_gt(marked_at_all, 30, "the shapes were on the map")


func test_the_maps_see_the_tiles_of_a_tile_map() -> void:
	_log_hits(factory)
	_log_hits(plain)
	var tiles := TileSet.new()
	tiles.tile_size = Vector2i(16, 16)
	tiles.add_physics_layer()
	tiles.set_physics_layer_collision_layer(0, 4)
	var source := TileSetAtlasSource.new()
	source.texture = ImageTexture.create_from_image(Image.create(16, 16, false, Image.FORMAT_RGBA8))
	source.texture_region_size = Vector2i(16, 16)
	source.create_tile(Vector2i.ZERO)
	tiles.add_source(source, 0)
	var tile := source.get_tile_data(Vector2i.ZERO, 0)
	tile.add_collision_polygon(0)
	tile.set_collision_polygon_points(0, 0, PackedVector2Array([Vector2(-8, -8), Vector2(8, -8), Vector2(8, 8), Vector2(-8, 8)]))
	var level := TileMapLayer.new()
	level.tile_set = tiles
	level.rotation = 0.3
	for i in 60: # a wall across the bullets' way, and a floor far below
		level.set_cell(Vector2i(20, i - 60), 0, Vector2i.ZERO)
		level.set_cell(Vector2i(i, 80), 0, Vector2i.ZERO)
	add(level)
	await idle(3)
	var d := _sleepers()
	d.monitorable = true # (Godot pairs static bodies with monitorable areas only)
	d.collision_layer = 0 # no area looks for them
	_spawn_twins(d, 1)
	var slept := 0
	for frame in 400:
		await idle(1)
		slept += _stats()["asleep"]
		if hits[factory] != hits[plain]:
			break
	assert_true(_stats()["painted"], "painted")
	assert_gte(hits[plain].size(), 8, "every bullet met the wall")
	assert_eq(hits[factory], hits[plain], "culled ones too, in the same frames")
	assert_gt(slept, 400, "they slept on their way")


## Past what one look at the world can vouch for, the maps ask box by box, and
## painting rests longer each time it gives up.
func test_a_crowded_world_is_asked_box_by_box(crowd: String = use_parameters(["other shapes", "targets", "corners"])) -> void:
	var body := StaticBody2D.new()
	body.collision_layer = 1 << 7 if crowd == "other shapes" else 4
	var circle := H.make_circle_shape(2.0)
	if crowd == "corners":
		var level := ConcavePolygonShape2D.new()
		var segments := PackedVector2Array()
		segments.resize(9000)
		for i in 9000:
			segments[i] = Vector2(i % 90, i / 90.0) * 3.0
		level.segments = segments
		body.shape_owner_add_shape(body.create_shape_owner(body), level)
	else:
		for i in 1100:
			var id := body.create_shape_owner(body)
			body.shape_owner_set_transform(id, Transform2D(0.0, Vector2(5 * (i % 33), 5 * floori(i / 33.0))))
			body.shape_owner_add_shape(id, circle)
	add(body)
	var d := _sleepers(2)
	d.transforms = [Transform2D(0.0, Vector2(-600, -600)), Transform2D(0.0, Vector2(900, 900))]
	d.shared_bullet_speed_data = H.make_speed(0.0)
	factory.spawn_volley(d)
	await idle(3)
	var asked := _stats()
	assert_false(asked["painted"], "it cannot vouch for a painted map")
	assert_eq(int(asked["marked_cells"]) > 0, crowd != "other shapes", "the asked map marks the targets")
	assert_eq(asked["asleep"], 2, "and clears the rest")
	body.free()
	await idle(100)
	assert_false(_stats()["painted"], "painting rests for a while")
	await idle(30)
	assert_true(_stats()["painted"], "and is tried again")
	assert_eq([_stats()["marked_cells"], _stats()["asleep"]], [0, 2], "nothing left to hit")


func test_bullets_other_areas_look_for_never_sleep() -> void:
	var d := _sleepers()
	d.monitorable = true
	d.collision_layer = 2
	var v := factory.spawn_volley(d)
	await idle(6)
	assert_eq(_stats()["asleep"], 0, "monitorable on a layer: some area's own mask may look for them")
	v.set_collision_layer(0)
	await idle(3)
	assert_eq(_stats()["asleep"], 8, "on no layer nothing can")
	v.set_collision_layer(2)
	assert_eq(_stats()["asleep"], 0, "back on one: awake at once")
	v.set_monitorable(false)
	await idle(3)
	assert_eq(_stats()["asleep"], 8, "not monitorable: culled")
	v.set_monitorable(true)
	assert_eq(_stats()["asleep"], 0, "awake at once")


## Runs `run` at one of the moments a game spawns bullets.
func _at(moment: String, run: Callable) -> void:
	match moment:
		"idle":
			run.call()
		"before the sweep":
			await physics()
			run.call()
		"after the sweep":
			_after_the_sweep(run)
		"a bullet's hit": # inside the sweep
			var shot := _sleepers(1)
			shot.transforms = [Transform2D(0.0, Vector2(-1000, 900))]
			_circle_at(Vector2(-990, 900))
			plain.area_entered.connect(func(_t: Object, _v: BulletVolley2D, _i: int) -> void: run.call(), CONNECT_ONE_SHOT)
			plain.spawn_volley(shot)
		"a hurtbox's signal": # inside the physics flush
			var hurtbox := _circle_at(Vector2(-1000, 900))
			hurtbox.collision_mask = 32
			hurtbox.area_entered.connect(func(_a: Area2D) -> void: run.call(), CONNECT_ONE_SHOT)
			_circle_at(Vector2(-990, 900), 32)


const MOMENTS := ["idle", "before the sweep", "after the sweep", "a bullet's hit", "a hurtbox's signal"]


## Bullet shapes a space query finds around `at` right now.
func _shapes_near(at: Vector2, layer_bits: int) -> int:
	var query := PhysicsShapeQueryParameters2D.new()
	query.shape = H.make_circle_shape(300.0)
	query.transform = Transform2D(0.0, at)
	query.collide_with_areas = true
	query.collision_mask = layer_bits
	return factory.get_world_2d().direct_space_state.intersect_shape(query, 256).size()


## A new area's shapes enter Godot's broadphase the moment it joins the space:
## bullets with nothing near them never go through it, whenever they appear.
## (After the sweep only volleys worth a few queries of their own.)
func test_new_bullets_never_join_the_space_just_to_fall_asleep(args: Array = use_parameters([
		["idle", 100], ["before the sweep", 100], ["after the sweep", 100], ["a bullet's hit", 100], ["a hurtbox's signal", 100],
		["idle", 5], ["before the sweep", 5], ["a hurtbox's signal", 5]])) -> void:
	var amount: int = args[1]
	_log_hits(plain)
	_circle_at(Vector2(9000, 9000))
	factory.spawn_volley(_sleepers()) # the maps are running
	await idle(3)
	var d := _sleepers(amount)
	d.transforms = range(amount).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(3000 + i, 0)))
	d.collision_layer = 256
	var seen := []
	await _at(args[0], func() -> void:
		factory.spawn_volley(d)
		seen.append(_shapes_near(Vector2(3050, 0), 256)))
	for frame in 12:
		await idle(1)
		if seen.size() > 0:
			seen.append(_shapes_near(Vector2(3050, 0), 256))
	assert_gt(seen.size(), 3, "%s: spawned" % [args])
	assert_eq(seen.max(), 0, "%s: never in the space: %s" % [args, seen])
	assert_eq(_stats()["asleep"], 8 + amount, "asleep")


## ... and the ones on a target hit it in the same frame as ever.
func test_new_bullets_on_a_target_hit_at_once(args: Array = use_parameters(_moments_cold_and_pooled())) -> void:
	_log_hits(factory)
	_log_hits(plain)
	_circle_at(Vector2(500, 0), 4, 20.0)
	var d := _sleepers(3)
	d.transforms = [Transform2D(0.0, Vector2(490, 0)), Transform2D(0.0, Vector2(500, 28)), Transform2D(0.0, Vector2(900, 200))]
	if args[1]: # the same volleys, back from the pool
		_spawn_twins(d, 1)
		await idle(3)
		factory.clear_active_bullets()
		plain.clear_active_bullets()
		await idle(3)
		hits[factory].clear()
		hits[plain].clear()
	await _at(args[0], func() -> void: _spawn_twins(d, 2))
	for frame in 12:
		await idle(1)
		assert_eq(hits[factory], hits[plain].filter(func(t: String) -> bool: return t.contains("volley 2")), "%s, frame %d" % [args, frame])
	assert_has(hits[factory], "area_entered volley 2 bullet 0 Target0", "hit")


func _moments_cold_and_pooled() -> Array:
	var out := []
	for moment: String in MOMENTS:
		out.append([moment, false])
		out.append([moment, true])
	return out


## Godot's broadphase aborts the game on this many shapes on one thin ring.
func test_a_cluster_godot_cannot_hold_costs_nothing() -> void:
	factory.collision_culling_min_bullets = 1000
	factory.debug_set_collision_culling_always(false)
	for k in 3:
		var d := H.make_volley_data(20000, 60.0, 5.0)
		d.transforms = range(20000).map(func(i: int) -> Transform2D: return Transform2D(TAU * i / 20000.0, Vector2.from_angle(TAU * i / 20000.0) * (150.0 + 0.05 * k)))
		d.collision_shape = H.make_circle_shape(6.0)
		factory.spawn_volley(d)
	await idle(3)
	assert_eq(_stats()["asleep"], 60000, "all of them asleep")


func test_a_volley_reused_from_the_pool_starts_from_scratch() -> void:
	_log_hits(factory)
	var first := factory.spawn_volley(_sleepers())
	await idle(10)
	assert_eq(_stats()["asleep"], 8, "asleep")
	factory.clear_active_bullets()
	_circle_at(Vector2(60, 20), 4, 20.0)
	var d := _sleepers()
	d.transforms = range(8).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(30.0 * i, 0.0)))
	var second := factory.spawn_volley(d)
	assert_eq(second, first, "the pooled volley")
	await idle(20)
	assert_gt(hits[factory].size(), 0, "its new life hits what is near")
	for i in 8:
		assert_almost_eq(second.debug_get_bullet_shape_transform(i).origin, second.get_bullet_transform(i).origin, Vector2(0.01, 0.01), "bullet %d's hitbox sits on it" % i)


func test_more_masks_than_maps_and_bullets_far_apart() -> void:
	_log_hits(factory)
	_log_hits(plain)
	for k in 12:
		_circle_at(Vector2(300, 200 * k), 1 << k, 20.0)
		var d := _sleepers(2)
		d.collision_mask = 1 << k
		d.transforms = [Transform2D(0.0, Vector2(150, 200 * k)), Transform2D(0.0, Vector2(1.0e7 * k, -1.0e6))]
		_spawn_twins(d, k)
	await idle(150)
	assert_eq(hits[plain].size(), 12, "one hit per mask")
	assert_eq(hits[factory], hits[plain], "the same")
	assert_lte((_stats()["maps"] as Array).size(), 8, "the masks past eight share a map")


func test_a_factory_moved_to_another_world_culls_there() -> void:
	_log_hits(factory)
	factory.spawn_volley(_sleepers())
	await idle(10)
	move_to_own_world(factory)
	await idle(4)
	var there := Area2D.new()
	there.collision_layer = 4
	there.position = Vector2(300, -600)
	var cs := CollisionShape2D.new()
	cs.shape = H.make_circle_shape(20.0)
	there.add_child(cs)
	factory.get_parent().add_child(there)
	await idle(200)
	assert_eq(hits[factory].size(), 8, "every bullet hits the target of the new world")


func test_it_rests_where_it_does_not_pay_and_below_the_bullet_count() -> void:
	factory.debug_set_collision_culling_always(false)
	_log_hits(factory)
	for i in 40: # targets everywhere: no bullet could sleep
		_circle_at(Vector2(20.0 * i, -600.0 + 20.0 * (i % 3)), 4, 60.0)
	factory.spawn_volley(_sleepers(4))
	await idle(40)
	assert_true(_stats()["resting"], "nothing sleeps: it stops measuring for a while")
	assert_eq([_stats()["asleep"], _stats()["queries"]], [0, 0], "and costs nothing")
	factory.debug_set_collision_culling_always(true)
	factory.collision_culling_min_bullets = 5
	await idle(3)
	assert_false(_stats()["running"], "4 bullets are below the minimum")
	factory.spawn_volley(_sleepers(1))
	await idle(3)
	assert_true(_stats()["running"], "5 are not")


func test_the_settings_refuse_bad_values() -> void:
	var f := BulletFactory2D.new()
	add(f)
	assert_eq([f.collision_culling_min_bullets, f.collision_culling_margin], [1000, 64.0], "defaults")
	f.collision_culling_min_bullets = -1
	expect_error_sequence(["BulletFactory2D: collision_culling_min_bullets must be >= 0, keeping the old value."])
	for bad: float in [NAN, INF, -1.0, 1e300]:
		f.collision_culling_margin = bad
		expect_error_sequence(["BulletFactory2D: collision_culling_margin must be a finite number >= 0, keeping the old value."])
	assert_eq([f.collision_culling_min_bullets, f.collision_culling_margin], [1000, 64.0], "kept")


## Out of the box: a crowd of bullets over empty ground sleeps, a few do not
## (there is nothing to save).
func test_a_factory_culls_by_default_once_there_are_many_bullets() -> void:
	var fresh := BulletFactory2D.new()
	assert_true(fresh.collision_culling_enabled, "on")
	assert_eq(fresh.collision_culling_min_bullets, 1000, "from a thousand on")
	add(fresh)
	await idle()
	var few: BulletVolley2D = fresh.spawn_volley(H.make_volley_data(600, 10.0, 60.0))
	await idle(4)
	assert_eq(int(_stats(fresh).asleep), 0, "600 bullets keep their hitboxes")
	fresh.spawn_volley(H.make_volley_data(600, 10.0, 60.0))
	await idle(4)
	assert_eq(int(_stats(fresh).asleep), 1200, "1200 over empty ground sleep")
	watch_signals(fresh)
	make_area(few.get_bullet_transform(0).origin, Vector2(6, 6), 8)
	await idle(4)
	assert_signal_emit_count(fresh, "area_entered", 2, "one bullet of each volley hits what appears on them")


func test_culling_paints_rotated_non_uniform_circle_reach() -> void:
	var target := Area2D.new()
	target.collision_layer = 2
	var cs := CollisionShape2D.new()
	cs.shape = H.make_circle_shape(200.0)
	target.add_child(cs)
	target.scale = Vector2(2.0, 1.0)
	target.rotation = PI * 0.25
	add(target)

	var plain := BulletFactory2D.new()
	plain.collision_culling_enabled = false
	add(plain)
	var culled := BulletFactory2D.new()
	culled.collision_culling_enabled = true
	culled.collision_culling_min_bullets = 10
	culled.collision_culling_margin = 0.0
	add(culled)

	var hits := { plain: 0, culled: 0 }
	plain.area_entered.connect(func(_a: Area2D, _v: BulletVolley2D, _i: int) -> void: hits[plain] += 1)
	culled.area_entered.connect(func(_a: Area2D, _v: BulletVolley2D, _i: int) -> void: hits[culled] += 1)

	var xfs: Array[Transform2D] = [Transform2D(0.0, Vector2(340.0, 140.0))]
	for i in 60:
		xfs.append(Transform2D(0.0, Vector2(2000.0 + i * 20.0, 2000.0)))
	var d := H.make_volley_data(xfs.size(), 0.0, 2.0)
	d.collision_mask = 2
	d.collision_shape = H.make_circle_shape(1.0)
	d.transforms = xfs
	plain.spawn_volley(d)
	culled.spawn_volley(d)
	await idle(4)
	assert_eq(hits[plain], 1, "uncullled Godot physics hits at (340, 140)")
	assert_eq(hits[culled], 1, "culled factory also wakes and hits at (340, 140)")


func test_culling_matches_plain_on_randomized_round_and_capsule_targets() -> void:
	var rng := RandomNumberGenerator.new()
	rng.seed = 20261230
	factory.collision_culling_margin = 0.0
	_log_hits(factory)
	_log_hits(plain)
	for i in 200:
		var target := Area2D.new()
		target.name = "RandTarget%d" % i
		target.collision_layer = 4
		target.position = Vector2((i % 20) * 160.0 - 1520.0, int(i / 20) * 160.0 - 720.0)
		target.rotation = rng.randf_range(-PI, PI)
		var sx := rng.randf_range(0.4, 2.8) * (-1.0 if rng.randf() < 0.25 else 1.0)
		var sy := rng.randf_range(0.4, 2.8) * (-1.0 if rng.randf() < 0.25 else 1.0)
		target.scale = Vector2(sx, sy)
		target.skew = rng.randf_range(-0.6, 0.6) if (i % 3 == 0) else 0.0
		var cs := CollisionShape2D.new()
		if i % 2 == 0:
			cs.shape = H.make_circle_shape(rng.randf_range(8.0, 28.0))
		else:
			var cap := CapsuleShape2D.new()
			cap.radius = rng.randf_range(6.0, 18.0)
			cap.height = cap.radius * 2.0 + rng.randf_range(0.0, 40.0)
			cs.shape = cap
		target.add_child(cs)
		add(target)

	var shapes: Array[Shape2D] = []
	shapes.append(H.make_circle_shape(10.0))
	var rect := RectangleShape2D.new()
	rect.size = Vector2(26.0, 12.0)
	shapes.append(rect)
	var bcap := CapsuleShape2D.new()
	bcap.radius = 8.0
	bcap.height = 30.0
	shapes.append(bcap)

	for s_idx in shapes.size():
		var xfs: Array[Transform2D] = []
		for j in 200:
			var origin := Vector2((j % 20) * 160.0 - 1520.0 + rng.randf_range(-70.0, 70.0), int(j / 20) * 160.0 - 720.0 + rng.randf_range(-70.0, 70.0))
			xfs.append(Transform2D(rng.randf_range(-PI, PI), origin))
		var d := H.make_volley_data(xfs.size(), 180.0, 3.0)
		d.transforms = xfs
		d.collision_shape = shapes[s_idx]
		d.collision_mask = 4
		d.bullet_max_collision_count = 0
		_spawn_twins(d, 100 + s_idx)

	await idle(12)
	assert_gt(hits[plain].size(), 50, "randomized bullets hit many targets")
	assert_eq(hits[factory], hits[plain], "culled and plain report the exact same hits on 200 transformed round/capsule targets")


