extends CanvasLayer
## A space backdrop behind everything: hands the shader where the camera looks and how far it
## zooms, so the nebula and the stars scroll at their own parallax with any Camera2D (or none).

## How fast the nebula drifts, in px per second (the stars move four times as fast).
@export var drift := Vector2(-6.0, 3.0)

@onready var _rect: ColorRect = $Backdrop


func _ready() -> void:
	(_rect.material as ShaderMaterial).set_shader_parameter(&"drift", drift)


func _process(_delta: float) -> void:
	var view := get_viewport()
	var canvas := view.get_canvas_transform()
	var size := view.get_visible_rect().size
	var zoom := canvas.get_scale().x
	var mat := _rect.material as ShaderMaterial
	mat.set_shader_parameter(&"rect_size", size)
	mat.set_shader_parameter(&"camera_zoom", zoom)
	mat.set_shader_parameter(&"camera_center", canvas.affine_inverse() * (size * 0.5))
