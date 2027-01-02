class_name SettingsFight
extends RefCounted
## Turns every inspector setting of a spawner off its default inside a small
## running fight and asks two things (not a suite: no test_ prefix):
## - is the fight still sound (books, invariants, the MixLedger rules, finite
##   bullets that move, no text the value does not deserve);
## - did the setting DO something: the same fight with this one setting at its
##   class default leaves another trace.
##
## The settings come from the property list, so a new one joins by itself. The
## inspector hides what has no effect yet; gates() finds the switches that show
## it, and the fight turns them on. A setting that needs more than its switches
## (a seed needs something random) gets a row in COMPANIONS; one that has no
## trace a headless run can read gets a row with its reason in NO_TRACE.

const B := preload("res://tests/common/blast_test_helpers.gd")
const FRAMES := 64
const FREED_AT := 52 # the gun goes, its last bullets see what becomes of them
const LIVE_AT := 9 # odd rounds turn the setting in the running fight
const FOES := &"foes"

## What every fight starts from (the class default is what a setting is compared with).
const BASE := {
	"bullet_factory_path": ^"../Factory",
	"pattern_source": PatternSpawner2D.PATTERN_FROM_HELPER_RING, "helper_bullets_amount": 7, "helper_ring_radius": 20.0,
	"shoot_interval_sec": 0.1, "homing_retarget_phase": 0.1, "homing_node_group": FOES, "graze_node_group": FOES,
	"helper_aimed_target_group": FOES, "laser_target_group": FOES, "sound_listener_node_group": FOES,
	"helper_path2d_path": ^"../Track",
}
## Every *_seed of a fight: with 0 (the default) a shot rolls anew, and nothing could be compared.
const SEED := 7
## setting (or the beginning of its name, with a *) -> what must be set too.
const COMPANIONS := {
	"sound_listener_node_name_*": {"sound_listener_node_name": "oe1"},
	"graze_node_name_*": {"graze_node_name": &"oe1", "graze_preview_during_runtime": true},
	"homing_node_name_*": {"homing_node_name": "oe1"},
	"laser_target_name_*": {"laser_target_node_name": "oe1"},
	"sound_listener_node_name_case_sensitive": {"sound_listener_node_name": "foe1"},
	"graze_node_name_case_sensitive": {"graze_node_name": &"foe1"},
	"homing_node_name_case_sensitive": {"homing_node_name": "foe1", "homing_max_targets": 4},
	"laser_target_name_case_sensitive": {"laser_target_node_name": "foe1"},
	"graze_*": {"graze_preview_during_runtime": true},
	"preview_*": {"show_preview_during_runtime": true},
	"preview_collision_ring_*": {"preview_draw_collision_rings": true},
	"show_pattern_preview": {"show_preview_during_runtime": true},
	"homing_mode": {"homing_max_targets": 3, "homing_distance_before_reached": 60.0, "homing_auto_pop_after_target_reached": true},
	"homing_children_recursive": {"homing_max_targets": 4, "homing_mode": BulletSpawner2D.HOMING_PER_BULLET},
	"homing_retarget_keeps_same_targets": {"homing_distance_before_reached": 90.0, "homing_retarget_interval_sec": 0.05},
	"homing_warn_when_no_target": {"homing_node_group": &"nobody"},
	"helper_grid_column_offset": {"helper_grid_rows_per_column": 3},
	"helper_path2d_closed": {"helper_path2d_distribution": 1},
	"orbiting_radius_linear_enabled": {"orbiting_radius_start": 20.0, "orbiting_radius_step": 5.0, "homing_smoothing": 40.0},
	"reload_jitter_seed": {"reload_jitter_sec": 0.05},
	"bullet_random_seed": {"bullet_position_jitter_max": 20.0},
	"time_scale_affects_volleys": {"time_scale": 0.5},
	"helper_corridor_aim_direction": {"helper_aimed_target_group": &""}, # a live target wins
	"helper_lattice_stagger_rows": {"helper_bullets_amount": 20},
	"helper_rain_drop_spacing": {"helper_bullets_amount": 30, "helper_rain_band_width": 100.0},
	"helper_waterfall_row_spacing": {"helper_bullets_amount": 30},
	"helper_outline_edge_margin": {"helper_bullets_amount": 17},
	"helper_path2d_overflow": {"helper_path2d_spacing": 70.0},
	"homing_per_bullet_smoothing_enabled": {"homing_smoothing_step": 3.0},
	"bullet_scale_mode": {"bullet_scale_min": 0.5, "bullet_scale_max": 2.0, "bullet_scale_min_xy": Vector2(0.5, 1), "bullet_scale_max_xy": Vector2(2, 1)},
	"helper_aimed_prediction*": {"helper_aimed_prediction": 1.0},
	"helper_grid_seed": {"helper_grid_jitter": 20.0},
	"helper_ring_seed": {"helper_ring_random_rotation": true},
	"helper_fan_seed": {"helper_fan_angle_jitter": 0.5},
	"helper_outline_layer_*": {"helper_outline_layer_count": 3, "helper_bullets_amount": 17, "helper_outline_layer_scale": 0.4},
	"helper_outline_corner_*": {"pattern_source": PatternSpawner2D.PATTERN_FROM_HELPER_RECTANGLE, "helper_bullets_amount": 12},
	"helper_outline_distribution": {"pattern_source": PatternSpawner2D.PATTERN_FROM_HELPER_POLYGON, "helper_bullets_amount": 10},
	"helper_outline_fill_min_spacing": {"helper_outline_fill_spacing": 60.0, "helper_bullets_amount": 60, "helper_circle_radius": 60.0},
	"spawn_position_offset_space": {"spawn_position_offset": Vector2(40, 10)},
	"max_shots_per_frame": {"shoot_interval_sec": 0.005},
	"max_live_lasers": {"shoot_interval_sec": 0.05},
	"movement_*": {"movement_progress_curve": null, "movement_duration_sec": 0.12, "movement_loop_mode": PatternSpawner2D.MOVEMENT_LOOP_LOOP, "movement_transition": Tween.TRANS_SINE},
	"inherit_movement_velocity": {"movement_duration_sec": 0.6, "@bolt": true},
	"movement_velocity_inherit_factor": {"movement_duration_sec": 0.6, "@bolt": true},
	"laser_retarget_interval_sec": {"@track": true},
	"shoot_outside_despawn_bounds": {"@bounds": Rect2(100, -300, 300, 600)},
}
## setting -> why no headless trace can show it.
const NO_TRACE := {
	"pattern_cache_mode": "the same shots by contract, only their cost differs",
}
const MORE_TURNS := 12 # tries until a setting shows an effect
## Texts a value may earn: documented hints about a setup that cannot work yet.
const DESERVED := [
	"streams is empty", "aims along the pattern", "needs homing_enabled", " is on but ", "movement_path is not a Path2D",
	"produced no transforms, volley skipped", "collect_spawn_transforms:", "no spawn_data assigned", "no laser_data assigned",
	"resolve_homing_targets:", "after that spawner was freed", "formation_path does not point at", "bullet_factory_path is empty and",
	"homing_take_control_of_texture_rotation is false", "helper_skip_indices holds an index outside",
	"laser_target_source is None", "the gaps cover the whole wall", "gap_width eats the whole wall", "helper_corridor_gap_width must be smaller", "degenerate outline", "fill_margin too large for the shape",
	"zero or singular scale", "every transform must be finite and invertible",
]

