extends PanelContainer
## The frame rate at the top right, now and at its lowest, while tracking is on.

@export var on_theme: Theme = preload("res://test_lab/ui/btn_enabled_theme.tres")
@export var off_theme: Theme = preload("res://test_lab/ui/btn_disabled_theme.tres")

var _tracking := false
var _lowest := 0
@onready var _current_label: Label = $Lines/CurrentFPS
@onready var _low_label: Label = $Lines/LowFPS
@onready var _button: Button = $Lines/TrackFPSBtn


func _process(_delta: float) -> void:
	if not _tracking:
		return
	var fps := int(Engine.get_frames_per_second())
	if _lowest < 0 or fps < _lowest:
		_lowest = fps
		_low_label.text = "Lowest: %d" % fps
	_current_label.text = "FPS: %d" % fps


func _on_track_fps_pressed() -> void:
	_tracking = not _tracking
	_lowest = -1 # nothing measured yet
	_button.theme = on_theme if _tracking else off_theme
	_button.text = "Tracking FPS..." if _tracking else "Not Tracking FPS"
