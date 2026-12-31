extends BlastTest
## A deterministic game session, checked frame by frame against what a real
## game expects (not only "no crash"). A player with a gun, waves of enemies
## (each a Node2D with a hurtbox and a spawner child, instanced from a packed
## scene), a boss on a rotating and scaling parent (spin, bursts, telegraph,
## homing, orbit, attachments, a tracking laser), emitter and split bullets,
## graze scoring, pickups, sounds and effects, physics interpolation, hit-stop
## on every player hit, bombs, a pause menu (tree pause), a factory pause,
## teleports, despawn bounds and time scale; enemies die inside the hit
## handlers (free() and queue_free()). Every frame: no error or warning, the
## MixLedger oracle, exact motion of ballistic bullets, frozen bullets during
## hit-stop / pauses, hits and grazes only where the geometry says, spawned
## bullets on collect_spawn_transforms(), the bomb clears exactly what it
## covers, the game's books (HP, score) balance; every 60 frames the factory's
## books, finite render data and bullets. Each cycle ends with a full drain
## and a memory sample: Object / Node / Resource counts must plateau.
## Determinism: two fresh levels with one seed play the same first frames.
##
## SOAK_MINUTES=<n>: n minutes (3 cycles of 20 s each); 0 / unset = the
## compact CI run (3 cycles = 1 minute). SOAK_SEED=<n> picks the seed.
## own process: long

const ARENA := Rect2(0, 0, 1152, 648)
const PLAYER_BITS := 2 # player hurtbox layer value (layer number 2)
const ENEMY_BITS := 4 # enemy hurtboxes (layer number 3)
const WALL_BITS := 8 # bounce walls (layer number 4)
const DT := 1.0 / 60.0
const CYCLE := 1200 # frames per cycle (20 s)
const WINDOW := 240 # frames replayed for the determinism check
const BULLET_RADIUS := 5.0
const PLAYER_RADIUS := 8.0
const ENEMY_RADIUS := 16.0
const BOSS_RADIUS := 40.0
const BOSS_HP := 8 # phase 2 at half: both the phase change and the death land every cycle
const SLACK := 4.0 # px: a target moved by the game since the physics step tested the pose

var rng := RandomNumberGenerator.new()
var lv := {}
var ledger: MixLedger
var fails: Array[String] = []
var fail_count := 0
var frame := 0
## SOAK_SKIP=<parts>: bisect a failure (waves, boss, split, emitter, gun, pickups, beam).
var skip := PackedStringArray(OS.get_environment("SOAK_SKIP").split(",", false))
var hit_keys := {} # "volley:life:bullet" of every player hit (the missed-hit oracle)
var overlaps := {} # "volley:life:bullet" -> unfrozen frames it has sat deep inside the player
var resumed_frame := -100 # the frame the bullet world last resumed (parked overlaps replay)
var cycle := 0 # the cycle being played (per-cycle counters)
var enemies: Array = [] # Dictionary per live enemy
var spawners: Array = [] # every spawner the level made (ledger + placement)
var placement_checked := {} # spawner id -> true: compared against collect_spawn_transforms
var stats := {}
var game := {}
var base_time_scale := 1.0
var freeze_frames := 0 # >0: this tick must not move anything (hit-stop, pauses)
var teleported := {} # node id -> frame of the last teleport (hit oracle slack)
var carried := {} # volley id -> the last jump it was carried along: life, frame, by
var prev_snapshot := {}
var prev_prev_ids := {}
var tick_usec: Array = []
var memory_samples: Array = []
var pool_sizes: Array = []
var enemy_scene: PackedScene
var enemy_data_print := {} # the prefab spawn data, as text: a game's Resource never changes under it
var attachment_scene: PackedScene
var kill_effect: EffectLayerData2D
var interpolation_was := false
var hash_input := PackedStringArray()


# ---- Problems ---------------------------------------------------------------

func _problem(text: String) -> void:
	fail_count += 1
	if fails.size() < 40:
		fails.append("[frame %d] %s" % [frame, text])


func _stat(key: String, n := 1) -> void:
	stats[key] = int(stats.get(key, 0)) + n


# ---- The level ---------------------------------------------------------------

func _hurtbox(owner_node: Node2D, radius: float, layer_bits: int, kind: String) -> Area2D:
	var area := Area2D.new()
	area.name = "Hurtbox"
	area.collision_layer = layer_bits
	area.collision_mask = 0
	area.monitoring = false
	area.monitorable = true
	var col := CollisionShape2D.new()
	var circle := CircleShape2D.new()
	circle.radius = radius
	col.shape = circle
	area.add_child(col)
	area.set_meta(&"soak_kind", kind)
	area.set_meta(&"soak_radius", radius)
	owner_node.add_child(area)
	return area


func _bullet_data(n: int, speed: float, lifetime: float, mask_layers: Array) -> BulletVolleyData2D:
	var d := H.make_volley_data(n, speed, lifetime)
	d.collision_shape = H.make_circle_shape(BULLET_RADIUS)
	d.monitorable = false
	d.set_collision_mask_from_array(mask_layers)
	d.bullet_max_collision_count = 1
	return d


