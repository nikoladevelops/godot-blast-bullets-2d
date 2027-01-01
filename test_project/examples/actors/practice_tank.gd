extends BulletActor2D
## A tank to try things on. It moves, takes damage and wears its statuses by
## itself; this brings it back after its death and writes its statuses below it.

@export var back_after_sec := 1.2


func _ready() -> void:
	died.connect(func(_source: Object) -> void: create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS).tween_callback(revive.bind(0.0)).set_delay(back_after_sec))


func _physics_process(_delta: float) -> void:
	var lines := PackedStringArray()
	for status in get_statuses():
		var stacks := get_status_stacks(status.status_name)
		lines.append(String(status.status_name).capitalize() + (" x%d" % stacks if stacks > 1 else ""))
	$Names/Text.text = "\n".join(lines)
	$Names.global_position = global_position # top level: it does not turn with the tank
