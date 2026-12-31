extends BlastTest
## Seeded chaos: a battlefield of spawners that share one factory, one pool
## and the same flock / graze / sound / split Resources fire thousands of
## bullets through REAL physics (walls that kill and walls that bounce,
## graze and homing targets), while the run frees, re-creates, reparents and
## re-times spawners (every orphan policy), edits the shared Resources in
## flight, clears, resets and frees bullets, converts them to pickups,
## pre-populates the pool, pauses the factory and frees targets, and the
## signal handlers do the same from INSIDE the sweep (queue_free, the
## *_deferred twins, disables, spawns, release-build frees of the emitter
## through debug_free_like_release, hostile but legal values on bullets in
## flight; spawners travel paths whose movement handlers stop, seek, reverse
## and restart them). Every operation is legal: the run
## must print no error at all, and after every step the books balance
## (debug_assert_no_dangling), every live bullet is finite and every
## MixLedger rule holds (common/mix_ledger.gd: one death per bullet life,
## every sound offer, effect and signal names a live bullet of its life).
## The bullets also carry speed / rotation / direction curves, rotation
## data, multi-frame animations, every effect trigger and trails; spawners
## telegraph, spin, randomize and offset their muzzle; operations teleport
## bullets, run pattern lists, strike lightning (chains, random shapes, from
## inside hits too), sweep beams many turns a second, switch continuous
## collision, give flying volleys movement patterns, put spawners under
## turrets (which pick by a hostile getter, and get freed with their guns), wake
## parked volleys and retarget.
## A failure names its seed and step; CHAOS_SEEDS=<n> (environment) runs n
## seeds instead of the default set (CHAOS_SEEDS=<a>,<b> runs exactly
## those), CHAOS_SKIP=<id,id,...> skips those
## _operate ids and CHAOS_SKIP_HANDLERS=1 keeps the handlers passive (to
## bisect a failure) (tools/run_sanitizer_tests.py runs it
## under AddressSanitizer: a write into freed memory passes every assert).
## run parts: 3 CHAOS_SEEDS DEFAULT_SEEDS
## (tools/run_tests.py runs a third of the seeds in each of three processes
## at once; --isolated and a CHAOS_SEEDS of your own run them all in one)
## own process: long

const DEFAULT_SEEDS := [1, 2, 3, 4, 5, 6]
const STEPS := 240
const MAX_SPAWNERS := 8
const TARGET_GROUP := &"chaos_targets"
## Warnings the run may legally cause (each is a documented one-time
## explanation, never a failure): orphaned hits nobody hears, empty homing
## or graze sources while targets are freed, the per-sweep children cap, the
## emitter queue cap (a storm of emitter bullets: the documented drop).
const WARNING_OK := ["no one", "orphan", "homing", "graze", "target", "split", "sound", "listener", "flock", "direction curve", "emitter_max_pending", "clash is empty", "clash_max_contacts", "emitter_spawner_path is empty", "formation_path does not point", "collector_path does not point", "escorts_spawner_path", "y_sort_bullets", "left the world box"] # (the last: a bullet at 3e38 px per second fires its emitter shot out there)

var rng := RandomNumberGenerator.new()
var spawners: Array = []
var volleys: Array = [] # every volley a signal handed out (validated before use)
var targets: Array = []
var world: Node2D
var other_parent: Node2D
var flock: BulletFlock2D
var clashes: Array = [] # shared BulletClash2D resources (edited live by op 48)
var zones: Array = []
var sound: BulletSoundData2D
var laser_sound: LaserSoundData2D
var chain: BulletSplitData2D
var datas: Array = []
var pickup: BulletPickupData2D
var shared_generator: Node2D # the generator two spawners share (op 30)
var probe_scene: PackedScene
var stats := {}
var skipped_ops: Array = []
var passive_handlers := false
var hostile_scene: PackedScene # an attachment whose _init runs _hostile()
var ledger: MixLedger
var extra_sounds: Array = []
var watched_animations := {} # volley id -> true (sprite_animation_finished connected)
var laser_spawners: Array = []
var lasers_seen: Array = [] # every laser fired (for the stale-handle writes)
var emitter_template: BulletSpawner2D # never emits itself: no emitter chain can loop
var upgrades: Array[BulletModifiers2D] = []
var laser_datas: Array = []
var formations: Array = []
var formation_rng := RandomNumberGenerator.new() # its own rolls: the other operations replay unchanged
var bullet_zones: Array = []
var zone_rng := RandomNumberGenerator.new() # the same
var storm_rng := RandomNumberGenerator.new() # the same
var at_the_limit := {} # life id -> true: bullets with an acceleration of 3e38
var looks: Array[BulletLook2D] = []
var look_rng := RandomNumberGenerator.new() # the same
var turrets: Array = []
var turret_rng := RandomNumberGenerator.new() # the same
var escort_rng := RandomNumberGenerator.new() # the same
var sort_rng := RandomNumberGenerator.new() # the same
var weapon_rng := RandomNumberGenerator.new() # the same
var combat_rng := RandomNumberGenerator.new()
var boxes: Array = []
var combat_busy := false
var actor_rng := RandomNumberGenerator.new() # the same
var cast: Array = [] # actors, players, waves and bars
var actors_busy := false
var debug_rng := RandomNumberGenerator.new() # the same
var sorted_world: Node2D
var escort_settings: Array = []

## User code the plugin runs outside its signals: a bouncing wall's _get
## (read in the physics flush and in the drain), a target's get_velocity
## (read by aimed patterns), an attachment scene's _init (read at every
## instantiate). Each calls `action`, which is _hostile().
const HOSTILE_WALL := """
extends StaticBody2D
var action: Callable
func _get(property: StringName) -> Variant:
	if action.is_valid() and (property == &"linear_velocity" or property == &"collision_layer"):
		action.call()
	return null
"""
const HOSTILE_TARGET := """
extends Node2D
var action: Callable
func get_velocity() -> Vector2:
	if action.is_valid():
		action.call()
	return Vector2(40, -20)
var health: float:
	get:
		if action.is_valid():
			action.call()
		return position.x
"""
const HOSTILE_ATTACHMENT := """
extends BulletAttachment2D
func _init() -> void:
	var cb: Callable = Engine.get_meta(&"bb_chaos_init", Callable())
	if cb.is_valid():
		cb.call()
"""


func _seeds() -> Array:
	var n := OS.get_environment("CHAOS_SEEDS")
	if n.is_valid_int() and int(n) > 0:
		return range(1, int(n) + 1)
	if n.contains(","):
		return Array(n.split(",", false)).map(func(x): return int(x))
	return DEFAULT_SEEDS


func before_each() -> void:
	await super()
	spawners.clear()
	volleys.clear()
	targets.clear()
	datas.clear()
	zones.clear()
	turrets.clear()
	upgrades.clear() # a new gun shares the last one: never that of the seed before
	at_the_limit.clear()
	watched_animations.clear()
	skipped_ops = Array(OS.get_environment("CHAOS_SKIP").split(",", false)).map(func(x): return int(x))
	passive_handlers = OS.get_environment("CHAOS_SKIP_HANDLERS") == "1"
	stats = {"shots": 0, "frees": 0, "reparents": 0, "clears": 0, "resets": 0, "pickups": 0, "handler_actions": 0, "max_live": 0, "splits": 0, "grazes": 0, "hostile_actions": 0, "cadence_actions": 0, "lasers": 0, "laser_hits": 0, "emitters": 0, "clashes": 0, "clash_bombs": 0, "formation_signals": 0, "zone_signals": 0, "strikes": 0, "chained": 0, "turret_signals": 0}


## A spawn data template: `n` bullets of a random shape, features on by roll.
func _data(n: int) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, rng.randf_range(80.0, 400.0), rng.randf_range(0.5, 4.0))
	# One shared speed: the data is shared by spawners of any bullet count.
	d.shared_bullet_speed_data = d.all_bullet_speed_data[0]
	d.all_bullet_speed_data = []
	d.monitorable = true
	if n % 2 == 0:
		d.bullet_colors = PackedColorArray([Color(0.35, 0.6, 1.2, 0.5)])
		d.tile_bullet_colors = true
	d.set_collision_mask_from_array([3, 4])
	match rng.randi() % 3:
		0:
			d.collision_shape = H.make_circle_shape(rng.randf_range(2.0, 12.0))
		1:
			var r := RectangleShape2D.new()
			r.size = Vector2(rng.randf_range(2.0, 16.0), rng.randf_range(2.0, 16.0))
			d.collision_shape = r
		2:
			var c := CapsuleShape2D.new()
			c.radius = rng.randf_range(2.0, 6.0)
			c.height = c.radius * 2.0 + rng.randf_range(0.0, 10.0)
			d.collision_shape = c
	d.bullet_max_collision_count = rng.randi_range(0, 3)
	if rng.randf() < 0.4:
		d.set_bounce_mask_from_array([4])
		d.bounce_mode = ((rng.randi() % 2) as BulletVolleyData2D.BounceMode)
		d.bounce_rotate_texture = rng.randf() < 0.7
		d.bounce_rotation_smooth = [0.0, 0.0, 0.2][rng.randi() % 3]
	if rng.randf() < 0.15:
		# Direction curves mirror with every bounce (BounceFrame2D).
		var curves := BulletCurvesData2D.new()
		curves.x_direction_curve = H.make_flat_curve(rng.randf_range(-1.0, 1.0))
		curves.x_direction_use_unit_curve = false
		curves.x_direction_curve_mode = ((rng.randi() % 2) as BulletCurvesData2D.DirectionCurveMode)
		d.shared_bullet_curves_data = curves
		d.bounce_max_count = rng.randi_range(0, 4)
	if rng.randf() < 0.3:
		d.gravity = Vector2(0, rng.randf_range(-200.0, 200.0))
	if rng.randf() < 0.3:
		var w := BulletWobbleData2D.new()
		w.enabled = true
		w.amplitude = rng.randf_range(1.0, 40.0)
		w.frequency_hz = rng.randf_range(0.5, 6.0)
		d.shared_bullet_wobble_data = w
	if rng.randf() < 0.4:
		# Any one-shot trigger, and trails (trigger 0).
		var layers: Array = []
		for k in rng.randi_range(1, 3):
			layers.append(H.make_effect_layer(rng.randi() % 9))
		d.effect_layers = layers
	if rng.randf() < 0.2:
		var curves: BulletCurvesData2D = d.shared_bullet_curves_data if d.shared_bullet_curves_data != null else BulletCurvesData2D.new()
		var speed_curve := Curve.new()
		speed_curve.min_value = 0.0
		speed_curve.max_value = 1000.0
		speed_curve.add_point(Vector2(0, rng.randf_range(20.0, 300.0)))
		speed_curve.add_point(Vector2(1, rng.randf_range(20.0, 600.0)))
		curves.movement_speed_curve = speed_curve
		curves.movement_use_unit_curve = rng.randf() < 0.5
		if rng.randf() < 0.5:
			curves.rotation_speed_curve = H.make_flat_curve(rng.randf_range(-6.0, 6.0))
			curves.rotation_use_unit_curve = false
		d.shared_bullet_curves_data = curves
	if rng.randf() < 0.2:
		d.shared_bullet_rotation_data = H.make_rotation(rng.randf_range(-6.0, 6.0), 8.0)
		d.adjust_direction_based_on_rotation = rng.randf() < 0.5
	if rng.randf() < 0.2:
		d.sprite_frames = H.make_effect_frames(rng.randi_range(2, 5), rng.randf_range(8.0, 30.0)) # plays once, then finishes
	if rng.randf() < 0.15:
		d.texture_rotation_radians = rng.randf_range(-PI, PI)
	if rng.randf() < 0.25:
		d.shared_bullet_attachment = make_probe_scene() if rng.randf() < 0.5 or hostile_scene == null else hostile_scene
	d.is_life_time_over_signal_enabled = rng.randf() < 0.5
	return d