## The enemy prefab: a Node2D with a hurtbox and a spawner child, packed once
## and instanced for every wave (serialization is part of the contract).
func _make_enemy_scene() -> PackedScene:
	var root := Node2D.new()
	root.name = "Enemy"
	var area := _hurtbox(root, ENEMY_RADIUS, ENEMY_BITS, "enemy")
	area.owner = root
	(area.get_child(0) as Node).owner = root
	var sp := BulletSpawner2D.new()
	sp.name = "Gun"
	sp.shooting_enabled = false
	sp.set_homing_enabled(false)
	var d := _bullet_data(1, 150.0, 4.0, [2])
	d.effect_layers = [H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 2), H.make_effect_layer(EffectLayerData2D.EFFECT_ON_DESTROY, 2)]
	sp.spawn_data = d
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	sp.helper_bullets_amount = 8
	sp.helper_ring_radius = 20.0
	sp.shoot_interval_sec = 0.6
	sp.sound_effects = [H.make_sound(BulletSoundData2D.SOUND_ON_SHOT, 2), H.make_sound(BulletSoundData2D.SOUND_ON_HIT, 2)]
	sp.sound_enabled = true
	sp.graze_zones = [H.make_graze_zone([24.0, 48.0], true)]
	sp.graze_node_group = &"soak_player"
	sp.graze_enabled = true
	root.add_child(sp)
	sp.owner = root
	var ps := PackedScene.new()
	assert_eq(ps.pack(root), OK, "the enemy prefab packs")
	root.free()
	return ps


func _build_level(seed_value: int) -> void:
	rng.seed = seed_value
	seed(seed_value)
	enemies.clear()
	spawners.clear()
	placement_checked.clear()
	teleported.clear()
	carried.clear()
	prev_snapshot.clear()
	prev_prev_ids.clear()
	game = {"player_hp": 1000000, "player_hits": 0, "laser_hits": 0, "kills": 0, "enemy_hits": 0, "score": 0, "graze": 0, "boss_hp": BOSS_HP, "boss_phase": 1, "boss_kills": 0, "boss_phase_changes": 0}
	stats.clear()
	tick_usec.clear()
	memory_samples.clear()
	pool_sizes.clear()
	hit_keys.clear()
	overlaps.clear()
	base_time_scale = 1.0
	freeze_frames = 0
	frame = 0
	# A game that interpolates turns it on for its whole scene.
	get_tree().physics_interpolation = true
	var root := Node2D.new()
	root.name = "SoakLevel"
	add_in_own_world(root)
	var f := BulletFactory2D.new()
	f.name = "Factory"
	f.physics_interpolation = BulletFactory2D.INTERPOLATION_ON
	f.despawn_bounds_rect = ARENA.grow(48.0)
	f.despawn_bounds_enabled = true
	root.add_child(f)
	await idle(1)
	f.debug_seed_cosmetic_rng(seed_value)
	lv = {"root": root, "factory": f}
	ledger = MixLedger.new()
	ledger.entry_limit = 2 # two sound entries share no trigger, but split children re-offer On Shot through templates
	ledger.attach(f)
	f.area_entered.connect(_on_hit)
	f.body_entered.connect(_on_body_hit)
	f.bullet_grazed.connect(_on_graze)
	f.pickup_collected.connect(_on_pickup)
	f.laser_hit.connect(_on_laser_hit)
	f.life_time_over.connect(func(_v, _i) -> void: _stat("expired_events"))
	f.bullets_despawned.connect(func(_p, _v, idx) -> void: _stat("despawned", (idx as Array).size()))
	f.bullet_split.connect(func(_p, _c, _ch, _d) -> void: _stat("splits"))
	# Bounce walls on the two sides (boss bullets ricochet off them).
	for x in [ARENA.position.x + 6.0, ARENA.end.x - 6.0]:
		var wall := StaticBody2D.new()
		wall.collision_layer = WALL_BITS
		wall.collision_mask = 0
		wall.position = Vector2(x, ARENA.get_center().y)
		var col := CollisionShape2D.new()
		var box := RectangleShape2D.new()
		box.size = Vector2(12, ARENA.size.y)
		col.shape = box
		wall.add_child(col)
		root.add_child(wall)
	# The player, its hurtbox and its gun.
	var player := Node2D.new()
	player.name = "Player"
	player.position = Vector2(ARENA.get_center().x, ARENA.end.y - 80.0)
	player.add_to_group(&"soak_player")
	root.add_child(player)
	_hurtbox(player, PLAYER_RADIUS, PLAYER_BITS, "player")
	var gun := BulletSpawner2D.new()
	gun.name = "Gun"
	gun.shooting_enabled = false
	gun.set_homing_enabled(false)
	var gd := _bullet_data(1, 600.0, 2.0, [3])
	gd.collision_shape = H.make_circle_shape(4.0)
	gun.spawn_data = gd
	gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FAN
	gun.helper_bullets_amount = 3
	gun.rotation = -PI / 2.0
	gun.shoot_interval_sec = 0.1
	player.add_child(gun)
	gun.set_bullet_factory(f)
	lv["player"] = player
	lv["gun"] = gun
	_watch(gun, "gun")
	# An orbit anchor the boss's orbiters circle (never the player).
	var anchor := Node2D.new()
	anchor.name = "OrbitAnchor"
	anchor.position = Vector2(ARENA.get_center().x, 180.0)
	anchor.add_to_group(&"soak_anchor")
	root.add_child(anchor)
	lv["anchor"] = anchor
	if enemy_scene == null:
		enemy_scene = _make_enemy_scene()
	enemy_data_print = _data_print(_prefab_data())
	await idle(2) # the hurtboxes join the physics space


func _watch(sp: PatternSpawner2D, role: String) -> void:
	sp.set_meta(&"soak_role", role)
	spawners.append(sp)
	if sp is BulletSpawner2D:
		ledger.watch_spawner(sp)
		# A spawner with handlers keeps its volleys' events (the factory sees
		# only orphans): a game connects both, like this.
		sp.area_entered.connect(_on_hit)
		sp.body_entered.connect(_on_body_hit)
		sp.life_time_over.connect(func(_v, _i) -> void: _stat("expired_events"))
		sp.bullet_split.connect(func(_p, _c, _ch, _d) -> void: _stat("splits"))
		sp.volley_fired.connect(func(v, _n) -> void: _on_fired(sp, v))
	else:
		sp.laser_hit.connect(_on_laser_hit)
		sp.laser_fired.connect(func(_l, _n) -> void: _stat("shots:" + role))
	sp.volley_skipped.connect(func(reason: StringName) -> void: _stat("skipped:" + String(reason)))


