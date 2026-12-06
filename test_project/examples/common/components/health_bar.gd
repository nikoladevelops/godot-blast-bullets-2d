extends Node2D
## A small health bar over a unit, shown once it is hurt. It listens to a
## HealthComponent and stays level while the unit turns (top_level).

@export var health: HealthComponent
@export var width := 28.0
## How far above the unit's origin it floats.
@export var lift := 20.0

@onready var _fill: ColorRect = $Fill


func _ready() -> void:
	top_level = true
	hide()
	_fill.size = Vector2(width, 3.0)
	_fill.position = Vector2(-width * 0.5, 0.0)
	health.changed.connect(_on_health_changed)
	_follow()


func _physics_process(_delta: float) -> void:
	_follow()


func _follow() -> void:
	global_position = get_parent().global_position + Vector2(0.0, -lift)


func _on_health_changed(_health: int, _max_health: int) -> void:
	visible = health.ratio() < 1.0 # a full bar says nothing
	_fill.scale.x = health.ratio()