static var _runs: GDScript
static var _gates := {} # class -> {setting: [switches, property info]}

var t # the running BlastTest
var kind := ""
var rng := RandomNumberGenerator.new()
var world: Node2D
var factories: Array = []
var gun: PatternSpawner2D
var volleys: Array = []
var lasers: Array = []
var trace: Array = []
var problems: Array[String] = []
var label := ""
var spiced: Array[String] = []
var wild := false # the resources of the fight turn too
var aims := false
var special := "" # a kind of beam only some settings touch
var _tick := []
var _last := {} # bullet -> [place, ticks it stood still]
var _names := {}


func _init(test, spawner_class: String) -> void:
	t = test
	kind = spawner_class


# ---------------------------------------------------------------- the settings

## The numbers of an enum hint ("A,B:5,C" = 0, 5, 6).
static func ids(hint: String) -> Array:
	var out: Array = []
	var next := 0
	for option in hint.split(","):
		var parts := option.split(":")
		next = int(parts[1]) if parts.size() > 1 else next
		out.append(next)
		next += 1
	return out


static func _is_setting(p: Dictionary) -> bool:
	return p.usage & PROPERTY_USAGE_STORAGE and p.type != TYPE_NIL


## Every stored setting of the plugin's own classes.
static func settings(cls: String) -> Array:
	var out: Array = []
	for at in [cls, "PatternSpawner2D"]:
		for p in ClassDB.class_get_property_list(at, true):
			if _is_setting(p):
				out.append(String(p.name))
	return out


static func _shown(o: Object) -> Dictionary:
	var out := {}
	for p in o.get_property_list():
		if _is_setting(p) and p.usage & PROPERTY_USAGE_EDITOR:
			out[String(p.name)] = p
	return out


## setting -> [the switches that show it in the inspector, its property info].
static func gates(cls: String) -> Dictionary:
	if _gates.has(cls):
		return _gates[cls]
	var own := {}
	for name in settings(cls):
		own[name] = true
	var o: Object = ClassDB.instantiate(cls)
	var found := {}
	var shown := _shown(o)
	for name in shown:
		if own.has(name):
			found[name] = [{}, shown[name]]
	var queue: Array = [[{}, found.keys()]]
	while not queue.is_empty():
		var here: Array = queue.pop_front()
		var path: Dictionary = here[0]
		for k in path:
			o.set(k, path[k])
		shown = _shown(o)
		for name: String in here[1]:
			var p: Dictionary = shown.get(name, {})
			var values: Array = []
			if p.is_empty() or path.has(name):
				continue
			elif p.type == TYPE_BOOL:
				values = [not o.get(name)]
			elif p.type == TYPE_INT and p.hint == PROPERTY_HINT_ENUM:
				values = ids(p.hint_string)
			elif p.type == TYPE_NODE_PATH:
				values = [NodePath("../nobody")]
			var before: Variant = o.get(name)
			for value in values:
				if value == before:
					continue
				o.set(name, value)
				var now := _shown(o)
				var more: Dictionary = path.duplicate()
				more[name] = value
				var fresh: Array = []
				for other in now:
					if own.has(other) and not found.has(other):
						found[other] = [more, now[other]]
						fresh.append(other)
				if not fresh.is_empty():
					# Also the switches of the same family that were shown before.
					var family := name.get_slice("_", 0)
					queue.append([more, fresh + shown.keys().filter(func(n): return n != name and (n.begins_with(family) or n.ends_with("_enabled")))])
			o.set(name, before)
		var clean: Object = ClassDB.instantiate(cls)
		for k in path:
			o.set(k, clean.get(k))
		clean.free()
	o.free()
	_gates[cls] = found
	return found


