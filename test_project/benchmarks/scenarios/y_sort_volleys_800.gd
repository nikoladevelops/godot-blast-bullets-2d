extends BlastBenchmark
## A tower defense at its busiest: 800 small volleys of four looks (tinted,
## colored, dressed, plain) with 40 lasers and one-shot effects,
## y-sorted with 300 enemies.

var datas: Array = []
var foes: Array[Node2D] = []
var spark: EffectLayerData2D


func describe() -> String:
	return "800 volleys of 8 bullets, 40 lasers, effects and 300 enemies, y-sorted"


func setup() -> void:
	var world := Node2D.new()
	world.y_sort_enabled = true
	add_child(world)
	for i in 300:
		var foe := Node2D.new()
		foe.position = Vector2(rng.randf_range(-900, 900), rng.randf_range(-500, 500))
		world.add_child(foe)
		foes.append(foe)
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_bullets = true
	for look in 4:
		var d := H.make_flight_data(_spots(), 60.0, 2.0)
		if look == 1:
			d.use_bullet_colors = true
			d.bullet_colors = PackedColorArray([Color.RED, Color.CYAN])
			d.tile_bullet_colors = true
		if look == 2:
			d.look = BulletLook2D.create_preset(BulletLook2D.PRESET_FIREBALL)
		datas.append(d)
	spark = H.make_effect_layer(EffectLayerData2D.EFFECT_ON_HIT, 4)
	var laser := LaserData2D.new()
	laser.length = 500.0
	laser.active_sec = 1000.0
	laser.charge_sec = 0.0
	for i in 40:
		factory.spawn_laser(laser, [Transform2D(rng.randf_range(-PI, PI), Vector2(rng.randf_range(-800, 800), rng.randf_range(-400, 400)))])


func _spots() -> Array:
	var center := Vector2(rng.randf_range(-900, 900), rng.randf_range(-500, 500))
	return range(8).map(func(i: int) -> Transform2D: return Transform2D(TAU * i / 8.0, center + Vector2(20, 0).rotated(TAU * i / 8.0)))


func step(frame: int) -> void:
	for i in 7: # they live two seconds
		var d: BulletVolleyData2D = datas[(frame + i) % 4]
		d.transforms = _spots()
		var v: BulletVolley2D = factory.spawn_volley(d)
		if d == datas[3]:
			v.modulate = Color(0.5, 1, 0.5)
		factory.spawn_layer_effect(spark, d.transforms[0])
	for i in foes.size():
		foes[i].position.y += sin(frame * 0.05 + i)
	var stats: Dictionary = factory.debug_get_y_sort_stats() # draws them: without a window Godot would not
	if frame % 30 == 0:
		extra["rows"] = stats.rows
		extra["draw_usec"] = stats.usec
		extra["volleys"] = factory.get_active_volleys().size()
