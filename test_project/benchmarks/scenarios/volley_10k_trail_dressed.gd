extends "res://benchmarks/scenarios/volley_10k_trail.gd"
## volley_10k_trail with everything a layer can do per bullet: it stands off
## the bullet, is scaled, spins, runs through a color ramp and fades out.
func describe() -> String:
	return "10k bullets in flight, each with a spinning, tinted, fading trail layer"

func _layer() -> EffectLayerData2D:
	var layer := super()
	layer.offset = Vector2(-12, 0)
	layer.scale = Vector2(1.5, 1.5)
	layer.spin_degrees_per_sec = 90.0
	var ramp := Gradient.new()
	ramp.colors = PackedColorArray([Color.WHITE, Color.ORANGE_RED])
	layer.color_ramp = ramp
	layer.fade_in_sec = 0.2
	layer.fade_out_sec = 2000.0 # longer than the flight: the fade runs all the time
	return layer