## Laser data of every type (walls on the bouncing layer, targets on the
## killing walls) and the emitter template (never an emitter itself).
func _build_lasers() -> void:
	laser_datas.clear()
	laser_spawners.clear()
	lasers_seen.clear()
	for preset in [LaserData2D.PRESET_INSTANT_BEAM, LaserData2D.PRESET_CHARGED_SWEEP, LaserData2D.PRESET_WALL_BEAM, LaserData2D.PRESET_REFLECTING_BEAM, LaserData2D.PRESET_BOLT, LaserData2D.PRESET_HOMING_CURVY, LaserData2D.PRESET_LOCK_ON]:
		var d := LaserData2D.create_preset(preset)
		d.collision_mask = 4
		if d.wall_mask != 0:
			d.wall_mask = 8
		d.active_sec = minf(d.active_sec, 0.6)
		d.hit_interval_sec = 0.1 if d.type == LaserData2D.LASER_BEAM else d.hit_interval_sec
		# Looks on their own canvas items, one-shot effects on laser events,
		# bolts that may ignore the despawn bounds.
		for slot in 5:
			if rng.randf() < 0.5:
				d.set_look(slot, _chaos_look())
		var effects: Array = []
		for k in rng.randi_range(0, 2):
			var e := LaserEffectData2D.new()
			e.trigger = (rng.randi_range(LaserEffectData2D.LASER_EFFECT_ON_CHARGE, LaserEffectData2D.LASER_EFFECT_ON_DESPAWN) as LaserEffectData2D.LaserEffectTrigger)
			e.at = ((rng.randi() % 3) as LaserEffectData2D.EffectPoint)
			e.effect = H.make_effect_layer(EffectLayerData2D.EFFECT_ON_HIT, rng.randi_range(1, 3))
			effects.append(e)
		d.effects = effects
		d.ignore_despawn_bounds = rng.randf() < 0.2
		laser_datas.append(d)
	emitter_template = make_spawner(_data(3), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 3)
	emitter_template.name = "ChaosEmitterTemplate"
	ledger.watch_spawner(emitter_template) # first: before the chaos handlers
	_connect_handlers(emitter_template)
	factory.emitter_max_pending = 512 # bounded: a battlefield of emitters stays fast
	factory.clash_max_contacts = 20000 # and so does a pile of thousands


func _chaos_look() -> LaserSpriteLook2D:
	var look := LaserSpriteLook2D.new()
	look.frames = H.make_effect_frames(rng.randi_range(1, 3))
	look.z_index = rng.randi_range(-3, 3)
	look.scale = Vector2(rng.randf_range(0.5, 2.0), rng.randf_range(0.5, 2.0))
	look.offset = Vector2(rng.randf_range(-8, 8), rng.randf_range(-8, 8))
	look.speed_scale = rng.randf_range(0.0, 2.0)
	return look


func _build_world() -> void:
	world = Node2D.new()
	add(world)
	other_parent = Node2D.new()
	add(other_parent)
	# Killing walls (layer 3 = value 4) and bouncing walls (layer 4 = value 8) around the arena.
	hostile_scene = _hostile_attachment_scene()
	for k in 4:
		var angle := TAU * k / 4.0
		var wall := make_wall(Vector2.from_angle(angle) * 380.0, Vector2(40, 900), 4 if k % 2 == 0 else 8, 2)
		if k % 2 == 1: # the bouncing walls: their properties are read for the bounce
			wall.set_script(_script(HOSTILE_WALL))
			wall.action = _hostile
	for k in 6:
		_add_target()
	flock = H.make_flock(rng.randf_range(0.0, 10.0), rng.randf_range(0.0, 2.0), rng.randf_range(0.0, 2.0))
	clashes = []
	formations = []
	bullet_zones = []
	for k in 3:
		clashes.append(_chaos_clash())
	zones = [H.make_graze_zone([rng.randf_range(10.0, 60.0), rng.randf_range(60.0, 120.0)])]
	sound = H.make_sound([BulletSoundData2D.SOUND_ON_HIT, BulletSoundData2D.SOUND_ON_SPLIT, BulletSoundData2D.SOUND_ON_CLEAR, BulletSoundData2D.SOUND_ON_GRAZE][rng.randi() % 4], rng.randi_range(1, 6))
	laser_sound = H.make_laser_sound(rng.randi() % 14, rng.randi_range(1, 6))
	laser_sound.follow_beam = laser_sound.trigger == LaserSoundData2D.LASER_SOUND_ON_ACTIVE and rng.randf() < 0.5
	# More entries on other triggers (any of the 13, the flight hum followed).
	extra_sounds.clear()
	for k in rng.randi_range(0, 3):
		var s := H.make_sound(rng.randi() % 13, rng.randi_range(1, 4))
		s.follow_bullet = s.trigger == BulletSoundData2D.SOUND_ON_FLIGHT and rng.randf() < 0.5
		extra_sounds.append(s)
	var stage := BulletSplitStage2D.new()
	stage.count = rng.randi_range(1, 4)
	stage.split_on_hit = true
	stage.split_on_lifetime_over = rng.randf() < 0.8
	stage.split_on_bounce = rng.randf() < 0.3
	stage.split_on_graze = rng.randf() < 0.2
	stage.parent_survives = rng.randf() < 0.3
	stage.max_splits_per_bullet = rng.randi_range(1, 3)
	stage.child_data = _data(stage.count) if rng.randf() < 0.5 else null
	chain = BulletSplitData2D.new()
	chain.stages = [stage]
	chain.repeat_last_stage = rng.randf() < 0.3
	chain.max_depth = rng.randi_range(1, 3)
	for k in 6:
		datas.append(_data([1, 2, 4, 8, 16, 32, 64][rng.randi() % 7]))
	pickup = BulletPickupData2D.new()
	pickup.collect_on_collision = rng.randf() < 0.5
	probe_scene = make_probe_scene()
	factory.split_max_children_per_sweep = [0, 32, 256][rng.randi() % 3]


func _script(source: String) -> GDScript:
	var script := GDScript.new()
	script.source_code = source
	assert_eq(script.reload(), OK, "a hostile chaos script compiles")
	return script


func _hostile_attachment_scene() -> PackedScene:
	var node: Node = BulletAttachment2D.new()
	node.set_script(_script(HOSTILE_ATTACHMENT))
	var scene := PackedScene.new()
	scene.pack(node)
	node.free()
	return scene


## Runs inside user code the plugin calls outside its signals (see the
## HOSTILE_* scripts): frees, spawns or clears, rarely.
func _hostile() -> void:
	if passive_handlers or rng.randf() > 0.05:
		return
	stats["hostile_actions"] += 1
	var live := volleys.filter(func(v): return is_instance_valid(v) and not v.is_queued_for_deletion())
	match rng.randi() % 5:
		0:
			if not live.is_empty():
				live[rng.randi() % live.size()].queue_free()
		1:
			if not live.is_empty():
				BulletFactory2D.debug_free_like_release(live[rng.randi() % live.size()])
		2:
			if not datas.is_empty() and not factory.get_is_factory_busy(): # filling a pool reads looks: spawns are refused there
				factory.spawn_volley(datas[rng.randi() % datas.size()])
		3:
			var sp = _live_spawner()
			if sp != null and spawners.size() >= 3:
				BulletFactory2D.debug_free_like_release(sp)
		4:
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				if not v.is_pooled():
					v.clear_all_bullets()


func _add_target() -> void:
	var t := Node2D.new()
	t.set_script(_script(HOSTILE_TARGET))
	t.action = _hostile
	t.position = Vector2(rng.randf_range(-400, 400), rng.randf_range(-400, 400))
	world.add_child(t)
	t.add_to_group(TARGET_GROUP)
	targets.append(t)


func _add_spawner() -> void:
	var n := rng.randi_range(1, 64)
	var sources := [BulletSpawner2D.PATTERN_FROM_HELPER_RING, BulletSpawner2D.PATTERN_FROM_HELPER_SPIRAL, BulletSpawner2D.PATTERN_FROM_HELPER_FAN, BulletSpawner2D.PATTERN_FROM_HELPER_GRID]
	var data: BulletVolleyData2D = datas[rng.randi() % datas.size()] if rng.randf() < 0.7 else _data(n)
	var sp := make_spawner(data, sources[rng.randi() % sources.size()], n)
	sp.position = Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))
	sp.orphaned_volleys = ((rng.randi() % 4) as BulletSpawner2D.OrphanedVolleys)
	if rng.randf() < 0.5:
		sp.homing_enabled = true
		sp.homing_target_source = BulletSpawner2D.HOMING_SOURCE_NODE_GROUP
		sp.homing_node_group = TARGET_GROUP
		sp.homing_retarget_keeps_same_targets = n % 2 == 0 # no extra roll: seeds replay unchanged
	if rng.randf() < 0.4:
		sp.flock_enabled = true
		sp.flock = flock
	if rng.randf() < 0.4:
		sp.graze_enabled = true
		sp.graze_zones = zones
		sp.graze_node_group = TARGET_GROUP
	if rng.randf() < 0.3:
		sp.sound_enabled = true
		sp.sound_effects = [sound] + extra_sounds
	if rng.randf() < 0.7:
		sp.split_enabled = true
		sp.split_data = chain
	if rng.randf() < 0.3:
		sp.time_scale = [0.0, 0.5, 2.0][rng.randi() % 3]
	if rng.randf() < 0.4:
		sp.clash = clashes[rng.randi() % clashes.size()]
		sp.clash_enabled = true
	if rng.randf() < 0.3:
		sp.burst_enabled = true
		sp.burst_count = rng.randi_range(2, 4)
		sp.burst_interval_sec = 0.02
	if rng.randf() < 0.2:
		sp.telegraph_sec = rng.randf_range(0.0, 0.2)
		sp.telegraph_enabled = true
	if rng.randf() < 0.2:
		sp.spin_speed_deg_per_sec = rng.randf_range(-400.0, 400.0)
		sp.spin_enabled = true
	if rng.randf() < 0.2:
		_randomize(sp)
	if rng.randf() < 0.15:
		sp.spawn_position_offset = Vector2(rng.randf_range(-20, 20), rng.randf_range(-20, 20))
		sp.spawn_position_offset_space = ((rng.randi() % 2) as PatternSpawner2D.SpawnOffsetSpace)
	if n % 3 == 0: # no extra roll: seeds replay unchanged
		upgrades.append(_chaos_modifiers(n))
		sp.modifiers = upgrades.slice(-2) # shared with the spawner before
	if n % 4 == 0:
		_add_formation()
		sp.formation_path = sp.get_path_to(formations.back())
		sp.formation_fill_only = n % 8 == 0
	if rng.randf() < 0.3:
		sp.shoot_interval_sec = rng.randf_range(0.03, 0.3)
		sp.shooting_enabled = true
	ledger.watch_spawner(sp) # first: before the chaos handlers
	_connect_handlers(sp)
	spawners.append(sp)


func _add_formation() -> void:
	var f := make_formation(formation_rng.randi_range(1, 40), Vector2(formation_rng.randf_range(-300, 300), formation_rng.randf_range(-300, 300)))
	f.auto_launch = formation_rng.randi_range(0, 2) as BulletFormation2D.AutoLaunch
	f.auto_launch_interval_sec = 0.1
	f.return_after_sec = 0.3
	f.launch_target_group = TARGET_GROUP
	f.bullet_seated.connect(_formation_handler.bind(f).unbind(4))
	f.bullet_launched.connect(_formation_handler.bind(f).unbind(3))
	f.formation_filled.connect(_formation_handler.bind(f))
	f.formation_emptied.connect(_formation_handler.bind(f))
	formations.append(f)


func _formation_handler(f: Variant) -> void:
	stats["formation_signals"] += 1
	if formation_rng.randf() < 0.05 and not passive_handlers:
		match formation_rng.randi_range(0, 5):
			0: BulletFactory2D.debug_free_like_release(f)
			1: factory.clear_bullets_in_circle(f.global_position, 60.0)
			2: f.launch()
			3: f.release_all()
			4: factory.free_active_bullets_deferred()
			5: f.join(factory.spawn_volley(datas[formation_rng.randi() % datas.size()]))


