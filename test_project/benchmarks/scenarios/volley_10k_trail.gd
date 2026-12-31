extends BlastBenchmark
## volley_10k_flight with one sprite trail layer (4 frames, 12 fps) on every
## bullet: compare its tick with volley_10k_flight, the rest is the trail.
func describe() -> String:
	return "10k bullets in flight, each with one sprite trail layer"

func setup() -> void:
	for i in 10:
		var d := ring_data(1000, Vector2(960 * (i % 5), 1200 * floori(i / 5.0)), 50.0, 60.0, 1000.0)
		d.effect_layers = [_layer()]
		factory.spawn_volley(d)

func _layer() -> EffectLayerData2D:
	return H.make_effect_layer(EffectLayerData2D.EFFECT_TRAIL_FOLLOW, 4)