func _make_boss() -> void:
	var f: BulletFactory2D = lv["factory"]
	var holder := Node2D.new() # rotates and scales: the boss's spawners ride it
	holder.name = "BossHolder"
	holder.position = Vector2(ARENA.get_center().x, 150.0)
	lv["root"].add_child(holder)
	var boss := Node2D.new()
	boss.name = "Boss"
	holder.add_child(boss)
	_hurtbox(boss, BOSS_RADIUS, ENEMY_BITS, "boss")
	var spiral := BulletSpawner2D.new()
	spiral.name = "Spiral"
	spiral.shooting_enabled = false
	spiral.set_homing_enabled(false)
	var sd := _bullet_data(1, 180.0, 3.0, [2])
	sd.set_collision_mask_from_array([2, 4])
	sd.set_bounce_mask_from_array([4])
	if attachment_scene == null:
		attachment_scene = make_probe_scene() # loaded once, like a game preloads it
	sd.shared_bullet_attachment = attachment_scene
	spiral.spawn_data = sd
	spiral.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	spiral.helper_bullets_amount = 12
	spiral.helper_ring_radius = 30.0
	spiral.shoot_interval_sec = 0.4
	spiral.spin_enabled = true
	spiral.spin_speed_deg_per_sec = 90.0
	spiral.burst_enabled = true
	spiral.burst_count = 3
	spiral.burst_interval_sec = 0.08
	spiral.telegraph_enabled = true
	spiral.telegraph_sec = 0.15
	boss.add_child(spiral)
	spiral.set_bullet_factory(f)
	_watch(spiral, "boss_spiral")
	var homer := BulletSpawner2D.new()
	homer.name = "Homer"
	homer.shooting_enabled = false
	var hd := _bullet_data(1, 140.0, 3.5, [2])
	homer.spawn_data = hd
	homer.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FAN
	homer.helper_bullets_amount = 5
	homer.shoot_interval_sec = 1.0
	homer.homing_node_group = &"soak_player"
	homer.homing_smoothing = 3.0
	homer.homing_retarget_phase = 0.1
	homer.set_homing_enabled(true)
	boss.add_child(homer)
	homer.set_bullet_factory(f)
	_watch(homer, "boss_homer")
	var orbiter := BulletSpawner2D.new()
	orbiter.name = "Orbiter"
	orbiter.shooting_enabled = false
	var od := _bullet_data(1, 160.0, 3.0, [2])
	orbiter.spawn_data = od
	orbiter.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	orbiter.helper_bullets_amount = 6
	orbiter.shoot_interval_sec = 1.5
	orbiter.homing_node_group = &"soak_anchor"
	orbiter.homing_retarget_phase = 0.1
	orbiter.set_homing_enabled(true)
	orbiter.orbiting_radius = 60.0
	orbiter.orbiting_enabled = true
	orbiter.flock_enabled = true
	boss.add_child(orbiter)
	orbiter.set_bullet_factory(f)
	_watch(orbiter, "boss_orbiter")
	var beam := LaserSpawner2D.new()
	beam.name = "Beam"
	beam.shooting_enabled = false
	var ld := H.make_laser(0.3, 0.1, 0.6, 0.2, 700.0)
	ld.collision_mask = PLAYER_BITS
	ld.collide_with_areas = true
	ld.hit_interval_sec = 0.25
	ld.aim = LaserData2D.LASER_AIM_TRACK
	ld.turn_rate_degrees = 60.0
	beam.laser_data = ld
	beam.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_GROUP
	beam.laser_target_group = &"soak_player"
	beam.pattern_source = LaserSpawner2D.PATTERN_FROM_SELF
	beam.helper_bullets_amount = 1
	beam.shoot_interval_sec = 2.0
	beam.rotation = PI / 2.0
	boss.add_child(beam)
	beam.set_bullet_factory(f)
	_watch(beam, "boss_beam")
	lv["boss_holder"] = holder
	lv["boss"] = boss
	game["boss_hp"] = BOSS_HP
	game["boss_phase"] = 1
	for sp in [spiral, homer, orbiter, beam]:
		sp.shooting_enabled = true


func _free_boss() -> void:
	if lv.has("boss_holder") and is_instance_valid(lv["boss_holder"]):
		(lv["boss_holder"] as Node).queue_free()
	lv.erase("boss_holder")
	lv.erase("boss")


func _spawn_enemy(kind: String) -> void:
	var e: Node2D = enemy_scene.instantiate()
	e.position = Vector2(rng.randf_range(120.0, ARENA.end.x - 120.0), -20.0)
	lv["root"].add_child(e)
	var sp: BulletSpawner2D = e.get_node("Gun")
	sp.set_bullet_factory(lv["factory"])
	sp.bullet_random_seed = rng.randi_range(1, 1 << 30)
	match kind:
		"rain": # ballistic: straight down, exact-motion oracle
			sp.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_LINE
			sp.helper_bullets_amount = 4
			sp.rotation = PI / 2.0
			sp.graze_enabled = false
		"spiral":
			sp.spin_enabled = true
			sp.spin_speed_deg_per_sec = 120.0
		"split":
			var stage := BulletSplitStage2D.new()
			stage.count = 3
			stage.split_on_lifetime_over = true
			var chain := BulletSplitData2D.new()
			chain.stages = [stage]
			sp.split_data = chain
			sp.split_enabled = true
			var d: BulletVolleyData2D = sp.spawn_data.duplicate()
			d.max_life_time = 1.0
			sp.spawn_data = d
		"emitter":
			var tpl := BulletSpawner2D.new()
			tpl.shooting_enabled = false
			tpl.set_homing_enabled(false)
			tpl.spawn_data = _bullet_data(2, 120.0, 0.6, [2])
			tpl.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
			tpl.helper_bullets_amount = 2
			e.add_child(tpl)
			tpl.set_bullet_factory(lv["factory"])
			_watch(tpl, "emitter_template")
			var em := BulletEmitterData2D.new()
			em.interval_sec = 0.3
			em.max_shots = 2
			sp.emitter = em
			sp.emitter_spawner_path = sp.get_path_to(tpl)
			sp.emitter_enabled = true
	_watch(sp, "enemy_" + kind)
	sp.shooting_enabled = true
	enemies.append({"node": e, "hp": 3, "kind": kind, "phase": rng.randf() * TAU, "vx": rng.randf_range(-40.0, 40.0)})