# ---------------------------------------------------------------- the values

## A Resource of the class with a few of its own settings turned.
func _resource(cls: String) -> Resource:
	match cls:
		"BulletVolleyData2D":
			return _bullets()
		"LaserData2D":
			return _beam()
		"BulletSplitData2D":
			var stage := BulletSplitStage2D.new()
			stage.count = 3
			stage.split_after_sec = 0.1
			stage.child_data = B.make_volley_data(1, 260.0, 0.2)
			var split := BulletSplitData2D.new()
			split.stages = [stage]
			return split
		"BulletEmitterData2D":
			var emitter := BulletEmitterData2D.new()
			emitter.interval_sec = 0.1
			emitter.max_shots = 2
			return emitter
		"BulletEscort2D":
			var ride := BulletEscort2D.new()
			ride.spin_speed_degrees = 300.0
			ride.hunt_group = FOES
			return ride
		"BulletClash2D":
			var clash := BulletClash2D.new()
			clash.with_same_volley = true
			clash.radius_scale = 3.0
			return clash
		"BulletFlock2D":
			return B.make_flock(400.0, 2.0, 2.0)
		"GrazeZone2D":
			return B.make_graze_zone([70.0, 140.0])
		"BulletSoundData2D":
			return B.make_sound(rng.randi_range(0, 1) * BulletSoundData2D.SOUND_ON_LIFETIME_OVER)
		"LaserSoundData2D":
			return B.make_laser_sound(rng.randi_range(0, 3))
		"BulletModifiers2D":
			var more := BulletModifiers2D.new()
			more.extra_bullets = 2
			more.speed_scale = 1.3
			return more
		"LaserModifiers2D":
			var beams := LaserModifiers2D.new()
			beams.extra_beams = 2
			beams.width_scale = 2.0
			return beams
		"Gradient":
			var gradient := Gradient.new()
			gradient.colors = PackedColorArray([Color.RED, Color.BLUE])
			return gradient
		"Curve":
			var curve := Curve.new()
			curve.add_point(Vector2(0, 0.6))
			curve.add_point(Vector2(1, 0.1))
			return curve
	return ClassDB.instantiate(cls)


static var _node_properties := {}


## Turns a few settings of a resource inside their inspector ranges.
func _spice(res: Object, how_many := 3) -> void:
	if _node_properties.is_empty():
		for p in ClassDB.class_get_property_list(&"Node2D"):
			_node_properties[String(p.name)] = true
	var shown := _shown(res)
	for name in shown.keys(): # the plugin's own: Godot's thread group is no setting of ours
		if _node_properties.has(name):
			shown.erase(name)
	for i in how_many:
		var name: String = pick(shown.keys())
		var p: Dictionary = shown[name]
		if name.begins_with("resource_") or name.contains("sec") or (p.type != TYPE_BOOL and p.type != TYPE_COLOR and p.hint != PROPERTY_HINT_ENUM and p.hint != PROPERTY_HINT_RANGE):
			continue
		var x: Variant = value(p, name, res.get(name), 3)
		if p.type == TYPE_INT and p.hint == PROPERTY_HINT_RANGE:
			x = mini(x, 12) # amounts
		res.set(name, x)
		spiced.append("%s.%s = %s" % [res.get_class(), name, x])


func _path(name: String, cls: String) -> NodePath:
	if name.contains("children_parent"):
		return ^"../Foes"
	match cls:
		"BulletFactory2D": return ^"../Factory2"
		"Path2D": return ^"../Track"
		"BulletFormation2D": return ^"../Formation"
		"PatternSpawner2D", "BulletSpawner2D", "PatternSpawner2D,BulletSpawner2D": return ^"../Helper"
	return ^"../Markers" if name == "transforms_generator" else ^"../Foes/Foe1"


## Values for the hidden scale of a number without a range in the inspector.
func _number(name: String, d: float) -> float:
	var step := 40.0
	if name.contains("deg") or name.contains("spin"):
		step = 70.0
	elif name.contains("sec") or name.contains("interval") or name.contains("prediction"):
		step = 0.12
	elif name.contains("rotation") or name.contains("angle") or name.contains("arc") or name.contains("spread") or name.contains("phase"):
		step = 0.8
	elif name.contains("scale") or name.contains("stagger"):
		step = 0.6
	return pick([0.0, d * 0.5, d * 2.0, d + step, d + step * rng.randf(), d - step, step])


