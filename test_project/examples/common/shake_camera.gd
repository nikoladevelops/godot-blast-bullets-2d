extends Camera2D
## The examples' camera: it keeps the usual view (top-left at the origin) and
## shakes when something calls Juice.shake(). Trauma decays by itself.

@export var max_offset := 18.0
@export var max_roll := 0.02
@export var decay := 1.6

var _trauma := 0.0
var _time := 0.0


func _ready() -> void:
	add_to_group(&"shake_camera")
	anchor_mode = Camera2D.ANCHOR_MODE_FIXED_TOP_LEFT
	# With physics interpolation on, a Camera2D must update in the physics step
	# (Godot overrides it with a warning otherwise).
	process_callback = Camera2D.CAMERA2D_PROCESS_PHYSICS
	ignore_rotation = false


func add_trauma(amount: float) -> void:
	_trauma = minf(_trauma + amount, 1.0)


func _physics_process(delta: float) -> void:
	_time += delta
	_trauma = maxf(_trauma - decay * delta, 0.0)
	var power := _trauma * _trauma
	offset = Vector2(sin(_time * 91.0), sin(_time * 77.0 + 1.3)) * max_offset * power
	rotation = sin(_time * 63.0 + 2.1) * max_roll * power