# ---- Handlers (game logic: they run live, inside the factory sweep) ----------

func _target_of(area: Object) -> Dictionary:
	if not is_instance_valid(area) or not (area as Object).has_meta(&"soak_kind"):
		return {}
	return {"kind": String((area as Object).get_meta(&"soak_kind")), "radius": float((area as Object).get_meta(&"soak_radius")), "node": (area as Node).get_parent()}


## A spawner jumps and takes its flying bullets along.
func _teleport_with_bullets(sp: BulletSpawner2D, by: Vector2) -> void:
	for v in (lv["factory"] as BulletFactory2D).get_volleys_owned_by(sp):
		carried[v.get_instance_id()] = {"life": v.get_life_id(), "frame": frame, "by": by}
	sp.teleport(sp.global_position + by, true)


## How far from the target the bullet stood when it was tested. One that was
## carried away since the last physics step may have touched it at its old place.
func _distance_when_tested(v: BulletVolley2D, at: Vector2, target: Vector2) -> float:
	var jump: Dictionary = carried.get(v.get_instance_id(), {})
	if jump.get("life", -1) == v.get_life_id() and jump["frame"] == frame:
		return minf(at.distance_to(target), (at - (jump["by"] as Vector2)).distance_to(target))
	return at.distance_to(target)


func _check_hit_pose(v: BulletVolley2D, i: int, area: Node2D, radius: float, what: String) -> void:
	if teleported.has(area.get_parent().get_instance_id()) and frame - int(teleported[area.get_parent().get_instance_id()]) <= 2:
		return # the target jumped since the physics step tested this pose
	if frame - resumed_frame <= 2:
		return # an overlap parked during a pause replays now; the game moved the target meanwhile
	var pose := v.get_bullet_transform(i)
	# The hurtbox scales with its parents (the boss's holder breathes).
	var target_scale := maxf(absf(area.global_scale.x), absf(area.global_scale.y))
	var reach := radius * target_scale + BULLET_RADIUS * maxf(absf(pose.get_scale().x), absf(pose.get_scale().y)) + SLACK
	var d := _distance_when_tested(v, pose.origin, area.global_position)
	if d > reach:
		_problem("%s: hit at %.1f px from the target, reach %.1f (bullet %s, target %s)" % [what, d, reach, pose.origin, area.global_position])


func _on_hit(target: Object, v: BulletVolley2D, i: int) -> void:
	var t := _target_of(target)
	if t.is_empty() or not is_instance_valid(v):
		return
	_check_hit_pose(v, i, target as Node2D, float(t["radius"]), t["kind"])
	match t["kind"]:
		"player":
			if (v.get_collision_mask() & PLAYER_BITS) == 0:
				_problem("a volley that cannot hit the player hit it")
			game["player_hits"] = int(game["player_hits"]) + 1
			hit_keys["%d:%d:%d" % [v.get_instance_id(), v.get_life_id(), i]] = true
			_stat("cycle%d:player_hits" % cycle)
			game["player_hp"] = int(game["player_hp"]) - 1
			# Hit-stop: the bullet world freezes for 4 frames (set live). The
			# factory counts it down and restores the scale, also while the
			# game loop is not running (a hit during the drain once froze the
			# bullet world for good when the game counted it down itself).
			(lv["factory"] as BulletFactory2D).hit_stop(4 * DT, 0.0)
		"enemy", "boss":
			if (v.get_collision_mask() & ENEMY_BITS) == 0:
				_problem("a volley that cannot hit enemies hit one")
			game["enemy_hits"] = int(game["enemy_hits"]) + 1
			_stat("cycle%d:enemy_hits" % cycle)
			if t["kind"] == "boss":
				_hit_boss()
			else:
				_hit_enemy(t["node"])


func _on_body_hit(target: Object, _v: BulletVolley2D, _i: int) -> void:
	_stat("body_hits") # bounce walls report a hit when a bullet's max is reached


func _hit_enemy(node: Node) -> void:
	for e in enemies:
		if e["node"] == node:
			e["hp"] = int(e["hp"]) - 1
			if int(e["hp"]) == 0:
				_kill_enemy(e, true)
			return


## Dies inside the hit handler, like most games do it: an effect, a sound,
## its bullets near it turn into pickups, then the node goes (free() for
## odd kills, queue_free() for even ones).
func _kill_enemy(e: Dictionary, by_player: bool) -> void:
	var node: Node2D = e["node"]
	if not is_instance_valid(node):
		return
	var f: BulletFactory2D = lv["factory"]
	if by_player:
		game["kills"] = int(game["kills"]) + 1
		_stat("cycle%d:kills" % cycle)
		if kill_effect == null:
			kill_effect = H.make_effect_layer(EffectLayerData2D.EFFECT_ON_DESTROY, 3)
		f.spawn_layer_effect(kill_effect, Transform2D(0.0, node.global_position))
		var pickup := _pickup()
		f.convert_bullets_in_circle_to_pickups(node.global_position, 60.0, pickup, lv["player"], PLAYER_BITS)
	enemies.erase(e)
	if int(game["kills"]) % 2 == 1:
		node.free()
	else:
		node.queue_free()