## Whatever the setting needs so that it can do something: its switches, the
## resources and nodes of its family, its row in COMPANIONS.
func _setup_for(name: String) -> Dictionary:
	var found := gates(kind)
	var out := BASE.duplicate()
	for k in out.keys():
		if not found.has(k):
			out.erase(k)
	for k: String in found:
		if k.ends_with("_seed"):
			out[k] = SEED
	var path: Dictionary = found[name][0].duplicate()
	for k in path:
		if path[k] is NodePath:
			path[k] = _path(k, found[k][1].hint_string)
	out.merge(path, true)
	if name.ends_with("_enabled") or name in ["homing_target_source", "laser_target_source", "graze_target_source", "sound_listener_source"]:
		path[name] = null
	for k: String in path:
		var family := k.get_slice("_", 0)
		for other: String in found:
			var p: Dictionary = found[other][1]
			if other.begins_with(family) and not out.has(other) and not found[other][0].is_empty() and (p.type in [TYPE_OBJECT, TYPE_NODE_PATH] or p.type == TYPE_ARRAY) and _within(found[other][0], path):
				out[other] = value(p, other, _default(other), 2)
	for k: String in COMPANIONS:
		if name == k or (k.ends_with("*") and name.begins_with(k.trim_suffix("*"))):
			out.merge(COMPANIONS[k], true)
	return out


static func _within(small: Dictionary, big: Dictionary) -> bool:
	for k in small:
		if not big.has(k) or (small[k] is not NodePath and big[k] != null and typeof(big[k]) == typeof(small[k]) and big[k] != small[k]):
			return false
	return true


func _default(name: String) -> Variant:
	return ClassDB.class_get_property_default_value(kind, name)


## A value the setter takes: tried on a spawner outside the fight. A refusal is
## fine only for a number whose limits the inspector does not show.
func _accepted(name: String, turn: int) -> Variant:
	var p: Dictionary = gates(kind)[name][1]
	var d: Variant = _default(name)
	var scratch: Object = ClassDB.instantiate(kind)
	var out: Variant = null
	for attempt in 12:
		var x: Variant = value(p, name, d, turn + (attempt if turn < 2 else 0))
		_set_on(scratch, name, x)
		var refused := false
		for err in t.get_errors():
			if not err.handled:
				err.handled = true
				refused = refused or str(err.code).contains("keeping the old value")
				if p.hint != PROPERTY_HINT_NONE:
					_problem("the inspector offers %s = %s: %s" % [name, x, err.code])
		var got: Variant = scratch.get(name)
		if not refused and typeof(got) == typeof(d) and got == d:
			continue # one end of the range is the default
		if not refused:
			out = x
			break
	scratch.free()
	return out


## How many other settings are turned with it: none, or two to five.
static func others(turn: int) -> int:
	return 0 if turn % 6 < 2 else turn % 6


## One setting, one turn: the same fight without and with it, among other
## settings turned in both. `control` leaves it at its default in both: a
## difference then is a fight that does not replay, not an effect.
static func duel(test, cls: String, name: String, turn: int, alone := false, control := false) -> Dictionary:
	var a := SettingsFight.new(test, cls)
	var found := gates(cls)
	a.rng.seed = hash([cls, name, turn])
	a.label = "%s.%s turn %d" % [cls, name, turn]
	var x: Variant = a._accepted(name, turn)
	var out := {"turned": x != null, "effect": false, "problems": a.problems}
	if x == null:
		return out
	var setup := a._setup_for(name)
	var path: Dictionary = found[name][0]
	var switches := {}
	for k in found:
		for s in found[k][0]:
			switches[s] = true
	var near: Array = found.keys().filter(func(k: String) -> bool:
		return k != name and not setup.has(k) and not (switches.has(k) and not k.ends_with("_enabled")) and not k in ["shooting_enabled", "max_volleys"] and _within(found[k][0], path))
	var family: Array = near.filter(func(k: String) -> bool: return k.begins_with(name.get_slice("_", 0)))
	var mixed: Array[String] = []
	for i in (0 if alone else others(turn)):
		var other: String = a.pick(family if i % 2 == 0 and not family.is_empty() else near)
		var y: Variant = a._accepted(other, 2 + turn)
		if y != null and not setup.has(other):
			setup[other] = y
			mixed.append(other)
	setup[name] = a._default(name) if not name.ends_with("_seed") else SEED
	setup["@wild"] = not mixed.is_empty()
	var run_seed := hash([name, turn]) & 0xffff
	if OS.get_environment("SETTINGS_LOG") != "": # to find a crash or a hang
		printerr("DUEL %s = %s in %s" % [a.label, x, setup])
	await a.run(run_seed, setup)
	var b := SettingsFight.new(test, cls)
	b.label = "%s = %s with %s" % [a.label, x if not x is Object else x.get_class(), mixed]
	var live := {name: x}
	var with_it := setup.duplicate()
	if control:
		live = {}
	elif turn % 2 == 0:
		with_it[name] = x
		live = {}
	await b.run(run_seed, with_it, live)
	out.effect = a.trace != b.trace
	out.problems = a.problems + b.problems.map(func(text): return "%s (resources: %s)" % [text, b.spiced])
	return out


