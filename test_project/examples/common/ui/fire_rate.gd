extends PanelContainer
## How fast the guns of a scene fire: the mouse wheel or + and - make them
## faster and slower, the HUD shows the shots per second. Hand it any spawners:
## hud.fire_rate.control(player.weapons). It keeps each gun's own Shoot Interval
## Sec as the normal pace and divides it.

const STEP := 1.25
const SLOWEST := 0.25
const FASTEST := 6.0

## 1 = the pace the guns have in the inspector.
var pace := 1.0
var _guns := {} # gun -> its own interval
var _shown: PatternSpawner2D
@onready var _label: Label = $Line/Rate


## Takes over these guns at the pace of now (none: nothing to adjust). The first
## one is shown until show_gun() names another.
func control(guns: Array) -> void:
	_guns.clear()
	for gun: PatternSpawner2D in guns:
		_guns[gun] = gun.shoot_interval_sec
	visible = not guns.is_empty()
	if visible:
		_shown = guns[0]
		_apply()


func show_gun(gun: PatternSpawner2D) -> void:
	_shown = gun
	_write()


func _unhandled_input(event: InputEvent) -> void:
	if _guns.is_empty() or not event.is_pressed():
		return
	var way := 0
	if event is InputEventMouseButton:
		way = int(event.button_index == MOUSE_BUTTON_WHEEL_UP) - int(event.button_index == MOUSE_BUTTON_WHEEL_DOWN)
	elif event is InputEventKey:
		way = int(event.keycode in [KEY_PLUS, KEY_EQUAL, KEY_KP_ADD]) - int(event.keycode in [KEY_MINUS, KEY_KP_SUBTRACT])
	if way != 0:
		pace = clampf(pace * STEP ** way, SLOWEST, FASTEST)
		_apply()


func _apply() -> void:
	for gun: Variant in _guns:
		if is_instance_valid(gun):
			gun.shoot_interval_sec = _guns[gun] / pace
	_write()


func _write() -> void:
	if is_instance_valid(_shown):
		_label.text = "%s shots / s" % String.num(1.0 / _shown.shoot_interval_sec, 1)