## Enemies walk among the bullets, which are sorted with them by height: on and
## off, in a world that is moved, squashed, hidden, taken away.
func _operate_sorting() -> void:
	if not is_instance_valid(sorted_world):
		sorted_world = Node2D.new()
		sorted_world.y_sort_enabled = true
		add(sorted_world)
		factory.y_sort_root = factory.get_path_to(sorted_world)
		factory.y_sort_bullets = true
	match sort_rng.randi_range(0, 9):
		0, 1: factory.y_sort_bullets = not factory.y_sort_bullets
		2: factory.y_sort_step = [1.0, 3.0, 8.0, 200.0][sort_rng.randi() % 4]
		3: sorted_world.transform = Transform2D(sort_rng.randf_range(-PI, PI), Vector2(sort_rng.randf_range(0, 2), 1), 0.0, Vector2(sort_rng.randf_range(-900, 900), 40))
		4:
			var foe := Node2D.new()
			foe.position = Vector2(sort_rng.randf_range(-300, 300), sort_rng.randf_range(-300, 300))
			sorted_world.add_child(foe)
		5: sorted_world.visible = not sorted_world.visible
		6: (datas[sort_rng.randi() % datas.size()] as BulletVolleyData2D).y_sort_offset = sort_rng.randf_range(-50, 50)
		7: sorted_world.free()
		8: factory.y_sort_root = [NodePath(), NodePath("nobody"), factory.get_path_to(sorted_world)][sort_rng.randi() % 3]
		9:
			for v in volleys:
				if is_instance_valid(v) and not v.is_queued_for_deletion() and not v.is_pooled():
					v.visible = sort_rng.randf() < 0.8


## Somebody debugs the battle: everything the debugger shows on, off and
## changed, the mouse on bullets, a bullet followed, the debugger freed.
func _operate_debugger() -> void:
	match debug_rng.randi_range(0, 11):
		0, 1, 2: factory.is_debugger_enabled = not factory.is_debugger_enabled
		3: factory.debugger_draw_labels = not factory.debugger_draw_labels
		4: factory.debugger_motion_sec = [0.0, 0.1, 5.0, 1.0e30][debug_rng.randi() % 4]
		5: factory.debugger_draw_targets = not factory.debugger_draw_targets
		6: factory.debugger_draw_inactive = not factory.debugger_draw_inactive
		7: factory.debugger_draw_stats = not factory.debugger_draw_stats
		8: factory.debugger_mark_sec = [0.0, 0.3, 4.0][debug_rng.randi() % 3]
		9: factory.debugger_max_providers = debug_rng.randi_range(0, 6)
		10:
			var node := factory.find_child("BulletVolleysDebugger", true, false)
			if node != null:
				node.free()
		11: factory.debugger_text_size = debug_rng.randi_range(4, 40)
	if not factory.is_debugger_enabled:
		return
	_mouse_event(Vector2(debug_rng.randf_range(0, 1152), debug_rng.randf_range(0, 648)))
	for v in volleys:
		if is_instance_valid(v) and v is BulletVolley2D and debug_rng.randf() < 0.1:
			factory.debug_follow_bullet(v if debug_rng.randf() < 0.8 else null, 0)
			break
	stats["debugged"] = int(stats.get("debugged", 0)) + (factory.debug_get_debugger_layers().get("marks", []) as Array).size()


## Ready-made weapons change hands while they shoot, beams burn on, and laser
## bodies change their look and throw bursts.
func _operate_weapon() -> void:
	var guns := spawners.filter(func(s: Variant) -> bool: return is_instance_valid(s) and not s.is_queued_for_deletion())
	var beams := laser_spawners.filter(func(s: Variant) -> bool: return is_instance_valid(s) and not s.is_queued_for_deletion())
	var gun: BulletSpawner2D = null if guns.is_empty() else guns[weapon_rng.randi() % guns.size()]
	var beam: LaserSpawner2D = null if beams.is_empty() else beams[weapon_rng.randi() % beams.size()]
	var data: LaserData2D = laser_datas[weapon_rng.randi() % laser_datas.size()]
	match weapon_rng.randi_range(0, 9):
		0, 1:
			if gun != null:
				gun.homing_node_group = TARGET_GROUP
				gun.apply_weapon_preset(weapon_rng.randi_range(1, BulletSpawner2D.get_weapon_preset_names().size() - 1) as BulletSpawner2D.Weapon)
				stats["weapons"] = int(stats.get("weapons", 0)) + 1
		2:
			if gun != null:
				gun.restore_settings()
		3, 4:
			if beam != null:
				beam.apply_weapon_preset(weapon_rng.randi_range(1, LaserSpawner2D.get_weapon_preset_names().size() - 1) as LaserSpawner2D.Weapon)
				beam.set_shooting_enabled(true)
				stats["weapons"] = int(stats.get("weapons", 0)) + 1
		5:
			if beam != null:
				beam.restore_settings()
		6:
			if beam != null:
				beam.keep_burning = not beam.keep_burning
				beam.shoot_interval_sec = weapon_rng.randf_range(0.0, 0.3)
		7:
			if beam != null:
				beam.set_shooting_enabled(not beam.shooting_enabled)
		8:
			data.body_look = null if weapon_rng.randf() < 0.3 else LaserBodyLook2D.create_preset(weapon_rng.randi_range(1, 23) as LaserBodyLook2D.Preset)
			if data.body_look != null:
				data.body_look.changed.connect(_hostile)
		9:
			var e := LaserEffectData2D.new()
			e.trigger = weapon_rng.randi_range(LaserEffectData2D.LASER_EFFECT_ON_CHARGE, LaserEffectData2D.LASER_EFFECT_ON_DESPAWN) as LaserEffectData2D.LaserEffectTrigger
			e.at = weapon_rng.randi_range(0, 3) as LaserEffectData2D.EffectPoint
			e.burst = LookBurst2D.new()
			e.burst.layers = [LookParticles2D.new()]
			e.burst.changed.connect(_hostile)
			data.effects = [e]


## Half of what is fired wears a look; its `changed` runs user code whenever
## the plugin reads a look that was edited in place.
func _build_looks() -> void:
	looks.clear()
	for k in 5:
		var look := BulletLook2D.create_preset(look_rng.randi_range(1, 32) as BulletLook2D.Preset)
		var burst := LookBurst2D.new()
		burst.triggers = look_rng.randi() & 0x3FE
		burst.every_sec = [0.0, 0.05][k % 2]
		burst.layers = [look.layers[0], LookParticles2D.new()]
		burst.sound = sound if k == 0 else null
		look.bursts = look.bursts + [burst]
		look.changed.connect(_hostile)
		looks.append(look)
	for d in datas:
		if look_rng.randf() < 0.5:
			d.look = looks[look_rng.randi() % looks.size()]


## Everything a game does to a look, at an idle point.
func _operate_look() -> void:
	var look := looks[look_rng.randi() % looks.size()]
	var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
	match look_rng.randi_range(0, 8):
		0, 1, 2:
			if not live.is_empty():
				(live[look_rng.randi() % live.size()] as BulletVolley2D).set_look([look, look, null][look_rng.randi() % 3])
		3: look.apply_preset(look_rng.randi_range(1, 32) as BulletLook2D.Preset)
		4: look.layers.append(LookSatellites2D.new()) # in place: heard at the next shot
		5: look.bursts.append(LookBurst2D.new())
		6: factory.play_burst(look.bursts.back(), Vector2(look_rng.randf_range(-300, 300), 0.0))
		7:
			look.gradient = Gradient.new() if look.gradient == null else null
			look.gradient_mode = look_rng.randi_range(0, 3) as BulletLook2D.GradientMode
		8: look.recolor = not look.recolor


## Everything a game does to a formation, at an idle point.
func _operate_formation() -> void:
	formations = formations.filter(func(x: Variant) -> bool: return is_instance_valid(x) and not x.is_queued_for_deletion())
	if formations.is_empty():
		_add_formation()
	var f: BulletFormation2D = formations[formation_rng.randi() % formations.size()]
	var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
	var v: BulletVolley2D = null if live.is_empty() else live[formation_rng.randi() % live.size()]
	match formation_rng.randi_range(0, 11):
		0, 1, 2:
			if v != null:
				f.join(v)
		3: f.launch(formation_rng.randi_range(0, 5))
		4: f.recall()
		5: f.layout = formation_rng.randi_range(0, 5) as BulletFormation2D.Layout
		6: f.slot_count = formation_rng.randi_range(1, 60)
		7: f.position = Vector2(formation_rng.randf_range(-300, 300), formation_rng.randf_range(-300, 300))
		8: f.launch_aim = formation_rng.randi_range(0, 4) as BulletFormation2D.LaunchAim
		9:
			if v != null and v.get_formation() != null:
				v.leave_formation(-1)
		10: f.when_full = formation_rng.randi_range(0, 1) as BulletFormation2D.WhenFull
		11:
			for sp in spawners:
				if is_instance_valid(sp) and sp.get_formation() == f:
					sp.formation_path = ^""
			f.queue_free()


func _any_settings() -> BulletEscort2D:
	if escort_settings.size() < 3 or escort_rng.randf() < 0.1:
		var e := BulletEscort2D.new()
		_change_settings(e, 6)
		escort_settings.append(e)
	return escort_settings[escort_rng.randi() % escort_settings.size()]


func _change_settings(e: BulletEscort2D, times: int) -> void:
	for k in times:
		match escort_rng.randi_range(0, 13):
			0: e.spin_speed_degrees = escort_rng.randf_range(-900, 900)
			1: e.turn_with_leader = not e.turn_with_leader
			2: e.flatness = escort_rng.randf()
			3: e.pulse_amount = escort_rng.randf()
			4: e.facing = escort_rng.randi_range(0, 4) as BulletEscort2D.Facing
			5: e.travel_speed = [20.0, 400.0, 5000.0][escort_rng.randi() % 3]
			6: e.when_leader_ends = escort_rng.randi_range(0, 3) as BulletEscort2D.WhenLeaderEnds
			7: e.launch_after_sec = [0.0, 0.1][escort_rng.randi() % 2]
			8: e.hunt_group = [&"", TARGET_GROUP][escort_rng.randi() % 2]
			9: e.hunt_style = escort_rng.randi_range(0, 1) as BulletEscort2D.HuntStyle
			10: e.hunt_for_sec = [0.0, 0.1][escort_rng.randi() % 2]
			11: e.comes_back = not e.comes_back
			12: e.leash_range = [0.0, 80.0][escort_rng.randi() % 2]
			13: e.max_hunts = escort_rng.randi_range(0, 2)


## Everything a game does with escorts; `inside`: from a handler.
func _operate_escort(inside := false) -> void:
	var live := volleys.filter(func(v): return is_instance_valid(v) and not v.is_queued_for_deletion() and v.debug_get_life_state() == "active")
	if live.is_empty() or not is_instance_valid(factory):
		return
	var v: BulletVolley2D = live[escort_rng.randi() % live.size()]
	var lead: BulletVolley2D = live[escort_rng.randi() % live.size()]
	var i := escort_rng.randi() % v.get_amount_bullets()
	match escort_rng.randi_range(0, 9):
		0, 1, 2, 3:
			var above := lead
			while above != null and above != v:
				above = above.get_escorted_volley()
			if above == null and v.get_parent() == lead.get_parent() and lead.get_active_bullet_count() > 0:
				v.escort_bullets(lead, _any_settings())
				stats["escorts"] = int(stats.get("escorts", 0)) + 1
		4: v.leave_escort(i if escort_rng.randf() < 0.5 else -1)
		5: v.bullet_break_off(i, [null, Vector2(50, 50), _one_target()][escort_rng.randi() % 3])
		6: v.bullet_return_to_leader(i)
		7: _change_settings(_any_settings(), 1)
		8, 9:
			var alive := spawners.filter(func(x): return is_instance_valid(x) and not x.is_queued_for_deletion() and x.is_inside_tree())
			if alive.is_empty() or inside:
				return
			var sp: BulletSpawner2D = alive[escort_rng.randi() % alive.size()]
			var other: BulletSpawner2D = alive[escort_rng.randi() % alive.size()] # itself, a cycle: refused with one warning
			sp.escorts = _any_settings()
			sp.escorts_spawner_path = sp.get_path_to(other)
			# n escorts per bullet multiply: a crowded battlefield gets no more.
			sp.escorts_enabled = escort_rng.randf() < 0.6 and factory.get_active_bullet_count() < 15000
	if factory.get_active_bullet_count() > 30000:
		for sp: Variant in spawners:
			if is_instance_valid(sp):
				sp.escorts_enabled = false


