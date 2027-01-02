class_name InheritedSettings
extends RefCounted
## What a plugin node inherits from Godot (Node, CanvasItem, Node2D, Area2D,
## Control, MultiMeshInstance2D): every stored property of every node class, and
## of the level above them all, takes other values in a level where everything
## fights, from the start or while it runs, and gets its old value back. The
## suites test_inherited_settings_* deal the cases out (no test_ prefix here).
## - Nothing crashes or hangs, the books balance, no text but the known ones.
## - Only what Godot promises to stop something stops it (MAY_CHANGE).
## - With the old value back every part of the fight goes on as before: nothing
##   stays broken, not in the pools either.
## INHERITED_ALL=1 takes each case both ways, INHERITED_INTERPOLATION=1 with
## Godot's physics interpolation on, INHERITED_LOG=1 names each case.

const H := preload("res://tests/common/blast_test_helpers.gd")
const FOES := &"inherited_foes"
const CLASSES := ["Level", "BulletFactory2D", "BulletSpawner2D", "LaserSpawner2D", "BulletHurtbox2D", "BulletPlayer2D", "BulletActor2D",
	"ActorState2D", "BulletHealthBar", "BulletWave2D", "BulletTurret2D", "BulletZone2D", "BulletFormation2D", "BulletVolley2D", "LaserVolley2D", "BulletAttachment2D"]
const BASES := ["Node", "CanvasItem", "Node2D", "CollisionObject2D", "Area2D", "Control", "MultiMeshInstance2D"]
## These come and go with the shots: each one fired in the time gets the value.
const FIRED := ["BulletVolley2D", "LaserVolley2D", "BulletAttachment2D"]
## Switched off, somewhere else, turned, not to be hit: the fight may differ.
const MAY_CHANGE := ["process_mode", "position", "rotation", "scale", "skew", "top_level", "collision_layer", "collision_mask", "monitorable", "monitoring"]
const KNOWN := [
	"runs on the main thread only", "is_current_thread_safe_for_nodes", # test_main_thread
	"zero or singular scale", "every transform must be finite and invertible", # scale 0
]
const WINDOW := 40
const SETTLE := 12

var t # the running BlastTest
var level: Node2D
var world: Node2D
var fac: BulletFactory2D
var vital := {}
var texts := {}
var live: Array = [] # volleys and lasers
var every: Array = [] # [class, property, value] for each one fired


func _init(test) -> void:
	t = test


func _gun(name: String, laser := false) -> PatternSpawner2D:
	var g: PatternSpawner2D = LaserSpawner2D.new() if laser else BulletSpawner2D.new()
	g.name = name
	g.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
	g.helper_bullets_amount = 8
	g.helper_ring_radius = 5.0
	g.shoot_interval_sec = 0.1
	if laser:
		g.laser_data = H.make_laser(0.0, 0.0, 0.08)
		g.laser_data.damage = 1.0
	else:
		g.homing_enabled = false
		g.spawn_data = H.make_volley_data(8, 400.0, 0.4)
		g.spawn_data.monitorable = true
		g.spawn_data.damage = 1.0
		g.spawn_data.set_collision_mask_from_array([3])
	return g


func _box(n: BulletHurtbox2D, name: String, at: Vector2) -> BulletHurtbox2D:
	n.name = name
	n.position = at
	n.hit_radius = 20.0
	n.collision_layer = 4
	n.max_health = 100000.0
	return n


func _count(...a: Array) -> void:
	vital[a.back()] = int(vital.get(a.back(), 0)) + 1