## Every `parts`-th setting of both spawners: [class, name].
static func slice(part: int, parts: int) -> Array:
	var out: Array = []
	var only := OS.get_environment("SETTINGS_ONLY").split(",", false)
	for cls in ["BulletSpawner2D", "LaserSpawner2D"]:
		for name in settings(cls):
			out.append([cls, name])
	return range(part, out.size(), parts).map(func(i): return out[i]).filter(func(row): return only.is_empty() or row[1] in only)


## Turns the settings of a slice; returns what went wrong. Each is turned
## SETTINGS_SEEDS times (default 1, from turn SETTINGS_FROM on) and then on its
## own until it shows an effect. SETTINGS_OUT=<folder> writes the counts.
static func judge(test, rows: Array, part: int) -> Array[String]:
	var wrong: Array[String] = []
	var table: Array[String] = []
	var seeds := maxi(1, int(OS.get_environment("SETTINGS_SEEDS")))
	for row in rows:
		var cls: String = row[0]
		var name: String = row[1]
		if not gates(cls).has(name):
			wrong.append("%s.%s: no switch of the inspector ever shows it" % row)
			continue
		var from := int(OS.get_environment("SETTINGS_FROM")) if seeds > 1 else hash(name) % 6
		var turned := 0
		var effects := 0
		for k in seeds + MORE_TURNS:
			if k >= seeds and (effects > 0 or NO_TRACE.has(name)):
				break
			var got: Dictionary = await duel(test, cls, name, from + k, k >= seeds)
			turned += int(got.turned)
			effects += int(got.effect)
			wrong.append_array(got.problems)
		if turned == 0:
			wrong.append("%s.%s: no value was taken" % row)
		elif effects == 0 and not NO_TRACE.has(name):
			wrong.append("%s.%s: %d turns, and the fight never differed (dead? else a row in COMPANIONS or NO_TRACE)" % [cls, name, turned])
		table.append("%s\t%s\t%d\t%d" % [cls, name, turned, effects])
	if OS.get_environment("SETTINGS_OUT") != "":
		FileAccess.open(OS.get_environment("SETTINGS_OUT").path_join("settings.%d.tsv" % part), FileAccess.WRITE).store_string("\n".join(table) + "\n")
	return wrong


func pick(from: Array) -> Variant:
	return from[rng.randi() % from.size()]


## A value for the setting: the ends of its inspector range in the first two
## turns, anything between them later. Null: this type has none.
func value(p: Dictionary, name: String, d: Variant, turn: int) -> Variant:
	var hint := String(p.hint_string)
	match int(p.type):
		TYPE_BOOL:
			return not d
		TYPE_INT, TYPE_FLOAT:
			if p.hint == PROPERTY_HINT_ENUM:
				var others := ids(hint).filter(func(id): return id != d)
				return others[(turn + rng.randi() % 2) % others.size()]
			if p.hint == PROPERTY_HINT_RANGE:
				var ends := hint.split(",")
				var low := float(ends[0])
				var high := float(ends[1])
				var step := float(ends[2]) if ends.size() > 2 else 0.0
				var x := low if turn == 0 else high
				if turn >= 2:
					match turn % 3:
						0: x = low + (high - low) * rng.randf() # anywhere
						1: x = low + minf(high - low, 3.0 * maxf(absf(float(d) - low), 1.0)) * rng.randf() # near the default
						2: x = low + minf(high - low, maxf(step, 0.001) * rng.randi_range(1, 30 if p.type == TYPE_FLOAT else 3)) # a few steps
				if step > 0.0:
					x = clampf(low + snappedf(x - low, step), low, high)
				if hint.contains("greater_than") and x <= 0.0:
					x = step
				return int(x) if p.type == TYPE_INT else x
			if name.ends_with("_seed"):
				return SEED + 1 + rng.randi() % 100
			if p.type == TYPE_INT:
				return pick([0, 1, 2, 3, int(d) + 1, int(d) + 3, int(d) * 2, int(d) - 1])
			return _number(name, d)
		TYPE_VECTOR2:
			return Vector2(rng.randf_range(0.3, 3.0), rng.randf_range(0.3, 3.0)) * (60.0 if name.contains("offset") or name.contains("position") or name.contains("size") else 1.0)
		TYPE_COLOR:
			return Color(rng.randf(), rng.randf(), rng.randf(), rng.randf())
		TYPE_STRING, TYPE_STRING_NAME:
			return "Foe1" if name.contains("node_name") else ("few" if name.contains("filter") or turn % 2 else "others")
		TYPE_NODE_PATH:
			return _path(name, hint)
		TYPE_OBJECT:
			return _resource(hint)
		TYPE_PACKED_INT32_ARRAY:
			return PackedInt32Array([0, 2, rng.randi_range(3, 6)])
		TYPE_PACKED_FLOAT32_ARRAY:
			return PackedFloat32Array([0.5, 1.7, 2.5])
		TYPE_PACKED_VECTOR2_ARRAY:
			return PackedVector2Array([Vector2(90, 20), Vector2(-60, 70)])
		TYPE_ARRAY:
			var list: Array = (d as Array).duplicate()
			var element := hint.get_slice(":", hint.get_slice_count(":") - 1)
			for i in 3:
				list.append(Transform2D(rng.randf() * TAU, Vector2(40 * i, 25 * i)) if element == "Transform2D" else _resource(element))
			return list
	return null


