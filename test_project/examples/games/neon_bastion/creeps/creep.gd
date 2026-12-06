extends PathFollow2D
## A creep walking the road (a PathFollow2D: add it to the road's Path2D). Its
## scene holds what it is made of: a Sprite, a Health, a Hurtbox in the group
## "creep" on the enemy layer (what tower bullets and beams hit, and what the
## towers' homing and laser targeting look for) and a HealthBar.

signal died(creep: PathFollow2D)
signal escaped(creep: PathFollow2D)

const FX := preload("res://examples/common/fx.gd")

## px per second along the road.
@export var speed := 100.0
## Paid when it dies.
@export var gold := 6
## Lives it takes when it reaches the core.
@export var core_damage := 1
## 0 small, 1 a ship, 2 a big one.
@export_range(0, 2) var explosion_size := 0

@onready var health: HealthComponent = $Health
@onready var hurtbox: HurtboxComponent = $Hurtbox


func _ready() -> void:
	health.died.connect(_on_died)


## Later waves are tougher.
func scale_health(factor: float) -> void:
	health.reset(maxi(roundi(health.max_health * factor), 1))


func _physics_process(delta: float) -> void:
	progress += speed * delta
	if progress_ratio >= 1.0:
		escaped.emit(self)
		queue_free()


func _on_died() -> void:
	hurtbox.disable() # out of the group at once: nothing targets a creep that is already gone
	var factory := FX.factory_of(self)
	if factory != null:
		FX.explosion(factory, global_position, explosion_size)
	died.emit(self)
	queue_free()