func _pickup() -> BulletPickupData2D:
	if not lv.has("pickup"):
		var p := BulletPickupData2D.new()
		p.magnet_delay_sec = 0.1
		p.magnet_acceleration = 3000.0
		p.magnet_max_speed = 1200.0
		p.collect_radius = 24.0
		p.lifetime_sec = 3.0
		p.magnet_radius = 600.0
		p.drift_velocity = Vector2(0, 50)
		p.value = 5
		lv["pickup"] = p
	return lv["pickup"]


func _hit_boss() -> void:
	if not lv.has("boss") or not is_instance_valid(lv["boss"]):
		return
	game["boss_hp"] = int(game["boss_hp"]) - 1
	if int(game["boss_hp"]) <= 0:
		# The boss dies inside the hit handler: its whole subtree (four
		# spawners with bullets and a beam in flight) goes at once.
		game["boss_kills"] = int(game["boss_kills"]) + 1
		var holder: Node = lv["boss_holder"]
		lv.erase("boss_holder")
		lv.erase("boss")
		holder.free()
		return
	if int(game["boss_phase"]) == 1 and int(game["boss_hp"]) <= BOSS_HP / 2:
		# Phase change inside the hit handler: clear its bullets, new pattern.
		game["boss_phase"] = 2
		game["boss_phase_changes"] = int(game["boss_phase_changes"]) + 1
		var f: BulletFactory2D = lv["factory"]
		f.clear_bullets_in_circle((lv["boss"] as Node2D).global_position, 220.0, PLAYER_BITS)
		var spiral: BulletSpawner2D = (lv["boss"] as Node).get_node("Spiral")
		spiral.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_FLOWER
		spiral.helper_bullets_amount = 18
		spiral.shoot_interval_sec = 0.5


func _on_graze(target: Object, v: BulletVolley2D, i: int, zone: GrazeZone2D, ring: int) -> void:
	if not is_instance_valid(target) or not is_instance_valid(v):
		return
	var r := float(zone.get("ring_%d_radius" % (ring + 1)))
	var pose := v.get_bullet_transform(i)
	var reach := r + BULLET_RADIUS * absf(pose.get_scale().x) + v.get_bullet_velocity(i).length() * DT + SLACK
	var d := pose.origin.distance_to((target as Node2D).global_position)
	if d > reach:
		_problem("graze ring %d at %.1f px, reach %.1f" % [ring, d, reach])
	game["graze"] = int(game["graze"]) + (ring + 1) * 10
	_stat("cycle%d:grazes" % cycle)


func _on_pickup(_t: Object, _p: Vector2, _v: Object, _i: int, value: int) -> void:
	if value != 5:
		_problem("pickup value %d, expected 5" % value)
	game["score"] = int(game["score"]) + value
	_stat("pickups")


func _on_laser_hit(target: Object, laser: LaserVolley2D, beam: int, position: Vector2) -> void:
	var t := _target_of(target)
	if t.is_empty():
		return
	if t["kind"] != "player":
		_problem("the boss beam hit a %s" % t["kind"])
	var d := position.distance_to((target as Node2D).global_position)
	var reach := float(t["radius"]) + laser.get_laser_data().width * 0.5 + 24.0 # the hit point is projected on the beam
	if d > reach:
		_problem("laser hit point %.1f px from the target (reach %.1f)" % [d, reach])
	if not position.is_finite() or beam < 0:
		_problem("laser hit with a bad position or beam")
	game["laser_hits"] = int(game["laser_hits"]) + 1


func _on_fired(sp: BulletSpawner2D, v: BulletVolley2D) -> void:
	_stat("shots:" + String(sp.get_meta(&"soak_role")))
	if placement_checked.has(sp.get_instance_id()) or not is_instance_valid(v):
		return
	placement_checked[sp.get_instance_id()] = true
	# The shot's bullets sit exactly where the spawner says it fires.
	var expected: Array = sp.collect_spawn_transforms()
	if expected.size() != v.get_amount_bullets():
		_problem("%s fired %d bullets, collect_spawn_transforms has %d" % [sp.get_meta(&"soak_role"), v.get_amount_bullets(), expected.size()])
		return
	for k in expected.size():
		var got := v.get_bullet_transform(k)
		var want: Transform2D = expected[k]
		if got.origin.distance_to(want.origin) > 0.5 or absf(angle_difference(got.get_rotation(), want.get_rotation())) > 0.01:
			_problem("%s bullet %d at %s rot %.3f, expected %s rot %.3f" % [sp.get_meta(&"soak_role"), k, got.origin, got.get_rotation(), want.origin, want.get_rotation()])
			return
	_stat("checked:placement")


# ---- The game loop --------------------------------------------------------------

