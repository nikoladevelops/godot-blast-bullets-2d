extends BlastBenchmark
## volley_10k_flight with every feature switched on that has nothing to do:
## nobody to graze, chase or clash with, no hit to sound or split on, a zone
## that takes other bullets. Compare it with volley_10k_flight: what is on but
## idle must cost next to nothing.
func describe() -> String:
	return "10k bullets in flight, a dozen features on with nothing to do"

func setup() -> void:
	var shield := BulletZone2D.new()
	shield.response = BulletZone2D.RESPONSE_REFLECT
	shield.position = Vector2(960, 1200)
	shield.radius = 200.0
	shield.can_hit_mask = 1 << 20
	add_child(shield)
	var blade := BulletClash2D.new()
	blade.clash_layer = 1
	blade.clash_mask = 2
	var hit := BulletSoundData2D.new()
	hit.streams = [AudioStreamWAV.new()]
	hit.trigger = BulletSoundData2D.SOUND_ON_HIT
	var split := BulletSplitData2D.new()
	split.stages = [BulletSplitStage2D.new()]
	var zones: Array[GrazeZone2D] = [GrazeZone2D.new()]
	var life_times := PackedFloat64Array()
	life_times.resize(1000)
	life_times.fill(900.0)
	for i in 10:
		var d := ring_data(1000, Vector2(960 * (i % 5), 1200 * floori(i / 5.0)), 50.0, 60.0, 1000.0)
		d.bounce_mask = d.collision_mask
		d.gravity = Vector2(0, 100)
		d.gravity_delay_sec = 900.0
		d.fade_out_sec = 0.2
		d.all_bullet_life_times = life_times
		var v: BulletVolley2D = factory.spawn_volley(d)
		v.graze_set_zones(zones, &"nobody")
		v.homing_follow(BulletTargets2D.from_group(&"nobody"), 0.0, BulletVolley2D.HOMING_FOLLOW_EACH_NEAREST)
		v.clash_join(blade)
		v.sound_set_effects([hit])
		v.split_set_data(split, d)