# ---------------------------------------------------------------- the fight

func _bullets() -> BulletVolleyData2D:
	var d := B.make_volley_data(1, 330.0, 0.33)
	d.collision_shape = B.make_circle_shape(5.0)
	d.monitorable = true
	d.damage = 2.0
	d.bullet_max_collision_count = 2
	d.set_collision_mask_from_array([3, 6])
	d.is_life_time_over_signal_enabled = true
	d.effect_layers = [B.make_effect_layer(EffectLayerData2D.EFFECT_ON_DESTROY)]
	d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_PLASMA)
	d.look.layers = [LookParticles2D.new()] # a LookLayer2D
	d.hit_statuses = [BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)]
	if wild:
		_spice(d.look)
		for layer in d.look.layers:
			if layer is LookLayer2D:
				_spice(layer)
		_spice(d.hit_statuses[0])
	return d


func _beam() -> LaserData2D:
	var d := B.make_laser(0.03, 0.02, 0.12, 0.05, 260.0)
	d.collision_mask = 4 | 32
	d.wall_mask = 4
	d.hit_interval_sec = 0.05
	d.damage = 1.0
	d.lightning = LaserLightning2D.new()
	d.body_look = LaserBodyLook2D.new()
	d.muzzle_look = LaserSpriteLook2D.new()
	d.muzzle_look.frames = B.make_effect_frames(2)
	var flash := LaserEffectData2D.new()
	flash.effect = B.make_effect_layer(EffectLayerData2D.EFFECT_ON_DESTROY)
	d.effects = [flash]
	if aims:
		d.aim = LaserData2D.LASER_AIM_LOCK_ON
	if special == "@bolt": # flies on its own
		d.type = LaserData2D.LASER_BOLT
		d.speed = 500.0
		d.length = 30.0
		d.active_sec = 0.5
		d.follow_spawner = false
	elif special == "@track":
		d.aim = LaserData2D.LASER_AIM_TRACK
		d.turn_rate_degrees = 2000.0
		d.keep_tracking_when_active = true
		d.active_sec = 0.5
	if wild:
		for res in [d.lightning, d.body_look, d.muzzle_look, flash]:
			_spice(res)
	return d


## What a game does around the gun: a foe who joins, a bomb, bullets of a script that hunt.
func _events(frame: int) -> void:
	if frame == 14: # one more foe, close by: who scans how often?
		var late := BulletHurtbox2D.new()
		late.name = "Foe1_late"
		late.position = Vector2(30, -40)
		late.hit_radius = 10.0
		late.collision_layer = 32
		late.max_health = 1000.0
		late.on_death = BulletHurtbox2D.DEATH_NOTHING
		late.add_to_group(FOES)
		world.get_node("Foes").add_child(late)
	elif frame == 22:
		var bomb := BulletExplosion2D.new()
		bomb.radius = 90.0
		bomb.damage = 3.0
		if wild:
			_spice(bomb)
		factories[0].explode(bomb, Vector2(80, 0))
	elif frame == 26:
		var hunters: BulletVolley2D = factories[0].spawn_volley(B.make_flight_data(BulletPatterns2D.helper_generate_transforms_ring(3, Transform2D(0.0, Vector2(-40, -60)), 20.0), 150.0, 0.3))
		hunters.clash_join(_resource("BulletClash2D"))
		hunters.homing_follow(BulletTargets2D.from_group(FOES))


func _build() -> void:
	world = Node2D.new()
	world.name = "Fight"
	t.add(world)
	for i in 2:
		var f := BulletFactory2D.new()
		f.name = "Factory" if i == 0 else "Factory2"
		f.debug_set_collision_culling_verify(true)
		world.add_child(f)
		factories.append(f)
	var foes := Node2D.new()
	foes.name = "Foes"
	world.add_child(foes)
	for i in 4:
		var foe := BulletHurtbox2D.new()
		foe.name = ["Foe0", "Foe1", "foe1b", "Deep"][i]
		foe.position = [Vector2(95, 10), Vector2(-85, 45), Vector2(10, -110), Vector2(-50, 60)][i]
		foe.hit_radius = 12.0
		foe.collision_layer = 32
		foe.max_health = 1000.0
		foe.on_death = BulletHurtbox2D.DEATH_NOTHING
		foe.add_to_group(FOES)
		if i != 1:
			foe.add_to_group(&"few")
		if i >= 2:
			foe.add_to_group(&"others")
		foe.set_script(_runner())
		(foes if i < 3 else foes.get_child(0)).add_child(foe)
	var wall := StaticBody2D.new()
	wall.name = "Wall"
	wall.position = Vector2(170, 0)
	wall.collision_layer = 4
	var col := CollisionShape2D.new()
	col.shape = RectangleShape2D.new()
	col.shape.size = Vector2(20, 500)
	wall.add_child(col)
	world.add_child(wall)
	var track := Path2D.new()
	track.name = "Track"
	track.curve = Curve2D.new()
	for at in [Vector2(-60, 0), Vector2(30, 50), Vector2(80, -30)]:
		track.curve.add_point(at, Vector2(-20, 10), Vector2(20, -10))
	world.add_child(track)
	var ring := BulletFormation2D.new()
	ring.name = "Formation"
	ring.slot_count = 5
	ring.radius = 40.0
	ring.travel_speed = 900.0
	ring.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
	ring.auto_launch_interval_sec = 0.05
	world.add_child(ring)
	var walker := BulletPlayer2D.new() # a BulletCharacter2D
	walker.name = "Walker"
	walker.position = Vector2(-120, -60)
	walker.collision_layer = 32
	walker.max_health = 500.0
	walker.on_death = BulletHurtbox2D.DEATH_NOTHING
	walker.use_default_keys = false
	if wild:
		_spice(walker)
	world.add_child(walker)
	var markers := Node2D.new()
	markers.name = "Markers"
	_markers(markers, 3, 45.0)
	world.add_child(markers)
	var helper := BulletSpawner2D.new()
	helper.name = "Helper"
	helper.shooting_enabled = false
	helper.bullet_factory_path = ^"../Factory"
	helper.spawn_data = B.make_volley_data(2, 200.0, 0.2)
	helper.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
	helper.helper_ring_radius = 15.0
	helper.helper_bullets_amount = 2
	world.add_child(helper)


