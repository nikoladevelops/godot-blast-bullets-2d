extends CanvasLayer
## The battlefield floor behind everything: tracks the active Camera2D,
## supports stationary boards (Neon Bastion) or slow scrolling with subtle outer-margin
## props (Void Runner, Starfall): the sprites below EdgeProps.

## Scroll velocity in px/sec. Zero for stationary boards; negative Y scrolls downward.
@export var drift := Vector2.ZERO
## Tile scale of the earth texture.
@export var floor_scale := 1.0
## Which piece of the ground this scene shows.
@export var floor_offset := Vector2.ZERO
## When true, low-contrast craters and sandbags lie in the outer left/right margins.
@export var show_edge_props := false
## Opacity of the outer-margin props so they never compete with gameplay.
@export_range(0.0, 1.0) var prop_opacity := 0.42

var _scroll := Vector2.ZERO
## Two scenes may overlap for a moment: the first one in remembers, the last one out puts back.
static var _grounds := 0
static var _interpolation_before := false
@onready var _floor: ShaderMaterial = $Backdrop.material
@onready var _edge_props: Node2D = $EdgeProps


## Every scene of this project stands on this ground, so it is the one place that makes them
## smooth on every monitor: Godot interpolates the nodes between physics ticks, and the
## factory (physics_interpolation = Follow Project, its default) the bullets and lasers. A
## game turns this on once in Project Settings (Physics > Common > Physics Interpolation).
func _enter_tree() -> void:
	if _grounds == 0:
		_interpolation_before = get_tree().physics_interpolation
	_grounds += 1
	get_tree().physics_interpolation = true


func _exit_tree() -> void:
	_grounds -= 1
	if _grounds == 0:
		get_tree().physics_interpolation = _interpolation_before


func _ready() -> void:
	_floor.set_shader_parameter(&"floor_scale", floor_scale)
	_edge_props.visible = show_edge_props
	_edge_props.modulate.a = prop_opacity
	_edge_props.spread(get_viewport().get_visible_rect().size)


func _process(delta: float) -> void:
	_scroll += drift * delta
	var canvas := get_viewport().get_canvas_transform()
	var size := get_viewport().get_visible_rect().size
	_floor.set_shader_parameter(&"rect_size", size)
	_floor.set_shader_parameter(&"camera_zoom", canvas.get_scale().x)
	_floor.set_shader_parameter(&"camera_center", canvas.affine_inverse() * (size * 0.5))
	_floor.set_shader_parameter(&"scroll_offset", _scroll + floor_offset)
	if show_edge_props:
		_edge_props.scroll(-drift.y * delta, size)
