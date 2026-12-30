extends Label
## A big centred banner ("PHASE 2", "WAVE 3"): fades in, holds, fades out
## and frees itself. The HUD instances banner.tscn for every announce().


func play(message: String, color: Color, hold_sec: float) -> void:
	text = message
	modulate = Color(minf(color.r, 1.0), minf(color.g, 1.0), minf(color.b, 1.0), 0.0)
	var t := create_tween()
	t.tween_property(self, "modulate:a", 1.0, 0.12)
	t.tween_interval(hold_sec)
	t.tween_property(self, "modulate:a", 0.0, 0.35)
	t.tween_callback(queue_free)