func _game_tick(c: int, t: int) -> void:
	var f: BulletFactory2D = lv["factory"]
	var player: Node2D = lv["player"]
	# The scripted time scale (a write ends a running hit-stop).
	# The player strafes on a Lissajous path; dashes (teleport) now and then.
	var s := float(frame) * DT
	player.position = Vector2(ARENA.get_center().x + 380.0 * sin(s * 0.7), ARENA.end.y - 90.0 + 30.0 * sin(s * 1.3))
	if t % 300 == 150:
		player.position += Vector2(rng.randf_range(-120.0, 120.0), 0.0)
		teleported[player.get_instance_id()] = frame
	# Enemies drift down; leaving the arena frees them (queue_free).
	for e in enemies.duplicate():
		var n: Node2D = e["node"]
		if not is_instance_valid(n):
			enemies.erase(e)
			continue
		n.position += Vector2(float(e["vx"]) * DT + sin(s * 2.0 + float(e["phase"])) * 0.8, 40.0 * DT)
		if n.position.y > ARENA.end.y + 40.0:
			_kill_enemy(e, false)
	# The boss's holder turns and breathes; the boss teleports once a cycle.
	if lv.has("boss_holder") and is_instance_valid(lv["boss_holder"]):
		var h: Node2D = lv["boss_holder"]
		h.rotation += 0.01
		h.scale = Vector2.ONE * (1.0 + 0.25 * sin(s * 1.7))
	# The script of one cycle.
	if t < 400: # waves
		if t % 90 == 0 and not skip.has("waves"):
			for k in 3:
				_spawn_enemy(["ring", "spiral", "rain"][k])
		if t == 1 and not skip.has("gun"):
			(lv["gun"] as BulletSpawner2D).shooting_enabled = true
		if t == 300:
			_bomb()
	elif t < 760: # the boss
		if t == 400 and not skip.has("boss"):
			_make_boss()
		if t == 600 and lv.has("boss"):
			var spiral: BulletSpawner2D = (lv["boss"] as Node).get_node("Spiral")
			_teleport_with_bullets(spiral, Vector2(60, 0))
			teleported[(lv["boss"] as Node).get_instance_id()] = frame
		if t == 700:
			_bomb()
		if t == 759:
			_free_boss()
	elif t < 960: # emitters, splits, time scale, pickups
		if t % 60 == 0:
			if not skip.has("split"):
				_spawn_enemy("split")
			if not skip.has("emitter"):
				_spawn_enemy("emitter")
		if t == 800:
			base_time_scale = 0.5
			f.time_scale = base_time_scale
		if t == 860:
			base_time_scale = 1.5
			f.time_scale = base_time_scale
		if t == 900:
			base_time_scale = 1.0
			f.time_scale = base_time_scale
			f.convert_all_bullets_to_pickups(_pickup(), player, PLAYER_BITS)
	elif t < 1040: # pauses and teleports
		if t == 960:
			get_tree().paused = true
			freeze_frames = 20
		if t == 980:
			get_tree().paused = false
			resumed_frame = frame
		if t == 1000:
			f.set_is_factory_processing_bullets(false)
			freeze_frames = 15
		if t == 1015:
			f.set_is_factory_processing_bullets(true)
			resumed_frame = frame
		if t == 1020:
			f.despawn_bounds_rect = ARENA.grow(-200.0)
		if t == 1030:
			f.despawn_bounds_rect = ARENA.grow(48.0)
			for e in enemies:
				var sp: BulletSpawner2D = (e["node"] as Node).get_node("Gun")
				_teleport_with_bullets(sp, Vector2(0, 40))
				teleported[(e["node"] as Node).get_instance_id()] = frame
	else: # wind down
		if t == 1040:
			for sp in spawners:
				if is_instance_valid(sp):
					sp.shooting_enabled = false
			for e in enemies.duplicate():
				_kill_enemy(e, false)
			f.end_lasers_in_rect(ARENA.grow(2000.0), false, PLAYER_BITS)


## A bomb: every bullet that can hit the player within 220 px is cleared, and
## exactly those (counted independently first).
func _bomb() -> void:
	var f: BulletFactory2D = lv["factory"]
	var center := (lv["player"] as Node2D).global_position
	var expected := 0
	for v in f.get_active_volleys():
		if (v.get_collision_mask() & PLAYER_BITS) == 0:
			continue
		for i in v.get_amount_bullets():
			if v.is_bullet_status_enabled(i) and v.get_bullet_transform(i).origin.distance_to(center) <= 220.0:
				expected += 1
	var cleared := f.clear_bullets_in_circle(center, 220.0, PLAYER_BITS)
	if cleared != expected:
		_problem("the bomb cleared %d bullets, %d were in reach" % [cleared, expected])
	_stat("bombed", cleared)


# ---- Per-frame oracles -------------------------------------------------------------

func _snapshot() -> Dictionary:
	var out := {}
	var f: BulletFactory2D = lv["factory"]
	for v in f.get_active_volleys():
		var role := ""
		var owner_sp = v.get_owner_spawner()
		if is_instance_valid(owner_sp):
			role = String(owner_sp.get_meta(&"soak_role", ""))
		var base := "%d:%d:" % [v.get_instance_id(), v.get_life_id()]
		for i in v.get_amount_bullets():
			if v.is_bullet_status_enabled(i):
				out[base + str(i)] = [v.get_bullet_transform(i).origin, v.get_bullet_velocity(i), role]
	return out


func _check_motion(before: Dictionary, after: Dictionary, frozen: bool, scale: float) -> void:
	var frozen_checked := 0
	var ballistic_checked := 0
	for k in before:
		if not after.has(k):
			continue
		var a: Array = before[k]
		var b: Array = after[k]
		if frozen:
			frozen_checked += 1
			if (b[0] as Vector2) != (a[0] as Vector2):
				_problem("%s bullet %s moved during a freeze (%s -> %s, velocity %s)" % [a[2], k, a[0], b[0], a[1]])
				return
		elif a[2] == "enemy_rain" and prev_prev_ids.has(k):
			ballistic_checked += 1
			var want: Vector2 = (a[0] as Vector2) + (a[1] as Vector2) * DT * scale
			if (b[0] as Vector2).distance_to(want) > 0.01:
				_problem("ballistic bullet %s moved %s, velocity %s x dt x %s says %s" % [k, (b[0] as Vector2) - (a[0] as Vector2), a[1], scale, want - (a[0] as Vector2)])
				return
	_stat("checked:frozen", frozen_checked)
	_stat("checked:ballistic", ballistic_checked)


