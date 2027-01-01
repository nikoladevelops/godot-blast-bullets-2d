extends Node2D

@export var pair: BulletVolleyData2D
@export var beam: LaserData2D
@onready var factory: BulletFactory2D = $Factory

var passed := true
var completed := 0
var start: int
var shot: BulletVolley2D
var laser: LaserVolley2D
var hits: Array = []
var damage: Array = []
var beams: Array = []
var fans: Array = []


func _on_hit(target: Object, volley: BulletVolley2D, index: int) -> void:
	var point := volley.get_bullet_transform(index).origin
	var frame := Engine.get_physics_frames() - start
	hits.append([index, target.name, point, frame, volley == shot])


func _on_damage(amount: float, source: Object) -> void:
	damage.append([amount, source])


func _on_laser(target: Object, volley: LaserVolley2D, index: int, point: Vector2) -> void:
	beams.append([target.name, volley == laser, index, point])


func _on_fired(volley: BulletVolley2D, index: int) -> void:
	var angles := []
	for i in volley.get_amount_bullets():
		angles.append(roundi(rad_to_deg(volley.get_bullet_direction(i).angle())))
	fans.append([index, Engine.get_physics_frames() - start, angles])


func _check(name_: String, ok: bool, details: String) -> void:
	completed += 1
	passed = passed and ok
	print("GODOTPP_CHECK_%s %s %s" % [name_, "ok" if ok else "failed", details])


func run() -> bool:
	factory.warm_up(pair)
	start = Engine.get_physics_frames()
	shot = factory.spawn_volley(pair)
	laser = factory.spawn_laser(beam, [Transform2D(0, Vector2(40, 240))])
	for i in 16:
		await get_tree().physics_frame
	# 600 px/s at 60 Hz. From x=40 the first overlap (radii 4 + 10) is x=130.
	var hit_ok: bool = hits.size() == 1 and hits[0].slice(0, 2) == [0, &"Target"] and hits[0].slice(3) == [10, true]
	hit_ok = hit_ok and hits[0][2].distance_to(Vector2(130, 60)) <= 0.01
	var contact := "no contact" if hits.is_empty() else "bullet %d hit %s at %s frame %d same volley %s" % hits[0]
	_check("HIT", hit_ok and $Target.health == 7,
		"%s expected (130, 60) +/-0.01 contacts %d damage %s health %s" % [contact, hits.size(), 10 - $Target.health, $Target.health])
	var active := shot.get_active_bullet_indexes()
	var miss := shot.get_bullet_transform(1).origin if 1 in active else Vector2.INF
	_check("MISS", active == PackedInt32Array([1]) and miss.distance_to(Vector2(190, 100)) <= 0.01,
		"bullet 1 at %s expected (190, 100) +/-0.01" % miss)
	_check("PATTERN", fans == [[1, 6, [-45, 0, 45]]], "at %s shot, frame, angles %s" % [$Gun.position, fans])
	_check("LASER", beams.size() == 1 and beams[0].slice(0, 3) == [&"LaserTarget", true, 0]
		and beams[0][3].distance_to(Vector2(140, 240)) <= 0.01 and $LaserTarget.health == 8,
		"target, same laser, beam, position %s expected (140, 240) +/-0.01 health %s" % [beams, $LaserTarget.health])
	_check("STATUS", $Target.has_status(&"marked"), "marked at %s" % $Target.position)
	_check("SIGNAL", damage == [[3.0, null]], "Target.damaged %s at %s" % [damage, $Target.position])
	if 1 in active:
		shot.disable_bullet(1)
	for i in 3:
		await get_tree().physics_frame
	var pooled := shot.is_pooled()
	pair.shared_bullet_speed_data.speed = 0
	var reused := factory.spawn_volley(pair)
	_check("POOL", pooled and reused == shot and not reused.is_pooled() and reused.get_active_bullet_count() == 2,
		"pooled %s reused %s at %s" % [pooled, reused == shot, reused.get_bullet_transform(0).origin])
	_resource()
	await _draw_check()
	return passed and completed == 9


func _resource() -> void:
	const PATH := "user://runtime_beam.tres"
	var error := ResourceSaver.save(beam, PATH)
	var loaded: LaserData2D
	if error == OK:
		loaded = ResourceLoader.load(PATH, "", ResourceLoader.CACHE_MODE_IGNORE)
		DirAccess.remove_absolute(PATH)
	_check("RESOURCE", loaded != null and loaded != beam and loaded.length == 200 and loaded.damage == 2,
		"LaserData2D save %s loaded length %s" % [error_string(error), loaded.length if loaded else "nothing"])


func _draw_check() -> void:
	if DisplayServer.get_name() == "headless":
		completed += 1
		print("GODOTPP_CHECK_DRAW skipped (headless)")
		return
	await RenderingServer.frame_post_draw
	var image := get_viewport().get_texture().get_image()
	var center := image.get_pixel(40, 60)
	var beside := image.get_pixel(56, 60)
	# The target starts magenta. After the hit its green tint must reach real pixels.
	var marked := image.get_pixel(140, 60)
	var tinted := marked.g > 0.6 and marked.r < 0.1 and marked.b < 0.1
	_check("DRAW", _magenta(center) and not _magenta(beside) and tinted,
		"(40, 60) %s expected magenta +/-0.02, (56, 60) %s expected outside tolerance, (140, 60) %s expected green renderer %s device %s driver %s %s" % [center, beside, marked,
		RenderingServer.get_current_rendering_method(), RenderingServer.get_video_adapter_name(),
		RenderingServer.get_current_rendering_driver_name(), RenderingServer.get_video_adapter_api_version()])


func _magenta(pixel: Color) -> bool:
	for i in 4:
		if absf(pixel[i] - Color.MAGENTA[i]) > 0.02:
			return false
	return true