func _one_target() -> Variant:
	var there := targets.filter(func(x): return is_instance_valid(x) and x.is_inside_tree() and not x.is_queued_for_deletion())
	return null if there.is_empty() else there[escort_rng.randi() % there.size()]


## A zone of any kind somewhere on the battlefield.
func _add_bullet_zone() -> void:
	var zone := make_zone(_zone_spot(), zone_rng.randf_range(5.0, 150.0), zone_rng.randi_range(0, 3) as BulletZone2D.Response)
	zone.pickup = BulletPickupData2D.new()
	zone.reflect_mode = zone_rng.randi_range(0, 3) as BulletZone2D.ReflectMode
	zone.capacity = zone_rng.randi_range(0, 40)
	zone.ends_lasers = zone_rng.randf() < 0.3
	if zone_rng.randf() < 0.4:
		zone.arc_degrees = zone_rng.randf_range(0, 360)
	if zone_rng.randf() < 0.4:
		zone.reflected_data = datas[zone_rng.randi() % datas.size()]
	zone.bullets_entered.connect(_zone_handler.bind(zone).unbind(3))
	zone.bullets_exited.connect(_zone_handler.bind(zone).unbind(2))
	zone.bullets_reflected.connect(_zone_handler.bind(zone).unbind(2))
	zone.used_up.connect(_zone_handler.bind(zone))
	bullet_zones.append(zone)


func _zone_spot() -> Vector2:
	return Vector2(zone_rng.randf_range(-300, 300), zone_rng.randf_range(-300, 300))


func _zone_handler(zone: Variant) -> void:
	stats["zone_signals"] += 1
	if zone_rng.randf() < 0.05 and not passive_handlers and is_instance_valid(zone):
		match zone_rng.randi_range(0, 8):
			0: BulletFactory2D.debug_free_like_release(zone)
			1: factory.clear_bullets_in_circle(zone.global_position, 80.0)
			2: zone.pulse()
			3: zone.refill()
			4: zone.enabled = not zone.enabled
			5: factory.free_active_bullets_deferred()
			6: factory.spawn_volley(datas[zone_rng.randi() % datas.size()])
			7: zone.response = zone_rng.randi_range(0, 3) as BulletZone2D.Response
			8: zone.reflected_data = null


## Everything a game does to a zone, at an idle point.
## Lightning, chains and strikes, and what is fast: beams that sweep turns a
## second, continuous collision switched in flight.
func _operate_storm() -> void:
	var d: LaserData2D = laser_datas[storm_rng.randi() % laser_datas.size()]
	match storm_rng.randi_range(0, 13):
		0, 1, 2: _strike()
		3: d.lightning = _chaos_lightning()
		4: d.lightning = null
		5:
			if d.lightning != null: # edited while it is drawn
				d.lightning.apply_shape_preset(storm_rng.randi_range(1, 6) as LaserLightning2D.ShapePreset)
				d.lightning.apply_color_preset(storm_rng.randi_range(1, 9) as LaserLightning2D.ColorPreset)
		6:
			d.chain_jumps = [0, 1, 3, 40][storm_rng.randi() % 4]
			d.chain_range = [0.0, 60.0, 250.0, 1.0e30][storm_rng.randi() % 4]
		7: d.pierce_limit = storm_rng.randi_range(0, 4)
		8: d.extend_speed = [0.0, 500.0, 1.0e7][storm_rng.randi() % 3]
		9:
			d.sweep_speed_degrees = [0.0, 90.0, 5000.0, -1.0e6][storm_rng.randi() % 4]
			d.sweep_arc_degrees = [0.0, 120.0][storm_rng.randi() % 2]
		10: (datas[storm_rng.randi() % datas.size()] as BulletVolleyData2D).continuous_collision = storm_rng.randf() < 0.5
		11:
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				live[storm_rng.randi() % live.size()].set_continuous_collision(storm_rng.randf() < 0.7)
		12:
			d.max_hits_per_beam = [1, 2, 32][storm_rng.randi() % 3]
			d.width = [0.01, 0.5, 20.0, 300.0][storm_rng.randi() % 4]
		13:
			for l in factory.get_active_lasers():
				if (l as LaserVolley2D).get_beam_count() > 0:
					var hits: Array = (l as LaserVolley2D).get_pierced_targets(0)
					stats["chained"] = maxi(stats["chained"], hits.size())
					var previous := -1 # Freed targets leave gaps until the next hit pass.
					for hit in hits:
						var order := (l as LaserVolley2D).get_hit_order(0, hit)
						assert_gt(order, previous, "seed %d: the order of the hits" % storm_rng.seed)
						previous = order


func _strike() -> void:
	stats["strikes"] += 1
	var ends := []
	for k in 2:
		var nodes := targets + spawners + volleys
		var node: Variant = nodes[storm_rng.randi() % nodes.size()] if not nodes.is_empty() else null
		if storm_rng.randf() < 0.5 or not is_instance_valid(node) or not node.is_inside_tree() or not node.global_position.is_finite():
			ends.append(Vector2(storm_rng.randf_range(-400, 400), storm_rng.randf_range(-400, 400)))
		else:
			ends.append(node)
	var data: LaserData2D = null
	if storm_rng.randf() < 0.7:
		data = laser_datas[storm_rng.randi() % laser_datas.size()]
		if data.type != LaserData2D.LASER_BEAM:
			data = null
	var l := factory.strike_lightning(ends[0], ends[1], data)
	if l != null:
		lasers_seen.append(l)


func _chaos_lightning() -> LaserLightning2D:
	var l := LaserLightning2D.create(storm_rng.randi_range(1, 9) as LaserLightning2D.ColorPreset, storm_rng.randi_range(1, 6) as LaserLightning2D.ShapePreset)
	l.keep_body = storm_rng.randf() < 0.3
	if storm_rng.randf() < 0.3:
		l.bend_length = [1.0, 3.0, 5000.0][storm_rng.randi() % 3]
	return l


func _turret_spot() -> Vector2:
	return Vector2(turret_rng.randf_range(-300, 300), turret_rng.randf_range(-300, 300))


func _add_turret() -> void:
	var turret := BulletTurret2D.new()
	turret.target_group = TARGET_GROUP
	turret.pick = turret_rng.randi_range(0, 5) as BulletTurret2D.Pick
	turret.pick_property = "health"
	turret.keep_target = turret_rng.randf() < 0.5
	turret.lead_target = turret_rng.randf() < 0.5
	turret.search_interval_sec = [0.0, 0.1][turret_rng.randi() % 2]
	turret.max_range = [0.0, 250.0][turret_rng.randi() % 2]
	turret.wall_mask = [0, 0xFFFF][turret_rng.randi() % 2]
	turret.position = _turret_spot()
	world.add_child(turret)
	for sig: String in ["target_changed", "locked_on"]:
		turret.connect(sig, func(_target: Node2D) -> void:
			stats["turret_signals"] += 1
			_turret_handler(turret))
	turrets.append(turret)


func _turret_handler(turret: Variant) -> void:
	if turret_rng.randf() < 0.05 and not passive_handlers and is_instance_valid(turret):
		match turret_rng.randi_range(0, 5):
			0: turret.queue_free()
			1: BulletFactory2D.debug_free_like_release(turret)
			2: turret.enabled = false
			3: turret.focus(_turret_spot())
			4: factory.free_active_bullets_deferred()
			5: _hostile()


func _operate_turret() -> void:
	turrets = turrets.filter(func(x: Variant) -> bool: return is_instance_valid(x) and not x.is_queued_for_deletion())
	if turrets.size() < 3:
		_add_turret()
	var turret: BulletTurret2D = turrets[turret_rng.randi() % turrets.size()]
	var guns := (spawners + laser_spawners).filter(func(s: Variant) -> bool: return is_instance_valid(s) and not s.is_queued_for_deletion())
	match turret_rng.randi_range(0, 11):
		0, 1, 2, 3:
			if not guns.is_empty():
				var gun: PatternSpawner2D = guns[turret_rng.randi() % guns.size()]
				gun.reparent(turret if gun.get_parent() != turret else self, false)
				if gun is LaserSpawner2D:
					gun.laser_target_source = [LaserSpawner2D.LASER_TARGET_TURRET, LaserSpawner2D.LASER_TARGET_NODE_GROUP][turret_rng.randi() % 2]
				elif turret_rng.randf() < 0.3:
					gun.homing_target_source = BulletSpawner2D.HOMING_SOURCE_TURRET
		4: turret.position = _turret_spot()
		# Never 0: whatever Godot places under such a parent lands millions of px away once it grows again.
		5: turret.scale = [Vector2.ONE, Vector2(-1, 1), Vector2(0.5, 3), Vector2(2, 0.5)][turret_rng.randi() % 4]
		6: turret.arc_degrees = [0.0, 45.0, 270.0, 360.0][turret_rng.randi() % 4]
		7: turret.enabled = not turret.enabled
		8:
			var t: Variant = _live_target()
			turret.focus([t, _turret_spot(), null][turret_rng.randi() % 3])
		9: turret.target_source = turret_rng.randi_range(0, 2) as BulletTurret2D.TargetSource
		10: turret.guns_need_target = not turret.guns_need_target
		11: turret.free() # its guns go with it


func _operate_bullet_zone() -> void:
	bullet_zones = bullet_zones.filter(func(x: Variant) -> bool: return is_instance_valid(x) and not x.is_queued_for_deletion())
	if bullet_zones.size() < 3:
		_add_bullet_zone()
	var zone: BulletZone2D = bullet_zones[zone_rng.randi() % bullet_zones.size()]
	match zone_rng.randi_range(0, 14):
		0, 1: zone.position = _zone_spot() # sweeps the whole way
		2:
			zone.position = _zone_spot()
			zone.reset_sweep()
		3: zone.rotation = zone_rng.randf_range(-TAU, TAU)
		4: zone.scale = Vector2(zone_rng.randf_range(-2, 2), zone_rng.randf_range(0, 2))
		5: zone.shape = zone_rng.randi_range(0, 1) as BulletZone2D.Shape
		6: zone.inner_radius = zone_rng.randf_range(0.0, zone.radius * 1.2)
		7: zone.speed_scale = [0.0, 0.3, 1.0, 1.0, 4.0][zone_rng.randi() % 5]
		8:
			zone.pull = zone_rng.randf_range(-900, 900)
			zone.swirl = zone_rng.randf_range(-900, 900)
			zone.wind = _zone_spot()
		9: zone.pulse()
		10: zone.refill()
		11: zone.response = zone_rng.randi_range(0, 3) as BulletZone2D.Response
		12: zone.queue_free()
		13, 14: zone.arc_degrees = [0.0, 40.0, 120.0, 181.0, 300.0, 359.5, 360.0][zone_rng.randi() % 7]


## Upgrades read off `n`, some of them absurd.
func _chaos_modifiers(n: int) -> BulletModifiers2D:
	var m := BulletModifiers2D.new()
	m.extra_bullets = n % 9 - 2
	m.spread_scale = 0.5 + n % 4
	m.min_bullet_angle_degrees = 3.0 * (n % 5)
	m.fire_rate_scale = [0.5, 1.0, 3.0][n % 3]
	m.size_scale = [1.0, 0.25, 2.5, 1e4][n % 4]
	m.speed_scale = [1.0, 0.0001, 1.7][n % 3]
	m.life_time_scale = [1.0, 0.3, 1.5][n % 3]
	m.extra_hits = n % 5 - 1
	m.extra_bounces = n % 3
	m.bounce_mask = 8
	m.custom_data = Resource.new() if n % 2 == 0 else null
	return m


## The Randomization group, seeded or not.
func _randomize(sp: BulletSpawner2D) -> void:
	sp.bullet_scale_mode = ((rng.randi() % 3) as PatternSpawner2D.BulletScaleMode)
	sp.bullet_scale_min = rng.randf_range(0.3, 1.0)
	sp.bullet_scale_max = rng.randf_range(1.0, 2.5)
	sp.bullet_rotation_min_degrees = rng.randf_range(-45.0, 0.0)
	sp.bullet_rotation_max_degrees = rng.randf_range(0.0, 45.0)
	sp.bullet_position_jitter_max = rng.randf_range(0.0, 10.0)
	sp.bullet_speed_scale_min = rng.randf_range(0.5, 1.0)
	sp.bullet_speed_scale_max = rng.randf_range(1.0, 1.8)
	sp.bullet_random_seed = rng.randi_range(0, 3)