func _periodic_checks() -> void:
	var f: BulletFactory2D = lv["factory"]
	var books: Dictionary = f.debug_assert_no_dangling()
	if not books.get("ok", false):
		_problem("factory books: %s" % books.get("error", ""))
	var sum := 0
	for v in f.get_active_volleys():
		sum += v.get_active_bullet_count()
		var broken := broken_bullets(v, false)
		if not broken.is_empty():
			_problem("broken bullets: %s" % str(broken.slice(0, 3)))
	if sum != f.get_active_bullet_count():
		_problem("active bullets %d, the active volleys hold %d" % [f.get_active_bullet_count(), sum])
	var render := render_data_problems(lv["root"], 1.0e6)
	if not render.is_empty():
		_problem("render data: %s" % str(render.slice(0, 3)))
	for p in ledger.problem_list.slice(0, 3):
		_problem("ledger: " + p)
	ledger.problem_list.clear()


func _frame(c: int, t: int, record: bool) -> void:
	var f: BulletFactory2D = lv["factory"]
	var before := _snapshot()
	var frozen := freeze_frames > 0 or f.time_scale == 0.0
	var scale := f.time_scale
	# A hit-stop that runs out restores the scale at the start of this sweep:
	# the bullets move this tick, whatever a new hit inside it sets afterwards.
	var hitstop_ends := f.is_hit_stopping() and f.get_hit_stop_time_left() <= DT + 1e-9
	await idle(1)
	frame += 1
	if freeze_frames > 0:
		freeze_frames -= 1
	var after := _snapshot()
	if f.time_scale == scale and not hitstop_ends: # a hit-stop set inside the sweep freezes only the volleys after the hit
		_check_motion(before, after, frozen, scale)
	prev_prev_ids = before
	ledger.pull()
	_check_missed_hits()
	tick_usec.append(int(f.get_frame_stats().get("physics_tick_usec", 0)))
	if record:
		_record_hash(after)
	_game_tick(c, t)
	if frame % 60 == 0:
		_periodic_checks()


## The inverse of the reach check: a bullet that can hit the player and sits
## deep inside its hurtbox must hit it (or be gone) within 3 frames the bullet
## world runs (a physics step tests the pose, the next tick drains the hit).
func _check_missed_hits() -> void:
	var f: BulletFactory2D = lv["factory"]
	var player: Node2D = lv["player"]
	var running := not get_tree().paused and f.get_is_factory_processing_bullets()
	var now := {}
	for v in f.get_active_volleys():
		if (v.get_collision_mask() & PLAYER_BITS) == 0 or v.get_pickup_data() != null:
			continue
		for i in v.get_amount_bullets():
			if not v.is_bullet_status_enabled(i):
				continue
			var pose := v.get_bullet_transform(i)
			var r := BULLET_RADIUS * minf(absf(pose.get_scale().x), absf(pose.get_scale().y))
			if pose.origin.distance_to(player.global_position) < PLAYER_RADIUS + r - 2.0:
				var key := "%d:%d:%d" % [v.get_instance_id(), v.get_life_id(), i]
				if hit_keys.has(key):
					continue
				now[key] = int(overlaps.get(key, 0)) + (1 if running else 0)
				_stat("checked:overlap")
				if int(now[key]) > 3:
					_problem("bullet %s sat inside the player for %d frames without a hit (%s, player %s)" % [key, int(now[key]), pose.origin, player.global_position])
					now.erase(key)
					hit_keys[key] = true # report once
	overlaps = now


func _record_hash(snap: Dictionary) -> void:
	# Instance ids differ between runs: keep the poses in volley order, not ids.
	var poses := PackedStringArray()
	var f: BulletFactory2D = lv["factory"]
	for v in f.get_active_volleys():
		for i in v.get_amount_bullets():
			if v.is_bullet_status_enabled(i):
				var o := v.get_bullet_transform(i).origin
				poses.append("%.2f,%.2f" % [o.x, o.y])
	hash_input.append("%d|%d|%d|%d|%s" % [frame, int(game["player_hits"]), int(game["enemy_hits"]), int(game["graze"]), ";".join(poses)])


func _drain() -> void:
	var f: BulletFactory2D = lv["factory"]
	for k in 600:
		if f.get_active_bullet_count() == 0 and f.get_active_laser_count() == 0 and f.get_pending_split_count() == 0:
			break
		await idle(1)
		frame += 1
		ledger.pull()
	if f.get_active_bullet_count() != 0:
		_problem("the drain left %d bullets" % f.get_active_bullet_count())
	if f.get_active_laser_count() != 0:
		_problem("the drain left %d lasers" % f.get_active_laser_count())


func _objects() -> Array:
	return [int(Performance.get_monitor(Performance.OBJECT_COUNT)), int(Performance.get_monitor(Performance.OBJECT_NODE_COUNT)), int(Performance.get_monitor(Performance.OBJECT_RESOURCE_COUNT))]


func _prefab_data() -> BulletVolleyData2D:
	var e: Node = enemy_scene.instantiate()
	var d: BulletVolleyData2D = (e.get_node("Gun") as BulletSpawner2D).spawn_data
	e.free()
	return d


## Every property of a Resource as text (Arrays included).
func _data_print(data: Resource) -> Dictionary:
	var out := {}
	for prop in data.get_property_list():
		if int(prop["usage"]) & PROPERTY_USAGE_STORAGE:
			out[prop["name"]] = var_to_str(data.get(prop["name"]))
	return out


func _drain_audio() -> void:
	var last := -1
	var still := 0
	var t0 := Time.get_ticks_msec()
	while still < 3 and Time.get_ticks_msec() - t0 < 5000:
		OS.delay_msec(150)
		await idle(2)
		var now := int(Performance.get_monitor(Performance.OBJECT_COUNT))
		still = still + 1 if now == last else 0
		last = now


