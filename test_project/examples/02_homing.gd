extends "res://examples/common/example.gd"
## Bullets that chase: the Homing group of Turret/Spawner targets the node
## group "player". Hold the RIGHT mouse button and the spawner hunts the
## cursor instead: its homing source switches to Mouse (read every frame) and
## retarget_live_volleys() turns the bullets already flying at once.
##
## Why switch the source instead of calling home_live_volleys_to(cursor): the
## spawner retargets its live bullets every homing_retarget_interval_sec from
## its OWN source, so a one-off redirect would be undone within half a second.

@onready var spawner: BulletSpawner2D = $Turret/Spawner


func _ready() -> void:
	super()
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _unhandled_input(event: InputEvent) -> void:
	if event is InputEventMouseButton and event.button_index == MOUSE_BUTTON_RIGHT:
		set_chase_mouse(event.pressed)


func set_chase_mouse(on: bool) -> void:
	spawner.homing_target_source = BulletSpawner2D.HOMING_SOURCE_MOUSE if on else BulletSpawner2D.HOMING_SOURCE_NODE_GROUP
	spawner.retarget_live_volleys() # the bullets already flying follow the new source now
