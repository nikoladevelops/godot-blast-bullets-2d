extends CanvasLayer
## A dark slate workshop-bench backdrop behind everything: tracks the active Camera2D,
## supports stationary boards (Neon Bastion) or slow scrolling with subtle outer-margin
## workbench props (Void Runner, Starfall).

const PROP_BLUEPRINT := preload("res://shared/art/background/prop_blueprint.png")
const PROP_GEAR := preload("res://shared/art/background/prop_gear.png")
const PROP_RULER := preload("res://shared/art/background/prop_ruler.png")

## Scroll velocity in px/sec. Zero for stationary boards; negative Y scrolls downward.
@export var drift := Vector2.ZERO
## Tile scale of the slate slab texture (smaller = tighter flagstones).
@export var floor_scale := 0.78
## When true, places low-contrast workbench props strictly in the outer left/right margins.
@export var show_edge_props := false
## Opacity of the outer-margin props so they never compete with gameplay.
@export_range(0.0, 1.0) var prop_opacity := 0.42

var _scroll := Vector2.ZERO
var _props: Array[Dictionary] = []
@onready var _rect: ColorRect = $Backdrop
@onready var _edge_props: Node2D = $EdgeProps


func _ready() -> void:
	var mat := _rect.material as ShaderMaterial
	mat.set_shader_parameter(&"floor_scale", floor_scale)
	if show_edge_props:
		_build_edge_props()


func _process(delta: float) -> void:
	_scroll += drift * delta
	var view := get_viewport()
	var canvas := view.get_canvas_transform()
	var size := view.get_visible_rect().size
	var zoom := canvas.get_scale().x
	var mat := _rect.material as ShaderMaterial
	mat.set_shader_parameter(&"rect_size", size)
	mat.set_shader_parameter(&"camera_zoom", zoom)
	mat.set_shader_parameter(&"camera_center", canvas.affine_inverse() * (size * 0.5))
	mat.set_shader_parameter(&"scroll_offset", _scroll)
	if not _props.is_empty():
		_update_edge_props(delta, size)


func _build_edge_props() -> void:
	# Props sit strictly at the extreme left/right table margins (partially off-edge)
	# so the center fighting arena stays completely clean.
	var specs: Array[Dictionary] = [
		{tex = PROP_BLUEPRINT, side = -1, x_inset = -14.0, y_frac = 0.22, rot = -0.14, scale = 0.42},
		{tex = PROP_GEAR, side = 1, x_inset = -18.0, y_frac = 0.34, rot = 0.25, scale = 0.46},
		{tex = PROP_RULER, side = -1, x_inset = 22.0, y_frac = 0.78, rot = 1.54, scale = 0.44},
		{tex = PROP_GEAR, side = -1, x_inset = -26.0, y_frac = 1.18, rot = -0.4, scale = 0.36},
		{tex = PROP_BLUEPRINT, side = 1, x_inset = -18.0, y_frac = 0.92, rot = 0.18, scale = 0.38},
	]
	var size := get_viewport().get_visible_rect().size
	var span_y := maxf(size.y, 648.0) + 320.0
	for spec in specs:
		var sprite := Sprite2D.new()
		sprite.texture = spec.tex as Texture2D
		sprite.rotation = float(spec.rot)
		sprite.scale = Vector2.ONE * float(spec.scale)
		sprite.modulate = Color(0.82, 0.84, 0.88, prop_opacity)
		var x := float(spec.x_inset) if int(spec.side) < 0 else size.x - float(spec.x_inset)
		var y := fposmod(float(spec.y_frac) * span_y, span_y) - 160.0
		sprite.position = Vector2(x, y)
		_edge_props.add_child(sprite)
		_props.append({node = sprite, side = int(spec.side), x_inset = float(spec.x_inset)})


func _update_edge_props(delta: float, size: Vector2) -> void:
	var pad := 180.0
	var span_y := size.y + pad * 2.0
	var step_y := -drift.y * delta
	for entry in _props:
		var sprite: Sprite2D = entry.node
		var x := float(entry.x_inset) if int(entry.side) < 0 else size.x - float(entry.x_inset)
		var y := sprite.position.y + step_y
		if step_y > 0.0 and y > size.y + pad:
			y -= span_y
		elif step_y < 0.0 and y < -pad:
			y += span_y
		sprite.position = Vector2(x, y)
