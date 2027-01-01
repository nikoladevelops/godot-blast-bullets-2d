extends "res://examples/actors/light_tank.gd"
## An enemy soldier of 22_y_sorting. Its origin is at its feet: that is the height
## everything in a y-sorted world is sorted at. It walks in circles, so it
## passes in front of the trees and behind them.

## Bursts at its chest, so its Y Sort Offset is at least the way from there to
## the feet: the burst shows in front of who bursts.
@export var burst: EffectLayerData2D

@onready var _chest: CollisionShape2D = $Shape


func _move(delta: float) -> void:
	var before := position.x
	_clock += delta * orbit_speed
	position = _home + Vector2(cos(_clock), sin(_clock)) * orbit
	var body: Sprite2D = $Body
	body.flip_h = position.x < before
	body.rotation = sin(_clock * 9.0) * 0.06


func _go_down() -> void:
	var factory := FX.factory_of(self)
	factory.spawn_layer_effect(burst, Transform2D(0.0, _chest.global_position))
	factory.play_sound(FX.EXPLOSION_SOUND, _chest.global_position)
	disable()
	hide()
	var back := create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	back.tween_interval(back_after_sec)
	back.tween_callback(_come_back)