## Handlers run INSIDE the sweep: they only use what is legal there.
func _connect_handlers(emitter: Object) -> void:
	emitter.connect("body_entered", func(_b, v, i) -> void: _handler(v, i))
	emitter.connect("area_entered", func(_a, v, i) -> void: _handler(v, i))
	emitter.connect("life_time_over", func(v, _idx) -> void: _handler(v, -1))
	emitter.connect("bullet_split", func(_p, _c, children, _d) -> void:
		stats["splits"] += 1
		_handler(children, 0))
	emitter.connect("bullet_grazed", func(_t, v, i, _z, _r) -> void:
		stats["grazes"] += 1
		_handler(v, i))
	emitter.connect("bullet_clashed", func(v, i, _o, _oi, _at) -> void:
		stats["clashes"] += 1
		_handler(v, i))
	emitter.connect("escort_broke_away", func(v, _i, target) -> void: _escort_event(v, target))
	emitter.connect("escort_returned", func(v, _i) -> void: _escort_event(v, null))
	emitter.connect("escort_leader_lost", func(v, _i) -> void: _escort_event(v, null))
	if emitter.has_signal("volley_fired"):
		emitter.connect("volley_fired", func(v, _n) -> void:
			volleys.append(v)
			_watch_animation(v)
			_cadence_handler(emitter))
		emitter.connect("burst_shot_fired", func(_n, _m) -> void: _cadence_handler(emitter))


## A finished sprite animation acts like any other live event.
func _watch_animation(v: Object) -> void:
	if not is_instance_valid(v) or watched_animations.has(v.get_instance_id()):
		return
	watched_animations[v.get_instance_id()] = true
	v.connect("sprite_animation_finished", func(vv) -> void: _handler(vv, -1))


func _escort_event(v: BulletVolley2D, target: Node2D) -> void:
	stats["escort_events"] = int(stats.get("escort_events", 0)) + 1
	var roll := escort_rng.randf()
	if passive_handlers or roll > 0.15:
		return
	if roll < 0.01 and target != null:
		target.queue_free()
	elif roll < 0.02:
		v.queue_free()
	elif roll < 0.03:
		factory.clear_active_bullets()
	elif roll < 0.04 and v.get_escorted_volley() != null:
		v.get_escorted_volley().queue_free()
	else:
		_operate_escort(true)


# A private stream keeps the other operations replayable. Sweep handlers
# may queue a box for deletion. Only free it immediately outside the sweep.
func _operate_combat(inside := false) -> void:
	if not is_instance_valid(factory) or combat_busy:
		return
	combat_busy = true
	boxes = boxes.filter(func(b): return is_instance_valid(b) and not b.is_queued_for_deletion())
	var r := combat_rng
	var at := Vector2(r.randf_range(-120, 120), r.randf_range(-120, 120))
	var op := r.randi_range(0, 12)
	var status := BulletStatus2D.new()
	status.status_name = [&"ice", &"tar", &"burn"][r.randi() % 3]
	status.duration_sec = r.randf_range(0.02, 0.35)
	status.speed_scale = [0.0, 0.5, 2.0][r.randi() % 3]
	status.fire_rate_scale = status.speed_scale
	status.surface = BulletStatus2D.SURFACE_TINT
	if boxes.is_empty() or op == 0:
		var box := BulletHurtbox2D.new()
		box.position = at
		box.max_health = 8.0
		box.touched_without_damage = true
		box.collision_mask = 4
		box.collision_layer = 4
		box.on_death = BulletHurtbox2D.DEATH_NOTHING
		world.add_child(box)
		boxes.append(box)
	elif op <= 4:
		var box: BulletHurtbox2D = boxes[r.randi() % boxes.size()]
		match op:
			1: box.kill()
			2: box.revive()
			3: factory.give_status(box, status)
			4:
				if inside:
					box.queue_free()
				else:
					box.free()
	elif op <= 6:
		var nodes := targets.filter(func(x): return is_instance_valid(x) and x.is_inside_tree() and not x.is_queued_for_deletion())
		if not nodes.is_empty():
			var node: Node2D = nodes[r.randi() % nodes.size()]
			if op == 5:
				factory.give_status(node, status)
			else:
				factory.clear_status(node)
	elif op <= 8:
		var blast := BulletExplosion2D.new()
		blast.radius = 160.0
		blast.damage = 4.0
		blast.statuses = [status]
		blast.bullet_response = r.randi_range(0, 3) as BulletExplosion2D.BulletResponse
		blast.fragments = H.make_volley_data(1, 150.0, 0.4)
		blast.fragment_count = 3
		factory.explode(blast, at)
	elif op == 9:
		factory.give_status_in_circle(at, 120.0, status)
	else:
		var live := volleys.filter(func(v): return is_instance_valid(v) and not v.is_queued_for_deletion() and v.debug_get_life_state() == "active")
		if not live.is_empty():
			var v: BulletVolley2D = live[r.randi() % live.size()]
			var i := r.randi() % v.get_amount_bullets()
			if op == 10:
				v.bullet_clear_status(i)
			else:
				v.bullet_add_status(i, status)
	combat_busy = false


## An actor with two states, sometimes with a gun of the battlefield below one.
func _chaos_actor(r: RandomNumberGenerator) -> BulletActor2D:
	var actor := BulletActor2D.new()
	actor.position = Vector2(r.randf_range(-200, 200), r.randf_range(-200, 200))
	actor.max_health = 4.0
	actor.collision_layer = 4
	actor.guns_hit_layers = [0, 4][r.randi() % 2]
	actor.target_group = TARGET_GROUP
	actor.on_death = (r.randi() % 3) as BulletHurtbox2D.OnDeath
	actor.seed = 1 + r.randi() % 1000
	actor.time_scale = [0.0, 0.5, 1.0, 2.0][actor.seed % 4]
	actor.separation_radius = [0.0, 12.0, 32.0][actor.seed % 3]
	actor.separation_strength = float(actor.seed)
	for k in 2:
		var state := ActorState2D.new()
		state.name = ["Calm", "Rage"][k]
		state.move = (r.randi() % 10) as ActorState2D.Move
		state.duration_sec = r.randf_range(0.0, 0.2)
		state.begins_at_once_below_health = 0.5 * k
		state.guns_time_scale = [0.0, 1.0, 3.0][r.randi() % 3]
		actor.add_child(state)
	if r.randf() < 0.6:
		actor.add_child(BulletHealthBar.new())
	return actor


func _join_cast(node: Node) -> void:
	for sig in ["state_changed", "died", "respawned", "life_lost", "wave_started", "about_to_spawn", "enemy_spawned", "character_reused", "wave_cleared", "finished"]:
		if node.has_signal(sig):
			var args := 0
			for s in node.get_signal_list():
				if s.name == sig:
					args = s.args.size()
			var act := func() -> void:
				stats["cast_signals"] = int(stats.get("cast_signals", 0)) + 1
				if not passive_handlers and actor_rng.randf() < 0.15:
					_operate_actors(true)
			node.connect(sig, act.unbind(args) if args > 0 else act)
	cast.append(node)


## Actors, players, waves and bars: made, moved, killed, freed and restarted,
## from outside and from their own signals.
func _operate_actors(inside := false) -> void:
	if not is_instance_valid(factory) or not is_instance_valid(world) or actors_busy:
		return
	actors_busy = true
	cast = cast.filter(func(n): return is_instance_valid(n) and not n.is_queued_for_deletion())
	var r := actor_rng
	var op := r.randi_range(0, 13)
	if cast.size() < 3 or (op <= 3 and cast.size() < 14):
		match op % 4:
			0:
				var actor := _chaos_actor(r)
				_join_cast(actor)
				world.add_child(actor)
			1:
				var player := BulletPlayer2D.new()
				player.position = Vector2(r.randf_range(-200, 200), r.randf_range(-200, 200))
				player.max_health = 3.0
				player.collision_layer = 4
				player.respawn_sec = r.randf_range(0.0, 0.1)
				player.clears_bullets_on_respawn = r.randf() < 0.3
				player.aim = (r.randi() % 4) as BulletPlayer2D.Aim
				player.fire_mode = BulletPlayer2D.FIRE_ALWAYS
				_join_cast(player)
				world.add_child(player)
			2:
				var wave := BulletWave2D.new()
				for k in r.randi_range(0, 3):
					var foe := _chaos_actor(r)
					foe.name = "Foe%d" % k
					wave.add_child(foe)
				wave.starts = (r.randi() % 4) as BulletWave2D.Starts
				wave.spawn_place = (r.randi() % 4) as BulletWave2D.SpawnPlace
				wave.target_group = TARGET_GROUP
				wave.repeat = r.randi_range(0, 3)
				wave.next_repeat = (r.randi() % 2) as BulletWave2D.NextRepeat
				wave.repeat_delay_sec = r.randf_range(0.0, 0.1)
				wave.max_alive = r.randi_range(1, 6)
				wave.stagger_sec = [0.0, 0.05][r.randi() % 2]
				wave.spawn_warning_sec = [0.0, 0.03][r.randi() % 2]
				wave.seed = 1 + r.randi() % 1000
				wave.reuse_characters = wave.seed % 3 != 0
				wave.max_pooled_characters = wave.seed % 4
				if wave.seed % 2:
					wave.sends = BulletWave2D.SENDS_AT_RANDOM
					wave.weights = { "Foe0": 0.0, "Foe1": 2.0 }
				_join_cast(wave)
				world.add_child(wave)
			3:
				var bar := BulletHealthBar.new()
				_join_cast(bar)
				world.add_child(bar)
	else:
		var it: Node = cast[r.randi() % cast.size()]
		stats["cast"] = int(stats.get("cast", 0)) + 1
		if it is BulletHurtbox2D and op <= 9:
			match op:
				4: it.kill()
				5: it.revive()
				6: it.take_damage(r.randf_range(0.0, 5.0))
				7:
					if it is BulletActor2D:
						it.change_state([&"Calm", &"Rage"][r.randi() % 2])
				8, 9: # a gun of the battlefield moves in
					var guns := spawners.filter(func(g): return is_instance_valid(g) and not g.is_queued_for_deletion() and g.is_inside_tree())
					var home: Node = it.get_child(0) if it is BulletActor2D and it.get_child_count() > 0 and it.get_child(0) is ActorState2D else it
					if not inside and not guns.is_empty():
						guns[r.randi() % guns.size()].reparent(home, false)
						stats["cast_guns"] = int(stats.get("cast_guns", 0)) + 1
		elif it is BulletWave2D and op <= 10:
			match op:
				4, 5: it.start()
				6: it.stop()
				7, 8: it.restart()
				9:
					it.max_alive = r.randi_range(1, 6)
					it.weights[&"Foe0"] = float(it.max_alive)
				10:
					if it.get_child_count() > 0:
						var foe := it.get_child(r.randi() % it.get_child_count())
						if foe is BulletHurtbox2D:
							foe.kill()
		elif it is BulletHealthBar and op <= 11:
			it.watch(cast.filter(func(n): return n is BulletHurtbox2D).pop_back())
		elif op <= 11:
			if it.get_parent() == world and not inside:
				world.remove_child(it)
				world.add_child(it)
		elif inside or op == 12:
			it.queue_free()
		else:
			it.free()
	actors_busy = false