## A target that says how fast it is (aimed shots may lead it).
static func _runner() -> GDScript:
	if _runs == null:
		_runs = GDScript.new()
		_runs.source_code = "extends BulletHurtbox2D\nfunc get_velocity() -> Vector2:\n\treturn Vector2(0, 120)\n"
		_runs.reload()
	return _runs


func _markers(parent: Node2D, n: int, apart: float) -> void:
	for i in n:
		var marker := Marker2D.new()
		marker.position = Vector2(apart * i, 6.0 * i)
		marker.rotation = 0.5 * i
		parent.add_child(marker)


const OMIT := {"parent": true, "sound": true, "volley": true, "laser": true, "target_id": true,
	"frame": true, "rebuilds": true, "last_rebuild_usec": true, "epoch": true}


## An object as text that is the same in every run.
func _plain(x: Variant) -> Variant:
	if x is Object:
		if not is_instance_valid(x):
			return "freed"
		if x is BulletVolley2D or x is LaserVolley2D:
			_fetch(x)
		if x is BulletVolley2D:
			return "volley %d" % volleys.find(x)
		if x is LaserVolley2D:
			return "laser %d" % lasers.find(x)
		return String(x.name) if x is Node else x.get_class()
	if x is Array:
		return x.map(_plain)
	if x is Dictionary:
		var out := {}
		for k in x:
			if not OMIT.has(k):
				out[k] = _plain(x[k])
		return out
	return x


func _heard(...args: Array) -> void:
	_tick.append(str([args.back()] + args.slice(0, -1).map(_plain)))


# Only native factories and guns are observed. Their signal lists are fixed per class.
static var _signals := {}


func _listen(o: Object) -> void:
	var cls := o.get_class()
	if not _signals.has(cls):
		var names: Array[StringName] = []
		for s in o.get_signal_list():
			if ClassDB.class_has_signal("Node2D", s.name) or s.name == &"script_changed" or s.name == &"property_list_changed":
				continue
			names.append(s.name)
		_signals[cls] = names
	for name in _signals[cls]:
		o.connect(name, _heard.bind(String(name)))


func _fetch(x: Object) -> void:
	var list := volleys if x is BulletVolley2D else lasers
	if not list.has(x):
		list.append(x)


func _sample(frame: int) -> void:
	var gun_paused: bool = not volleys.is_empty() and is_instance_valid(gun) and gun.get("volley_time_scale") == 0.0
	for item in volleys:
		if not is_instance_valid(item) or item.is_pooled():
			continue
		var v: BulletVolley2D = item
		var paused: bool = gun_paused or v.time_scale == 0.0 or not v.can_process()
		_tick.append([v.z_index, v.modulate, v.get_look() != null])
		var id := v.get_instance_id()
		var life := v.get_life_id()
		var colors := v.is_using_bullet_colors()
		for i in v.get_amount_bullets():
			if not v.is_bullet_status_enabled(i):
				continue
			var pose: Transform2D = v.get_bullet_transform(i)
			var velocity: Vector2 = v.get_bullet_velocity(i)
			_tick.append([i, pose, velocity, v.get_bullet_life_time_left(i)])
			if colors:
				_tick.append(v.get_bullet_color(i))
			var key := [id, life, i]
			var before: Array = _last.get(key, [Vector2.INF, 0])
			var still: int = before[1] + 1 if pose.origin == before[0] and velocity.length() > 20.0 and not paused else 0
			_last[key] = [pose.origin, still]
			if still == 12 and v.get_formation() == null:
				_problem("frame %d: bullet %d of volley %d stands still at %s with velocity %s" % [frame, i, volleys.find(v), pose.origin, velocity])
		var bad: Array = t.broken_bullets(v)
		if not bad.is_empty():
			_problem("frame %d: broken bullets %s" % [frame, bad.slice(0, 3)])
		var state: Variant = v.debug_check_invariants()
		if state is Dictionary and not state.get("ok", true):
			_problem("frame %d: volley invariants: %s" % [frame, state])
	for l in lasers:
		if is_instance_valid(l) and not l.is_pooled():
			for beam in l.debug_get_draw_state(1.0):
				_tick.append(_plain(beam))
				for at: Vector2 in beam.points:
					if not at.is_finite():
						_problem("frame %d: a beam at %s" % [frame, at])
			var state: Variant = l.debug_check_invariants()
			if state is Dictionary and not state.get("ok", true):
				_problem("frame %d: laser invariants: %s" % [frame, state])
	if is_instance_valid(gun):
		_tick.append_array([gun.global_transform, gun.debug_get_preview_dot_points(), gun.debug_get_preview_arrows(),
			gun.debug_get_preview_track_points(), gun.debug_get_layer_rings(), _plain(gun.debug_get_graze_preview_circles()),
			_plain(gun.debug_get_preview_layers()), _plain(gun.debug_get_preview_stats()), _plain(gun.debug_get_graze_preview_stats()),
			gun.debug_get_run_frame_count()])
	for f in factories:
		_tick.append(_plain(f.debug_get_sound_offer_log()))
		_tick.append(_plain(f.debug_get_sound_log()))
		_tick.append(_plain(f.debug_get_effect_log()))
		_tick.append(_plain(f.debug_get_sound_voices()))
		f.debug_clear_sound_log()


