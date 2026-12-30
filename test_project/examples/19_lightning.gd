extends "res://examples/common/example.gd"
## Lightning: a LaserData2D with a LaserLightning2D in its Lightning slot draws
## as an electric arc. Both lasers of this scene share ONE LaserLightning2D
## (Looks), so a key press restyles every arc, also the ones on screen.
##   Coil/Spawner   chain lightning: it locks on to the tank its turret aims at
##                  and jumps on to four more (Chain Jumps, Chain Range).
##   Left click     BulletFactory2D.strike_lightning: a bolt from the sky onto
##                  the cursor, or onto the tank next to it.
## Q / E change the shape, T the texture, 1-9 the color. All of them are ready
## made; every knob behind them is in the inspector.

const COLORS: Array[LaserLightning2D.ColorPreset] = [
	LaserLightning2D.COLOR_BLUE, LaserLightning2D.COLOR_RED, LaserLightning2D.COLOR_GREEN,
	LaserLightning2D.COLOR_PURPLE, LaserLightning2D.COLOR_GOLD, LaserLightning2D.COLOR_CYAN,
	LaserLightning2D.COLOR_ORANGE, LaserLightning2D.COLOR_PINK, LaserLightning2D.COLOR_WHITE,
]
const SHAPES := LaserLightning2D.SHAPE_ZAP
const TEXTURES := LaserLightning2D.TEXTURE_FRAYED + 1
const SNAP_PX := 70.0

@export var looks: LaserLightning2D
@export var strike: LaserData2D
@export var thunder: LaserSoundData2D
@export var damage := 1

var downed := 0


func _ready() -> void:
	super()
	hud.set_hint("Click  strike      Q / E  shape      T  texture      1-9  color")
	# The strikes belong to nobody, so the factory reports their hits.
	factory.laser_hit.connect(_on_laser_hit)
	$Coil/Spawner.laser_hit.connect(_on_laser_hit)
	for tank: HurtboxComponent in $Tanks.get_children():
		tank.health.died.connect(func() -> void:
			downed += 1
			hud.set_counter("downed", "Downed", downed))
	_show_looks()


func guns() -> Array:
	return [$Coil/Spawner]


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.pressed and event.button_index == MOUSE_BUTTON_LEFT:
		strike_at(get_global_mouse_position())
	elif event is InputEventKey and event.pressed and not event.echo:
		_restyle(event.physical_keycode)


## A preset sets many knobs at once; the color and the shape mix freely.
func _restyle(key: Key) -> void:
	if key >= KEY_1 and key <= KEY_9:
		looks.apply_color_preset(COLORS[key - KEY_1])
	elif key == KEY_E:
		looks.apply_shape_preset(looks.get_matching_shape_preset() % SHAPES + 1 as LaserLightning2D.ShapePreset)
	elif key == KEY_Q:
		looks.apply_shape_preset(posmod(looks.get_matching_shape_preset() - 2, SHAPES) + 1 as LaserLightning2D.ShapePreset)
	elif key == KEY_T:
		looks.texture_style = (looks.texture_style + 1) % TEXTURES as LaserLightning2D.TextureStyle
	_show_looks()


func strike_at(at: Vector2) -> void:
	var sky := Vector2(at.x + randf_range(-160.0, 160.0), -30.0)
	var tank := _tank_near(at)
	# A node is followed while the strike lasts, a Vector2 stays put.
	var to: Variant = at
	if tank != null:
		to = tank
	factory.strike_lightning(sky, to, strike)
	factory.play_sound(thunder, at)
	factory.spawn_layer_effect(FX.SHOCKWAVE, Transform2D(0.0, at), 1.0, looks.color)
	Juice.shake(self, 0.25)


func _tank_near(at: Vector2) -> Node2D:
	var nearest: Node2D = null
	for tank: Node2D in $Tanks.get_children():
		if tank.visible and tank.global_position.distance_to(at) < (SNAP_PX if nearest == null else nearest.global_position.distance_to(at)):
			nearest = tank
	return nearest


func _on_laser_hit(target: Object, _laser: LaserVolley2D, _beam_index: int, at: Vector2) -> void:
	if target is HurtboxComponent:
		target.hit(damage)
		factory.spawn_layer_effect(FX.GLINT, Transform2D(randf() * TAU, at))


func _show_looks() -> void:
	hud.set_counter("shape", "Shape", _name_of(&"ShapePreset", looks.get_matching_shape_preset()))
	hud.set_counter("texture", "Texture", _name_of(&"TextureStyle", looks.texture_style))
	hud.set_counter("color", "Color", _name_of(&"ColorPreset", looks.get_matching_color_preset()))


func _name_of(list: StringName, value: int) -> String:
	var constant := ClassDB.class_get_enum_constants(&"LaserLightning2D", list)[value]
	return constant.get_slice("_", 1).capitalize()