func _handler(v: Object, i: int) -> void:
	if not passive_handlers and combat_rng.randf() < 0.02:
		_operate_combat(true)
	if not is_instance_valid(v):
		return
	volleys.append(v)
	if rng.randf() > 0.08 or passive_handlers:
		return
	stats["handler_actions"] += 1
	var volley := v as BulletVolley2D
	match rng.randi() % 18:
		13:
			if not volley.is_pooled():
				volley.detach_from_spawner()
		14:
			if not volley.is_pooled():
				volley.set_time_scale([0.0, 0.5, 1.0, 2.5][rng.randi() % 4])
		15:
			# Homing by a handle from inside the sweep (picks from the next tick).
			if not volley.is_pooled():
				var handles := [BulletTargets2D.from_group(TARGET_GROUP), BulletTargets2D.from_mouse(), null]
				volley.homing_follow(handles[rng.randi() % handles.size()], rng.randf_range(0.0, 0.3), rng.randi() % 2)
		16:
			var sp = _live_spawner()
			if sp != null and volley.debug_get_life_state() == "active":
				sp.adopt_live_volley(volley)
		17:
			if not volley.is_pooled():
				var factor := rng.randf_range(0.5, 2.0)
				volley.all_bullets_scale_life_time(factor)
				if factor <= 1.0 or not at_the_limit.has(volley.get_life_id()): # more than float32 holds is refused loudly
					volley.all_bullets_scale_speed(factor)
		12:
			# A teleport from inside the sweep (no travel, no swept segment).
			if i >= 0 and i < volley.get_amount_bullets() and volley.is_bullet_status_enabled(i):
				volley.teleport_bullet(i, Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)))
		0:
			if i >= 0 and i < volley.get_amount_bullets():
				volley.disable_bullet(i)
		1:
			volley.queue_free()
		2:
			factory.clear_bullets_in_circle(Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)), rng.randf_range(10.0, 200.0))
		3:
			factory.spawn_volley(datas[rng.randi() % datas.size()])
		4:
			factory.free_active_bullets_deferred()
		5:
			var sp = _live_spawner()
			if sp != null:
				sp.queue_free()
		6:
			factory.reset_deferred()
		7:
			var t = _live_target()
			if t != null:
				t.queue_free()
		8:
			if i >= 0 and i < volley.get_amount_bullets() and volley.is_bullet_status_enabled(i):
				volley.split_bullet(i)
		9:
			# What free() does in an exported release game (no debug lock):
			# the volley may be the one emitting.
			BulletFactory2D.debug_free_like_release(volley)
		10:
			var sp = _live_spawner()
			if sp != null and spawners.size() >= 3: # keep the battlefield firing
				BulletFactory2D.debug_free_like_release(sp)
		11:
			# Hostile but legal values on a bullet in flight: it stays finite.
			if i >= 0 and i < volley.get_amount_bullets():
				volley.set_bullet_direction(i, Vector2(1e20, rng.randf_range(-1e20, 1e20)))
				volley.bullet_set_gravity(i, Vector2(0, 3e38))


## Inside a running shot or burst: handlers own the chain and the cadence.
func _cadence_handler(sp: BulletSpawner2D) -> void:
	if passive_handlers or not is_instance_valid(sp) or rng.randf() > 0.05:
		return
	stats["cadence_actions"] += 1
	match rng.randi() % 5:
		0:
			sp.burst_enabled = not sp.burst_enabled
		1:
			# A real chain only: in single-shot mode begin_burst fires at once,
			# a nested shot the docs say to defer (refused loudly).
			if sp.burst_enabled and sp.burst_count > 1:
				sp.begin_burst()
		2:
			sp.fire_n_volleys(rng.randi_range(1, 3))
		3:
			sp.reset_shooting()
		4:
			sp.burst_count = rng.randi_range(1, 4)


func _move_handler(sp: BulletSpawner2D) -> void:
	if not is_instance_valid(sp) or rng.randf() > 0.3:
		return
	match rng.randi() % 5:
		0:
			sp.movement_stop(rng.randf() < 0.5)
		1:
			sp.movement_seek(rng.randf())
		2:
			sp.movement_reverse()
		3:
			sp.movement_play()
		4:
			sp.movement_pause()


func _add_laser_spawner() -> void:
	var ls := LaserSpawner2D.new()
	ls.set_shooting_enabled(false)
	ls.laser_data = laser_datas[rng.randi() % laser_datas.size()]
	ls.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_RING
	ls.helper_bullets_amount = rng.randi_range(1, 6)
	ls.position = Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))
	ls.orphaned_lasers = ((rng.randi() % 4) as LaserSpawner2D.OrphanedLasers)
	ls.inherit_movement_velocity = rng.randf() < 0.5
	match rng.randi() % 3:
		0:
			ls.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_GROUP
			ls.laser_target_group = TARGET_GROUP
		1:
			ls.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_NAME
			ls.laser_target_node_name = "a"
		2:
			ls.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_CHILDREN
			ls.laser_target_children_recursive = true
	ls.laser_retarget_interval_sec = rng.randf_range(0.0, 0.3)
	if rng.randf() < 0.4:
		ls.graze_enabled = true
		ls.graze_zones = zones
		ls.graze_node_group = TARGET_GROUP
	if rng.randf() < 0.3:
		ls.sound_enabled = true
		ls.sound_effects = [laser_sound]
	if rng.randf() < 0.4:
		ls.clash = clashes[rng.randi() % clashes.size()]
		ls.clash_enabled = true
	add(ls)
	if ls.laser_target_source == LaserSpawner2D.LASER_TARGET_NODE_CHILDREN:
		ls.laser_target_children_parent_path = ls.get_path_to(world)
	ls.set_bullet_factory(factory)
	ls.laser_fired.connect(func(l, _n) -> void: lasers_seen.append(l))
	_connect_laser_handlers(ls)
	ls.set_shooting_enabled(rng.randf() < 0.5)
	laser_spawners.append(ls)


## Laser signals act inside the sweep too (only what is legal there).
func _connect_laser_handlers(emitter: Object) -> void:
	emitter.connect("laser_hit", func(_t, l, _i, _p) -> void: _laser_handler(l))
	emitter.connect("laser_wall_hit", func(l, _i, _p, _n) -> void: _laser_handler(l))
	emitter.connect("laser_phase_changed", func(l, _p) -> void: _laser_handler(l))
	emitter.connect("laser_grazed", func(_t, l, _i, _z, _r) -> void: _laser_handler(l))
	emitter.connect("laser_pierce_started", func(_t, l, _i, _p) -> void: _laser_handler(l))
	emitter.connect("laser_finished", func(l) -> void: _laser_handler(l))
	emitter.connect("laser_despawned", func(l, _i, _p) -> void: _laser_handler(l))


func _laser_handler(l: Object) -> void:
	stats["laser_hits"] += 1
	if not passive_handlers and storm_rng.randf() < 0.02:
		_strike()
	if passive_handlers or rng.randf() > 0.05 or not is_instance_valid(l):
		return
	stats["handler_actions"] += 1
	var laser := l as LaserVolley2D
	if laser.is_pooled():
		return
	match rng.randi() % 20:
		14:
			laser.detach_from_spawner()
		15:
			laser.set_time_scale(rng.randf_range(0.0, 3.0))
		16:
			laser.track(BulletTargets2D.from_group(TARGET_GROUP) if rng.randf() < 0.7 else null, rng.randf_range(0.0, 0.3))
		17:
			laser_spawners = laser_spawners.filter(func(x): return is_instance_valid(x) and not x.is_queued_for_deletion())
			if not laser_spawners.is_empty():
				laser_spawners[rng.randi() % laser_spawners.size()].adopt_live_laser(laser)
		18:
			var look: LaserSpriteLook2D = laser.get_laser_data().get_look(rng.randi() % 5)
			if look != null:
				look.z_index = rng.randi_range(-5, 5)
				look.visible = rng.randf() < 0.8
			else:
				laser.get_laser_data().set_look(rng.randi() % 5, _chaos_look())
		19:
			var d: LaserData2D = laser.get_laser_data()
			if not d.effects.is_empty():
				(d.effects[0] as LaserEffectData2D).trigger = (rng.randi_range(LaserEffectData2D.LASER_EFFECT_ON_CHARGE, LaserEffectData2D.LASER_EFFECT_ON_DESPAWN) as LaserEffectData2D.LaserEffectTrigger)
		0:
			laser.end_laser(rng.randf() < 0.5)
		1:
			laser.queue_free()
		2:
			factory.clear_active_lasers()
		3:
			var beams: Array[Transform2D] = [Transform2D(rng.randf() * TAU, Vector2(rng.randf_range(-200, 200), rng.randf_range(-200, 200)))]
			factory.spawn_laser(laser_datas[rng.randi() % laser_datas.size()], beams)
		4:
			if laser.get_beam_count() > 0:
				laser.set_beam_angle(0, rng.randf() * TAU)
		5:
			factory.spawn_volley(datas[rng.randi() % datas.size()])
		6:
			laser.graze_clear()
		7:
			laser.graze_set_zones(zones, TARGET_GROUP)
		8:
			factory.end_lasers_in_circle(Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)), rng.randf_range(10, 200), rng.randf() < 0.5)
		9:
			laser.set_custom_data({"hits": rng.randi()})
		10:
			var owner_node = laser.get_owner_spawner()
			if owner_node != null:
				owner_node.teleport(Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)), rng.randf() < 0.5)
		11:
			var owner_node = laser.get_owner_spawner()
			if owner_node is LaserSpawner2D:
				owner_node.graze_enabled = rng.randf() < 0.5
				owner_node.apply_to_live_lasers()
		12:
			if rng.randf() < 0.5:
				factory.populate_lasers_pool_deferred(rng.randi_range(1, 6), 2)
			else:
				factory.free_lasers_pool_deferred()
		13:
			var d: LaserData2D = laser.get_laser_data()
			match rng.randi() % 3:
				0:
					d.reflections = rng.randi_range(0, 4)
				1:
					d.length = rng.randf_range(5.0, 900.0)
				2:
					d.hit_interval_sec = rng.randf_range(0.0, 0.2)


func _live_spawner():
	spawners = spawners.filter(func(s): return is_instance_valid(s) and not s.is_queued_for_deletion())
	return null if spawners.is_empty() else spawners[rng.randi() % spawners.size()]


func _live_target():
	targets = targets.filter(func(t): return is_instance_valid(t) and not t.is_queued_for_deletion())
	return null if targets.is_empty() else targets[rng.randi() % targets.size()]