func _build() -> void:
	seed(1)
	t.get_tree().physics_interpolation = OS.get_environment("INHERITED_INTERPOLATION") != ""
	world = Node2D.new()
	t.add(world)
	level = Node2D.new()
	level.name = "Level"
	world.add_child(level)
	fac = BulletFactory2D.new()
	fac.name = "BulletFactory2D"
	level.add_child(fac)
	level.add_child(_box(BulletHurtbox2D.new(), "BulletHurtbox2D", Vector2(70, 0)))
	var p := BulletPlayer2D.new()
	p.use_default_keys = false
	p.stays_on_screen = false
	p.invulnerable_sec = 0.0
	level.add_child(_box(p, "BulletPlayer2D", Vector2(-70, 0)))
	var a := BulletActor2D.new()
	a.seed = 1
	level.add_child(_box(a, "BulletActor2D", Vector2(0, 70)))
	a.add_to_group(FOES)
	var st := ActorState2D.new()
	st.name = "ActorState2D"
	st.move = ActorState2D.MOVE_STAY
	a.add_child(st)
	var ag := _gun("ActorGun")
	ag.spawn_data.set_collision_mask_from_array([9])
	st.add_child(ag)
	var bar := BulletHealthBar.new()
	bar.name = "BulletHealthBar"
	bar.trail_sec = 0.3
	a.add_child(bar)
	var w := BulletWave2D.new()
	w.name = "BulletWave2D"
	w.repeat = 50
	w.repeat_delay_sec = 0.05
	w.seed = 1
	var weak := _box(BulletActor2D.new(), "Weak", Vector2(0, -60))
	weak.max_health = 2.0
	w.add_child(weak)
	level.add_child(w)
	var turret := BulletTurret2D.new()
	turret.name = "BulletTurret2D"
	turret.position = Vector2(300, 0)
	turret.target_group = FOES
	level.add_child(turret)
	var tg := _gun("TurretGun")
	tg.homing_enabled = true
	tg.homing_target_source = BulletSpawner2D.HOMING_SOURCE_TURRET
	tg.homing_warn_when_no_target = false
	turret.add_child(tg)
	var z := BulletZone2D.new()
	z.name = "BulletZone2D"
	z.position = Vector2(60, 60)
	z.radius = 25.0
	level.add_child(z)
	var f := BulletFormation2D.new()
	f.name = "BulletFormation2D"
	f.position = Vector2(-300, 0)
	f.slot_count = 8
	f.radius = 30.0
	f.travel_speed = 900.0
	f.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
	f.auto_launch_interval_sec = 0.05
	level.add_child(f)
	var fg := _gun("FormationGun")
	fg.position = Vector2(-300, 0)
	level.add_child(fg)
	fg.formation_path = fg.get_path_to(f)
	var g := _gun("BulletSpawner2D")
	g.spawn_data.shared_bullet_attachment = t.make_probe_scene()
	level.add_child(g)
	var l := _gun("LaserSpawner2D", true)
	level.add_child(l)
	fac.volley_spawned.connect(func(v, owner): live.append(v); _dress(v); _count("volley of " + (owner.name if owner != null else "nobody")))
	l.laser_fired.connect(func(x, _n): live.append(x); _dress(x); _count("laser_fired"))
	for pair in [["BulletHurtbox2D", "damaged"], ["BulletPlayer2D", "damaged"], ["BulletActor2D", "damaged"], ["BulletWave2D", "enemy_spawned"],
			["BulletTurret2D", "locked_on"], ["BulletZone2D", "bullets_entered"], ["BulletFormation2D", "bullet_seated"], ["BulletFormation2D", "bullet_launched"]]:
		var n := level.get_node(pair[0])
		n.connect(pair[1], _count.bind("%s.%s" % pair))


func _dress(v: Node) -> void:
	if every.is_empty():
		return
	if every[0] == "BulletAttachment2D":
		if v is BulletVolley2D:
			for i in v.get_amount_bullets():
				if v.bullet_get_attachment(i) != null:
					v.bullet_get_attachment(i).set(every[1], every[2])
	elif v.get_class() == every[0]:
		v.set(every[1], every[2])


## The volleys and lasers in flight that show no bullet at all.
func _invisible() -> int:
	var out := 0
	for v in live:
		if is_instance_valid(v) and not v.is_pooled() and (not v.visible or (v is BulletVolley2D and (v.multimesh == null or v.multimesh.mesh == null))):
			out += 1
	return out


func _target(cls: String) -> Node:
	match cls:
		"Level": return level
		"ActorState2D", "BulletHealthBar": return level.get_node("BulletActor2D/" + cls)
	return level.get_node(cls)


func _texts() -> void:
	for err in t.get_errors():
		if not err.handled:
			err.handled = true
			var s := str(err.code).left(170)
			texts[s] = int(texts.get(s, 0)) + 1


func _frames(n: int) -> Dictionary:
	vital = {}
	for i in n:
		await t.get_tree().physics_frame
	_texts()
	return vital


