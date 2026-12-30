extends CanvasLayer
## The sound keys of a scene: M switches the sound off and on, comma and period
## make it quieter and louder. A small plate shows for a moment what they did.
## Instance sound_keys.tscn once per scene (the HUD of the examples and the
## games holds one). The setting is the volume of the Master bus, so it stays
## when the scene changes.

const STEP := 0.1

@onready var _plate: Control = $Plate
@onready var _label: Label = $Plate/Label
@onready var _hide_timer: Timer = $HideTimer


func _unhandled_key_input(event: InputEvent) -> void:
	if not event.pressed:
		return
	match event.physical_keycode:
		KEY_M:
			if not event.echo:
				AudioServer.set_bus_mute(0, not AudioServer.is_bus_mute(0))
				_show()
		KEY_COMMA:
			_change(-STEP)
		KEY_PERIOD:
			_change(STEP)


func _change(by: float) -> void:
	var volume := clampf(snappedf(db_to_linear(AudioServer.get_bus_volume_db(0)) + by, STEP), 0.0, 1.0)
	AudioServer.set_bus_volume_db(0, linear_to_db(volume))
	AudioServer.set_bus_mute(0, false)
	_show()


func _show() -> void:
	var percent := roundi(db_to_linear(AudioServer.get_bus_volume_db(0)) * 100.0)
	_label.text = "Sound off  (M)" if AudioServer.is_bus_mute(0) else "Sound  %d %%" % percent
	_plate.show()
	_hide_timer.start()