## One operation from an idle point (structural calls allowed).
func _operate() -> void:
	var roll := rng.randi() % 104
	if roll >= 52:
		roll = 0 # half of all operations are shots
	if skipped_ops.has(roll):
		return
	match roll:
		0, 1, 2, 3, 4, 5:
			for k in rng.randi_range(1, 4):
				var sp = _live_spawner()
				if sp == null:
					_add_spawner() # handlers freed them all: the battlefield fills up again
					sp = _live_spawner()
				if sp != null:
					sp.shoot_once()
					stats["shots"] += 1
		6:
			var sp = _live_spawner()
			if sp != null:
				stats["frees"] += 1
				if rng.randf() < 0.5:
					sp.free()
				else:
					sp.queue_free()
		7:
			if spawners.size() < MAX_SPAWNERS:
				_add_spawner()
		8:
			var sp = _live_spawner()
			if sp != null:
				stats["reparents"] += 1
				var to: Node = (other_parent as Node) if sp.get_parent() != other_parent else (self as Node)
				sp.get_parent().remove_child(sp)
				to.add_child(sp)
		9:
			factory.time_scale = [0.0, 0.25, 1.0, 1.0, 3.0][rng.randi() % 5]
		10:
			factory.set_is_factory_processing_bullets(rng.randf() < 0.7)
		11:
			stats["clears"] += 1
			match rng.randi() % 3:
				0:
					factory.clear_active_bullets()
				1:
					factory.clear_bullets_in_rect(Rect2(rng.randf_range(-400, 0), rng.randf_range(-400, 0), rng.randf_range(50, 600), rng.randf_range(50, 600)))
				2:
					factory.clear_bullets_in_circle(Vector2.ZERO, rng.randf_range(20.0, 300.0))
		12:
			stats["resets"] += 1
			var keyed := rng.randf() < 0.5
			var live := volleys.filter(func(v): return is_instance_valid(v))
			var key: VolleyPoolKey2D = factory.debug_get_pool_bucket(live[rng.randi() % live.size()]) if keyed and not live.is_empty() else null
			if rng.randf() < 0.5:
				factory.reset(key)
			else:
				factory.free_active_bullets(key)
		13:
			stats["pickups"] += 1
			factory.convert_all_bullets_to_pickups(pickup, Vector2(rng.randf_range(-200, 200), rng.randf_range(-200, 200)))
		14:
			var d: BulletVolleyData2D = datas[rng.randi() % datas.size()]
			factory.populate_bullets_pool(VolleyPoolKey2D.make(d.transforms.size(), _shape_type(d), d.use_bullet_colors or not d.bullet_colors.is_empty(), d.look != null), d, rng.randi_range(1, 3))
		15:
			# Live edits of the shared Resources (they reach bullets in flight).
			match rng.randi() % 4:
				0:
					flock.separation = rng.randf_range(0.0, 12.0)
				1:
					(zones[0] as GrazeZone2D).ring_1_radius = rng.randf_range(5.0, 80.0)
				2:
					(chain.stages[0] as BulletSplitStage2D).count = rng.randi_range(1, 5)
				3:
					sound.max_voices = rng.randi_range(1, 8)
		16:
			var t = _live_target()
			if t != null:
				if rng.randf() < 0.5:
					t.free()
				else:
					t.position += Vector2(rng.randf_range(-100, 100), rng.randf_range(-100, 100))
			if targets.size() < 4:
				_add_target()
		17:
			var sp = _live_spawner()
			if sp != null:
				sp.split_enabled = not sp.split_enabled
				sp.flock_enabled = not sp.flock_enabled
		18:
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				v.set_is_auto_pooling_enabled(rng.randf() < 0.5)
				var n := v.get_amount_bullets()
				for k in rng.randi_range(1, 4):
					var i := rng.randi() % n
					if v.is_bullet_status_enabled(i):
						v.disable_bullet(i, rng.randf() < 0.5)
					elif v.debug_get_life_state() != "pooled":
						v.enable_bullet(i)
		19:
			for k in 3:
				_add_target()
		20:
			factory.despawn_bounds_rect = Rect2(rng.randf_range(-600, -200), rng.randf_range(-600, -200), rng.randf_range(400, 1200), rng.randf_range(400, 1200))
			factory.despawn_bounds_enabled = rng.randf() < 0.6
		21:
			factory.physics_interpolation = BulletFactory2D.INTERPOLATION_OFF if factory.is_physics_interpolation_active() else BulletFactory2D.INTERPOLATION_ON
		22:
			var sp = _live_spawner()
			if sp != null:
				sp.homing_target_source = BulletSpawner2D.HOMING_SOURCE_NODE_GROUP
				sp.homing_node_group = TARGET_GROUP
				sp.homing_enabled = true
				sp.orbiting_radius = rng.randf_range(20.0, 120.0)
				sp.orbiting_enabled = not sp.orbiting_enabled
				sp.homing_retarget_keeps_same_targets = not sp.homing_retarget_keeps_same_targets
		23:
			var sp = _live_spawner()
			if sp != null:
				sp.show_pattern_preview = rng.randf() < 0.5
				sp.show_preview_during_runtime = rng.randf() < 0.5
		24:
			if rng.randf() < 0.6:
				factory.populate_attachments_pool(probe_scene, rng.randi_range(1, 8))
			else:
				factory.free_attachments_pool()
		25:
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var shapes := [H.make_circle_shape(rng.randf_range(2.0, 10.0)), RectangleShape2D.new(), CapsuleShape2D.new()]
				(live[rng.randi() % live.size()] as BulletVolley2D).set_collision_shape_runtime_deferred(shapes[rng.randi() % shapes.size()])
		26:
			# A timer whose callback acts inside the sweep's timer pass.
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				v.attach_time_based_function(rng.randf_range(0.02, 0.3), func() -> void: _handler(v, -1), rng.randf() < 0.5, rng.randf() < 0.5)
		27:
			var t = _live_target()
			if t != null:
				stats["pickups"] += 1
				factory.convert_all_bullets_to_pickups(pickup, t) # collected by homing onto a live node
		28:
			# A script frees one of the plugin's helper nodes (the factory
			# recreates what it needs).
			var names := ["BulletVolleysContainer", "BulletAttachmentsContainer", "BulletVolleysDebugger", "SpriteEffectsContainer", "SoundVoices"]
			var helper: Node = factory.get_node_or_null(names[rng.randi() % names.size()])
			if helper != null:
				volleys = volleys.filter(func(v): return is_instance_valid(v) and not helper.is_ancestor_of(v))
				helper.free()
		29:
			# A script frees one sound voice (playing or idle).
			var voices: Node = factory.get_node_or_null("SoundVoices")
			if voices != null and voices.get_child_count(true) > 0:
				voices.get_child(rng.randi() % voices.get_child_count(true), true).free()
		30:
			# Two spawners share one generator with runtime previews; one
			# toggles its preview (each owns its holder).
			var a = _live_spawner()
			var b = _live_spawner()
			if a != null and b != null:
				if shared_generator == null or not is_instance_valid(shared_generator):
					shared_generator = add(Node2D.new())
				shared_generator.position = Vector2(rng.randf_range(0, 800), rng.randf_range(0, 600))
				# A preview rebuild runs user code (the aimed target's
				# get_velocity: a hostile one frees nodes), so each spawner is
				# checked again before every call.
				for sp in [a, b]:
					if is_instance_valid(sp) and is_instance_valid(shared_generator):
						sp.set_transforms_generator(shared_generator)
					if is_instance_valid(sp):
						sp.show_preview_during_runtime = true
					if is_instance_valid(sp):
						sp.show_pattern_preview = true
				if is_instance_valid(a):
					a.show_pattern_preview = rng.randf() < 0.5
		31:
			# Unlimited acceleration (top speed 0) on a volley in flight.
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				var i := rng.randi() % v.get_amount_bullets()
				# A speed curve owns the speed (a direct set is a documented error).
				var curves = v.get_shared_bullet_curves_data()
				if v.is_bullet_status_enabled(i) and (curves == null or curves.movement_speed_curve == null):
					v.set_bullet_speed_data(i, H.make_speed(rng.randf_range(0.0, 300.0), 0.0, [3e38, -3e38, 1e6][rng.randi() % 3]))
					at_the_limit[v.get_life_id()] = true
		32:
			# A spawner travels a path; its movement handlers stop, seek,
			# reverse or restart it.
			var sp = _live_spawner()
			if sp != null and not sp.has_meta(&"chaos_moves"):
				sp.set_meta(&"chaos_moves", true)
				var path := Path2D.new()
				path.curve = Curve2D.new()
				path.curve.add_point(Vector2(rng.randf_range(-200, 200), rng.randf_range(-200, 200)))
				path.curve.add_point(Vector2(rng.randf_range(-200, 200), rng.randf_range(-200, 200)))
				world.add_child(path)
				sp.set_movement_path_node(path)
				sp.movement_loop_mode = rng.randi() % 3
				sp.movement_duration_sec = rng.randf_range(0.05, 0.5)
				sp.movement_endpoint_reached.connect(func(_at_end) -> void: _move_handler(sp))
				sp.movement_loop_completed.connect(func(_loop) -> void: _move_handler(sp))
				sp.movement_finished.connect(func() -> void: _move_handler(sp))
				sp.movement_enabled = true
		33:
			# Aimed with prediction: every collect reads the target's script
			# get_velocity (which may free, spawn or clear).
			# Its own target (never freed: a freed aimed target is a loud,
			# legitimate misconfiguration, not what this op is about).
			var sp = _live_spawner()
			if sp != null:
				var t := Node2D.new()
				t.set_script(_script(HOSTILE_TARGET))
				t.action = _hostile
				t.position = Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))
				world.add_child(t)
				sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_AIMED
				sp.set_helper_aimed_target(t)
				sp.helper_aimed_prediction = rng.randf()
				sp.helper_aimed_prediction_time = rng.randf_range(0.0, 0.5)
		34:
			# Teleports of every kind on flying bullets.
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				var i := rng.randi() % v.get_amount_bullets()
				match rng.randi() % 4:
					0:
						v.teleport_bullet(i, Vector2(rng.randf_range(-350, 350), rng.randf_range(-350, 350)))
					1:
						v.teleport_shift_all_bullets(Vector2(rng.randf_range(-40, 40), rng.randf_range(-40, 40)))
					2:
						v.set_bullet_transform(i, Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))), rng.randf() < 0.5)
					3:
						factory.teleport_shift_all_bullets(Vector2(rng.randf_range(-20, 20), rng.randf_range(-20, 20)))
		35:
			var sp = _live_spawner()
			if sp != null:
				var entries: Array = []
				for k in rng.randi_range(1, 4):
					entries.append({"helper_bullets_amount": rng.randi_range(1, 24)} if rng.randf() < 0.7 else {"spawn_data": datas[rng.randi() % datas.size()]})
				sp.spawn_pattern_list(entries, rng.randf() < 0.3, rng.randf_range(0.0, 0.1))
		36:
			var sp = _live_spawner()
			if sp != null:
				match rng.randi() % 4:
					0:
						sp.telegraph_enabled = not sp.telegraph_enabled
					1:
						sp.spin_enabled = not sp.spin_enabled
					2:
						_randomize(sp)
					3:
						sp.spawn_position_offset = Vector2(rng.randf_range(-20, 20), rng.randf_range(-20, 20))
		37:
			# A movement pattern on a flying volley.
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var c := Curve2D.new()
				for k in 4:
					c.add_point(Vector2(30.0 * k, rng.randf_range(-15.0, 15.0)))
				(live[rng.randi() % live.size()] as BulletVolley2D).set_shared_movement_pattern_curve(c)
		38:
			# Wake parked volleys (an expired one starts a fresh lifetime).
			for v in volleys:
				if is_instance_valid(v) and v.is_parked():
					v.enable_bullet(rng.randi() % v.get_amount_bullets())
					break
		39:
			var sp = _live_spawner()
			if sp != null:
				sp.retarget_live_volleys()
		40:
			var sp = _live_spawner()
			if sp != null:
				match rng.randi() % 3:
					0:
						sp.fire_n_volleys(rng.randi_range(1, 3))
					1:
						sp.reset_shooting()
					2:
						sp.begin_burst()
		41:
			# A factory laser, sometimes following a spawner, sometimes grazing.
			var beams: Array[Transform2D] = []
			var at := Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))
			for k in rng.randi_range(1, 4):
				beams.append(Transform2D(rng.randf() * TAU, at))
			var anchor = _live_spawner() if rng.randf() < 0.5 else null
			var l := factory.spawn_laser(laser_datas[rng.randi() % laser_datas.size()], beams, anchor)
			if l != null:
				stats["lasers"] += 1
				lasers_seen.append(l)
				if rng.randf() < 0.3:
					l.graze_set_zones(zones, TARGET_GROUP)
				if rng.randf() < 0.5:
					var t = _live_target()
					l.set_targets([t] if t != null else [Vector2(rng.randf_range(-200, 200), rng.randf_range(-200, 200))])
		42:
			# A laser spawner: add one (at most 3) or fire one.
			laser_spawners = laser_spawners.filter(func(s): return is_instance_valid(s) and not s.is_queued_for_deletion())
			if laser_spawners.size() < 3 and rng.randf() < 0.4:
				_add_laser_spawner()
			elif not laser_spawners.is_empty():
				var ls: LaserSpawner2D = laser_spawners[rng.randi() % laser_spawners.size()]
				if ls.shoot_once():
					stats["lasers"] += 1
		43:
			var live: Array = factory.get_active_lasers()
			match rng.randi() % 5:
				0:
					factory.clear_active_lasers(rng.randf() < 0.5)
				1, 2:
					if not live.is_empty():
						(live[rng.randi() % live.size()] as LaserVolley2D).end_laser(rng.randf() < 0.5)
				3:
					if not live.is_empty():
						var doomed: LaserVolley2D = live[rng.randi() % live.size()]
						if rng.randf() < 0.5:
							doomed.free()
						else:
							doomed.queue_free()
				4:
					laser_spawners = laser_spawners.filter(func(s): return is_instance_valid(s) and not s.is_queued_for_deletion())
					if not laser_spawners.is_empty():
						var ls: LaserSpawner2D = laser_spawners[rng.randi() % laser_spawners.size()]
						ls.orphaned_lasers = ((rng.randi() % 4) as LaserSpawner2D.OrphanedLasers)
						ls.free()
		44:
			# Emitter bullets: a spawner (or a flying factory volley) fires the
			# template's pattern, or a laser spawner's.
			stats["emitters"] += 1
			var timing := BulletEmitterData2D.new()
			timing.interval_sec = rng.randf_range(0.15, 0.6)
			timing.max_shots = rng.randi_range(1, 3)
			timing.aim = ((rng.randi() % 3) as BulletEmitterData2D.EmitterAim)
			timing.spin_per_shot_degrees = rng.randf_range(-40, 40)
			laser_spawners = laser_spawners.filter(func(s): return is_instance_valid(s) and not s.is_queued_for_deletion())
			var tpl: Node = emitter_template if laser_spawners.is_empty() or rng.randf() < 0.6 else laser_spawners[rng.randi() % laser_spawners.size()]
			var sp = _live_spawner()
			if rng.randf() < 0.6 and sp != null:
				sp.emitter_enabled = rng.randf() < 0.8
				sp.emitter = timing
				sp.emitter_spawner_path = sp.get_path_to(tpl)
			else:
				var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
				if not live.is_empty():
					(live[rng.randi() % live.size()] as BulletVolley2D).emitter_set(timing, tpl)
		45:
			# Live colors and lifetimes on flying volleys, spawner color modes.
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				if v.is_using_bullet_colors():
					v.all_bullets_set_color(Color(rng.randf(), rng.randf(), rng.randf()))
				var i := rng.randi() % v.get_amount_bullets()
				v.set_bullet_life_time_left(i, rng.randf_range(0.05, 1.0))
			var sp = _live_spawner()
			if sp != null:
				sp.bullet_color_mode = rng.randi() % 4
				sp.bullet_life_time_scale_max = rng.randf_range(0.5, 2.0)
				if not sp.modifiers.is_empty(): # live edits: a setter, or the array in place
					var turn := volleys.size() % 3
					if turn == 0:
						sp.modifiers.clear()
					elif turn == 1:
						sp.modifiers.append(upgrades[volleys.size() % upgrades.size()])
					else:
						sp.modifiers[0].enabled = not sp.modifiers[0].enabled
		46:
			# A write through a stale (pooled) laser handle: refused with its
			# one stale-handle error, which is claimed here; nothing else.
			lasers_seen = lasers_seen.filter(func(x): return is_instance_valid(x))
			var stale := lasers_seen.filter(func(x): return x.is_pooled())
			if not stale.is_empty():
				var l: LaserVolley2D = stale[rng.randi() % stale.size()]
				var call_data: Array = [["end_laser", [true]], ["set_custom_data", [1]], ["set_targets", [[Vector2.ZERO]]], ["set_beam_angle", [0, 1.0]], ["graze_clear", []], ["set_anchor", [null]]][rng.randi() % 6]
				l.callv(call_data[0], call_data[1])
				for err in get_errors():
					if not err.handled and err.contains_text("%s: this laser finished (it waits in the pool), so this handle is stale." % call_data[0]):
						err.handled = true
						break
			if rng.randf() < 0.3:
				factory.populate_lasers_pool(rng.randi_range(1, 4), rng.randi_range(1, 3))
			elif rng.randf() < 0.3:
				factory.free_lasers_pool(-1 if rng.randf() < 0.5 else rng.randi_range(1, 4))
		47:
			# A clash-aware bomb (or shield pulse) anywhere on the battlefield.
			stats["clash_bombs"] += 1
			var bomb := _chaos_clash()
			if rng.randf() < 0.5:
				factory.clash_bullets_in_circle(Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300)), rng.randf_range(0.0, 400.0), bomb)
			else:
				factory.clash_bullets_in_rect(Rect2(rng.randf_range(-300, 300), rng.randf_range(-300, 300), rng.randf_range(-200, 400), rng.randf_range(-200, 400)), bomb)
		48:
			# Live edits of a shared clash resource, a switch, a re-arm.
			var c: BulletClash2D = clashes[rng.randi() % clashes.size()]
			match rng.randi() % 4:
				0:
					c.response = (rng.randi() % 3) as BulletClash2D.ClashResponse
				1:
					c.clash_mask = rng.randi_range(0, 7)
					c.clash_layer = rng.randi_range(0, 7)
				2:
					c.durability = rng.randi_range(1, 3)
					c.radius_scale = rng.randf_range(0.2, 4.0)
				3:
					var sp = _live_spawner()
					if sp != null:
						sp.clash_enabled = not sp.clash_enabled
						sp.apply_to_live_volleys(BulletSpawner2D.LIVE_CLASH)
		49:
			# Pickups where there are no bullets: a chest bursts.
			stats["pickups"] += 1
			var places: Array[Transform2D] = []
			for i in rng.randi_range(0, 40):
				places.append(Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-300, 300), rng.randf_range(-300, 300))))
			var t = _live_target()
			var somewhere := Vector2(rng.randf_range(-300, 300), 0.0)
			if t == null or rng.randf() < 0.5:
				factory.spawn_pickups_deferred(pickup, places, somewhere) # a node may be freed before the idle frame
			else:
				factory.spawn_pickups(pickup, places, t if rng.randf() < 0.5 else TARGET_GROUP, somewhere)
		50:
			# A shape change queued for a life that ends before it is made.
			var live := volleys.filter(func(v): return is_instance_valid(v) and v.debug_get_life_state() == "active")
			if not live.is_empty():
				var v: BulletVolley2D = live[rng.randi() % live.size()]
				v.set_collision_shape_runtime_deferred(RectangleShape2D.new() if rng.randf() < 0.5 else H.make_circle_shape(5.0))
				v.clear_all_bullets()
				if rng.randf() < 0.5:
					factory.spawn_volley(datas[rng.randi() % datas.size()])
		51:
			factory.physics_interpolation = (rng.randi() % 3) as BulletFactory2D.PhysicsInterpolation # a settings menu