func _values(cls: String, p: Dictionary, now: Variant) -> Array:
	match int(p.type):
		TYPE_BOOL: return [not now]
		TYPE_INT:
			if p.hint == PROPERTY_HINT_ENUM:
				return SettingsFight.ids(p.hint_string).filter(func(x): return x != now)
			return [0, 100, -100] if String(p.name).contains("priority") or String(p.name).contains("order") else [0, 5]
		TYPE_FLOAT: return [0.0, 3.0]
		TYPE_VECTOR2: return [Vector2.ZERO, Vector2(3, 3), Vector2(-1, 1)] if p.name == "scale" else [Vector2(40, 10)]
		TYPE_COLOR: return [Color(1, 1, 1, 0)]
		TYPE_OBJECT:
			if String(p.hint_string).contains("Material"): return [CanvasItemMaterial.new()]
			if p.name == "multimesh": return [null, MultiMesh.new()]
			if p.name == "texture": return [PlaceholderTexture2D.new()]
	return []


## Every case: [class, property, value].
static func cases(part: int, parts: int, values: Callable) -> Array:
	var out: Array = []
	for cls: String in CLASSES:
		var probe: Node = Node2D.new() if cls == "Level" else ClassDB.instantiate(cls)
		for base: String in BASES:
			if probe.is_class(base):
				for p in ClassDB.class_get_property_list(base, true):
					if p.usage & PROPERTY_USAGE_STORAGE and p.type != TYPE_NIL:
						for x in values.call(cls, p, probe.get(p.name)):
							out.append([cls, String(p.name), x])
		probe.free()
	return range(part, out.size(), parts).map(func(i): return out[i])


## The parts of the fight that `now` lost (or gained) against `usual`.
func _changed(now: Dictionary, usual: Dictionary) -> Array:
	return usual.keys().filter(func(k): return usual[k] >= 4 and (now.get(k, 0) < 0.5 * usual[k] or now.get(k, 0) > 1.8 * usual[k]))


## [the counts with the value, with the old one back, what was wrong].
func _fight(c: Array, from_the_start: bool) -> Array:
	var wrong: Array = []
	live = []
	every = []
	texts = {}
	_build()
	await t.get_tree().process_frame
	if not from_the_start:
		await _frames(SETTLE + WINDOW)
	var fired: bool = c[0] in FIRED
	var n: Node = null if fired else _target(c[0])
	var old: Variant = null
	if fired:
		every = c
	elif c[1] != "":
		old = n.get(c[1])
		n.set(c[1], c[2])
	await _frames(SETTLE)
	var during: Dictionary = await _frames(WINDOW)
	_check_books("with it", wrong)
	every = []
	if old != null or (n != null and c[1] != ""):
		n.set(c[1], old)
	await _frames(SETTLE + 20) # the last ones fired with it are gone
	var after: Dictionary = await _frames(WINDOW)
	_check_books("without it again", wrong)
	if _invisible() > 0:
		wrong.append("%d in flight show nothing" % _invisible())
	world.free()
	await t.get_tree().process_frame
	_texts()
	for text: String in texts:
		if not KNOWN.any(func(k): return text.contains(k)):
			wrong.append(text)
	return [during, after, wrong]


func _check_books(where: String, wrong: Array) -> void:
	var books: Dictionary = fac.debug_assert_no_dangling()
	if not books.ok:
		wrong.append("%s: books: %s" % [where, books.error])


func sweep(part: int, parts: int) -> Array[String]:
	var wrong: Array[String] = []
	var usual := {}
	for start in [true, false]:
		usual[start] = await _fight(["Level", "", null], start)
		if usual[start][2] != [] or usual[start][0].size() < 11:
			wrong.append("the fight itself: %s" % [usual[start]])
	var all := cases(part, parts, _values)
	for k in all.size():
		var c: Array = all[k]
		for start in ([true, false] if OS.get_environment("INHERITED_ALL") != "" else [k % 2 == 0]):
			var where := "%s.%s = %s, %s" % [c[0], c[1], c[2], "from the start" if start else "while it runs"]
			if OS.get_environment("INHERITED_LOG") != "": # to find a crash or a hang
				printerr("CASE ", where)
			var got: Array = await _fight(c, start)
			for text in got[2]:
				wrong.append("%s: %s" % [where, text])
			var other := _changed(got[0], usual[start][0])
			if not other.is_empty() and not c[1] in MAY_CHANGE:
				wrong.append("%s: another fight: %s" % [where, other])
			other = _changed(got[1], usual[start][1])
			if not other.is_empty():
				wrong.append("%s: the old value is back, the fight is not: %s" % [where, other])
	t.get_tree().physics_interpolation = false
	return wrong