func _problem(text: String) -> void:
	if problems.size() < 8:
		problems.append("[%s] %s" % [label, text])


## What was printed: part of the trace (a hint is an effect), and a problem
## unless the setup deserves it.
func _read_texts() -> void:
	for err in t.get_errors():
		if err.handled:
			continue
		err.handled = true
		var text := str(err.code)
		_tick.append(text)
		if not DESERVED.any(func(d): return text.contains(d)):
			_problem("%s: %s" % ["warning" if err.is_push_warning() else "error", text])


static func _set_on(o: Object, name: String, x: Variant) -> void:
	if x is Array: # into the typed list of the setting
		var typed: Array = (o.get(name) as Array).duplicate()
		typed.assign(x)
		x = typed
	o.set(name, x)


## The fight with these settings; `later` are turned while it runs.
func run(run_seed: int, now: Dictionary, later := {}) -> void:
	seed(run_seed)
	rng.seed = run_seed
	wild = now.get("@wild", false)
	aims = now.get("laser_target_source", 0) != 0 or later.has("laser_target_source")
	special = "@bolt" if now.has("@bolt") else ("@track" if now.has("@track") else "")
	_build()
	if kind == "BulletSpawner2D": # the pool is warm
		var plain := _bullets()
		plain.transforms = range(7).map(func(i: int) -> Transform2D: return Transform2D(0.0, Vector2(i, 0)))
		var key := VolleyPoolKey2D.make(7, PhysicsServer2D.SHAPE_CIRCLE)
		key.use_look = true
		factories[0].populate_bullets_pool(key, plain, 2)
	if now.has("@bounds"):
		factories[0].despawn_bounds_rect = now["@bounds"]
		factories[0].despawn_bounds_enabled = true
	factories[0].is_debugger_enabled = wild
	await t.get_tree().process_frame
	gun = ClassDB.instantiate(kind)
	gun.name = "Gun"
	gun.rotation = 0.4
	gun.set("spawn_data" if kind == "BulletSpawner2D" else "laser_data", _bullets() if kind == "BulletSpawner2D" else _beam())
	_markers(gun, 3, 30.0)
	for name: String in now:
		if not name.begins_with("@"):
			_set_on(gun, name, now[name])
	var ledger := MixLedger.new()
	for f in factories:
		f.debug_seed_cosmetic_rng(run_seed)
		f.debug_set_sound_log_enabled(true)
		f.volley_spawned.connect(func(v, _g): _fetch(v))
	ledger.entry_limit = 3 # sounds of one trigger
	ledger.attach(factories[0], [gun] if gun is BulletSpawner2D else [])
	for o in factories + [gun]:
		_listen(o)
	if gun is LaserSpawner2D:
		gun.laser_fired.connect(func(l, _n): _fetch(l))
	world.add_child(gun)
	for frame in FRAMES:
		if frame == LIVE_AT and is_instance_valid(gun):
			for name in later:
				_set_on(gun, name, later[name])
		if frame == FREED_AT and is_instance_valid(gun):
			gun.queue_free()
		_events(frame)
		await t.get_tree().physics_frame
		world.get_node("Foes").position = Vector2(12.0 * sin(frame * 0.2), 0.7 * frame)
		_sample(frame)
		ledger.pull()
		_read_texts()
		trace.append(hash(_tick))
		_tick = []
		if frame % 11 == 10:
			for f in factories:
				var books: Dictionary = f.debug_assert_no_dangling()
				if not books.ok:
					_problem("frame %d: books: %s" % [frame, books.error])
	await t.get_tree().process_frame
	for p in ledger.problems():
		_problem("ledger: " + p)
	ledger.detach()
	for f in factories:
		f.reset()
	_read_texts()
	world.free()
	await t.get_tree().process_frame
	_read_texts()