func _chaos_clash() -> BulletClash2D:
	var c := BulletClash2D.new()
	c.response = (rng.randi() % 3) as BulletClash2D.ClashResponse
	c.clash_layer = rng.randi_range(1, 7)
	c.clash_mask = rng.randi_range(0, 7)
	c.durability = rng.randi_range(1, 3)
	c.bounce_strength = rng.randf_range(0.0, 2.0)
	c.radius_scale = rng.randf_range(0.5, 3.0)
	c.with_same_volley = rng.randf() < 0.3
	c.with_same_spawner = rng.randf() < 0.7
	return c


func _shape_type(d: BulletVolleyData2D) -> int:
	if d.collision_shape is RectangleShape2D:
		return PhysicsServer2D.SHAPE_RECTANGLE
	if d.collision_shape is CapsuleShape2D:
		return PhysicsServer2D.SHAPE_CAPSULE
	return PhysicsServer2D.SHAPE_CIRCLE


## Errors the step printed (claimed), minus the documented warnings.
func _step_errors() -> Array:
	var out: Array = []
	for err in get_errors():
		if err.handled:
			continue
		err.handled = true
		var text := str(err.code)
		if err.is_push_warning() and WARNING_OK.any(func(w): return text.to_lower().contains(w)):
			continue
		out.append(text)
	return out


func _check(where: String) -> Array:
	var problems: Array = []
	var books: Dictionary = factory.debug_assert_no_dangling()
	if not books["ok"]:
		problems.append("%s: books: %s" % [where, books["error"]])
	volleys = volleys.filter(func(v): return is_instance_valid(v))
	var _live_bullets := 0
	for v in volleys:
		if v.debug_get_life_state() != "active":
			continue
		for i in v.get_amount_bullets():
			if v.is_bullet_status_enabled(i):
				_live_bullets += 1
				if not v.get_bullet_transform(i).is_finite() or not v.get_bullet_velocity(i).is_finite():
					problems.append("%s: volley %d bullet %d is not finite" % [where, v.get_instance_id(), i])
					return problems
				if not v.get_bullet_drawn_transform(i).is_finite():
					problems.append("%s: volley %d bullet %d is drawn nowhere" % [where, v.get_instance_id(), i])
					return problems
	for r in render_data_problems(factory, INF): # its hostile moves reach 8e35 px on purpose: finite is the rule
		problems.append("%s: render data: %s" % [where, r])
		return problems
	stats["max_live"] = maxi(stats["max_live"], factory.get_active_bullet_count())
	if ledger != null:
		ledger.pull()
		if ledger.problem_count > 0:
			for p in ledger.problems():
				problems.append("%s: ledger: %s" % [where, p])
	for e in _step_errors():
		problems.append("%s: error: %s" % [where, e])
	return problems


func test_chaos_battlefield_never_breaks(chaos_seed: int = use_parameters(_seeds())) -> void:
	var original_hdr := get_viewport().use_hdr_2d
	rng.seed = chaos_seed
	formation_rng.seed = chaos_seed
	zone_rng.seed = chaos_seed
	storm_rng.seed = chaos_seed
	turret_rng.seed = chaos_seed
	escort_rng.seed = chaos_seed
	escort_settings = []
	look_rng.seed = chaos_seed
	sort_rng.seed = chaos_seed
	weapon_rng.seed = chaos_seed
	debug_rng.seed = chaos_seed
	combat_rng.seed = chaos_seed
	actor_rng.seed = chaos_seed
	boxes.clear()
	cast.clear()
	seed(chaos_seed)
	factory.debug_seed_cosmetic_rng(chaos_seed)
	ledger = MixLedger.new()
	ledger.per_frame_limits = false # debug_advance_time ticks inside physics frames
	ledger.entry_limit = 8 # several entries may share a trigger
	ledger.attach(factory) # first: before the chaos handlers
	_connect_handlers(factory)
	_connect_laser_handlers(factory)
	_build_world()
	_build_lasers()
	Engine.set_meta(&"bb_chaos_init", _hostile)
	_build_looks()
	for k in 6:
		_add_spawner()
	await idle(1)
	var problems: Array = []
	for step in STEPS:
		if not is_instance_valid(factory):
			problems.append("seed %d step %d: the factory is gone" % [chaos_seed, step])
			break
		for k in rng.randi_range(1, 3):
			_operate()
		if step % 3 == 0:
			_operate_formation()
		if step % 3 == 1:
			_operate_bullet_zone()
		if step % 2 == 0:
			_operate_storm()
		if step % 4 == 2:
			_operate_turret()
		if step % 3 == 2:
			_operate_look()
		if step % 2 == 1:
			_operate_escort()
		if step % 5 == 3:
			_operate_sorting()
		if step % 17 == 4:
			get_viewport().use_hdr_2d = not get_viewport().use_hdr_2d
		if step % 3 == 0:
			_operate_weapon()
		if step % 4 == 1:
			_operate_debugger()
		if step % 3 == 1:
			_operate_combat()
		if step % 4 == 3:
			_operate_actors()
		if rng.randf() < 0.5:
			await physics(rng.randi_range(1, 3)) # real physics: collisions, bounces
			await idle(1)
		else:
			factory.debug_advance_time([0.0, 1.0 / 240.0, 1.0 / 60.0, 1.0 / 60.0, 1.0 / 30.0, 0.25][rng.randi() % 6])
			await idle(1) # queue_free()s from the handlers land (the books count them until then)
		problems.append_array(_check("seed %d step %d" % [chaos_seed, step]))
		if problems.size() > 0:
			break
	# Wind down: everything leaves, the pool comes back plain.
	get_viewport().use_hdr_2d = original_hdr
	factory.set_is_factory_processing_bullets(true)
	factory.time_scale = 1.0
	for sp in spawners:
		if is_instance_valid(sp):
			sp.free()
	for ls in laser_spawners:
		if is_instance_valid(ls):
			ls.free()
	if is_instance_valid(emitter_template):
		emitter_template.free()
	for turret: Variant in turrets:
		if is_instance_valid(turret):
			turret.free()
	for one: Variant in cast:
		if is_instance_valid(one):
			one.free()
	await idle(2)
	factory.reset()
	await idle(2)
	problems.append_array(_check("seed %d wind-down" % chaos_seed))
	Engine.remove_meta(&"bb_chaos_init")
	ledger.detach()
	gut.p("chaos seed %d: %s" % [chaos_seed, stats])
	assert_eq("\n".join(problems), "", "seed %d: no error, balanced books, finite bullets" % chaos_seed)
	assert_gt(stats["shots"], 50, "the battlefield fired (%s)" % [stats])
	assert_gt(int(stats.get("escorts", 0)), 0, "volleys became escorts (%s)" % [stats]) # a quiet battle has two
	assert_gt(int(stats.get("cast", 0)), 5, "actors, players, waves and bars were in it (%s)" % [stats])
	assert_gt(int(stats.get("cast_signals", 0)), 0, "and said something (%s)" % [stats])