func _cycle(c: int) -> void:
	cycle = c
	for t in CYCLE:
		await _frame(c, t, false)
	await _drain()
	# Spawners of dead enemies are gone; keep the list to the living.
	spawners = spawners.filter(func(sp): return is_instance_valid(sp))
	# Every volley, laser and attachment is back in its pool; the pools
	# keep a high-water mark per exact key (pickup volleys are sized by the
	# bullets a conversion caught: one new key per new count, by design).
	# Empty them, then what is left is what the session retained.
	var f: BulletFactory2D = lv["factory"]
	var volleys := f.get_node("BulletVolleysContainer").get_child_count() if f.has_node("BulletVolleysContainer") else -1
	if volleys != f.debug_get_bullets_pool_amount():
		_problem("%d volleys exist after the drain, %d are pooled" % [volleys, f.debug_get_bullets_pool_amount()])
	pool_sizes.append(f.debug_get_bullets_pool_amount())
	f.free_bullets_pool()
	f.free_lasers_pool()
	f.free_attachments_pool()
	await idle(512) # the factory drops caches of freed data every 512 sweeps
	await _drain_audio()
	memory_samples.append(_objects())
	var now := _data_print(_prefab_data())
	for k in enemy_data_print:
		if now.get(k) != enemy_data_print[k]:
			_problem("the game's enemy spawn data changed: %s %s -> %s" % [k, str(enemy_data_print[k]).left(120), str(now.get(k)).left(120)])
	_periodic_checks()


func _teardown_level() -> void:
	ledger.detach()
	if is_instance_valid(lv.get("root")):
		var vp: Node = (lv["root"] as Node).get_parent()
		vp.queue_free()
	lv.clear()
	await idle(3)


## The first WINDOW frames of a fresh level, as one hash.
func _window_hash(seed_value: int) -> String:
	await _build_level(seed_value)
	hash_input.clear()
	for t in WINDOW:
		await _frame(0, t, true)
	var h := "\n".join(hash_input).sha256_text()
	await _teardown_level()
	return h


func test_a_game_session_stays_correct() -> void:
	var minutes := int(OS.get_environment("SOAK_MINUTES")) if OS.get_environment("SOAK_MINUTES").is_valid_int() else 0
	var cycles := 3 * maxi(1, minutes)
	var seed_value := int(OS.get_environment("SOAK_SEED")) if OS.get_environment("SOAK_SEED").is_valid_int() else 20261114
	interpolation_was = get_tree().physics_interpolation
	var h1: String = await _window_hash(seed_value)
	var h2: String = await _window_hash(seed_value)
	assert_eq(h1, h2, "two fresh levels with one seed play the same first %d frames" % WINDOW)
	await _build_level(seed_value)
	var t0 := Time.get_ticks_msec()
	for c in cycles:
		await _cycle(c)
	var wall_ms := Time.get_ticks_msec() - t0
	# The game's books: what the handlers counted is what the plugin reported.
	assert_eq(int(game["player_hp"]), 1000000 - int(game["player_hits"]), "player HP follows the hits")
	assert_gt(int(game["player_hits"]), 0, "the player got hit")
	assert_gt(int(game["enemy_hits"]), 0, "the enemies got hit")
	assert_gt(int(game["kills"]), 0, "enemies died")
	assert_gt(int(stats.get("pickups", 0)), 0, "pickups were collected")
	assert_eq(int(game["score"]), 5 * int(stats.get("pickups", 0)), "the score is the pickups collected")
	assert_gt(int(game["graze"]), 0, "the player grazed")
	assert_gt(int(game["laser_hits"]), 0, "the boss beam hit the player")
	assert_gt(int(stats.get("splits", 0)), 0, "bullets split")
	assert_gt(int(stats.get("bombed", 0)), 0, "the bombs cleared bullets")
	assert_gt(int(game["boss_kills"]), 0, "the boss died inside a hit handler")
	assert_gt(int(game["boss_phase_changes"]), 0, "the boss changed phase inside a hit handler")
	for c in cycles:
		# Player hits are a few per cycle (a cycle may dodge them all): the
		# missed-hit oracle proves none was lost instead.
		for what in ["grazes", "enemy_hits", "kills"]:
			assert_gt(int(stats.get("cycle%d:%s" % [c, what], 0)), 0, "cycle %d had %s (every cycle plays like the first)" % [c, what])
	# The oracles ran (a check that never runs proves nothing).
	assert_gt(int(stats.get("checked:frozen", 0)), 1000, "bullets were checked frozen during hit-stops and pauses")
	assert_gt(int(stats.get("checked:overlap", 0)), 0, "bullets overlapping the player were checked for their hit")
	assert_gt(int(stats.get("checked:ballistic", 0)), 1000, "ballistic bullets were checked against their velocity")
	assert_gte(int(stats.get("checked:placement", 0)), 8, "every spawner kind's first shot was checked against collect_spawn_transforms")
	# Memory: after the first (warm-up) cycle every cycle ends at the same counts.
	for k in range(2, memory_samples.size()):
		var a: Array = memory_samples[1]
		var b: Array = memory_samples[k]
		if absi(int(b[0]) - int(a[0])) > 1 or int(b[1]) != int(a[1]) or int(b[2]) != int(a[2]):
			_problem("memory grew: cycle 1 %s, cycle %d %s (objects, nodes, resources)" % [str(a), k, str(b)])
	for p in ledger.problems():
		_problem("ledger: " + p)
	var sorted := tick_usec.duplicate()
	sorted.sort()
	var p50: int = sorted[sorted.size() / 2] if not sorted.is_empty() else 0
	var p99: int = sorted[int(sorted.size() * 0.99)] if not sorted.is_empty() else 0
	print("BENCH soak: %d cycles, %d frames in %d ms; tick p50 %d us p99 %d us; %s; game %s; memory %s; pools %s" % [cycles, frame, wall_ms, p50, p99, str(stats), str(game), str(memory_samples), str(pool_sizes)])
	await _teardown_level()
	get_tree().physics_interpolation = interpolation_was
	assert_eq(fail_count, 0, "problems:\n" + "\n".join(fails))
