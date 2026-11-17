extends PathFollow2D
## One creep walking the board's Path2D. Its Hurtbox (an Area2D on the enemy
## layer, in the group "creep") is what bullets and beams hit and what the
## towers' homing and laser targeting look for.

signal died(creep: PathFollow2D)
signal escaped(creep: PathFollow2D)

const Juice := preload("res://examples/common/juice.gd")
## type -> frames, sprite scale, hurtbox radius, health, speed (px/s), gold
const TYPES := {
	"scout": {"frames": "creep_scout", "scale": 0.20, "radius": 14.0, "hp": 6, "speed": 110.0, "gold": 6},
	"mite": {"frames": "creep_mite", "scale": 0.16, "radius": 9.0, "hp": 3, "speed": 150.0, "gold": 3},
	"guard": {"frames": "creep_guard", "scale": 0.22, "radius": 16.0, "hp": 18, "speed": 80.0, "gold": 10},
	"brute": {"frames": "creep_brute", "scale": 0.24, "radius": 18.0, "hp": 30, "speed": 55.0, "gold": 14},
	"titan": {"frames": "creep_titan", "scale": 0.24, "radius": 44.0, "hp": 420, "speed": 36.0, "gold": 150},
}

var type := "scout"
var health := 1
var max_health := 1
var speed := 100.0
var gold := 1
var hurtbox: Area2D
var _sprite: AnimatedSprite2D
var _bar: ColorRect
var _bar_root: Node2D


## Builds the creep (call before adding it to the Path2D).
func setup(creep_type: String, health_scale: float) -> void:
	type = creep_type
	var t: Dictionary = TYPES[type]
	max_health = maxi(roundi(t.hp * health_scale), 1)
	health = max_health
	speed = t.speed
	gold = t.gold
	loop = false
	rotates = true
	_sprite = AnimatedSprite2D.new()
	_sprite.sprite_frames = load("res://shared/kit/frames/%s.tres" % t.frames)
	_sprite.scale = Vector2(t.scale, t.scale)
	_sprite.play(&"default")
	add_child(_sprite)
	hurtbox = Area2D.new()
	hurtbox.name = "Hurtbox"
	hurtbox.collision_layer = 4 # the enemy layer: tower bullets and beams mask it
	hurtbox.collision_mask = 0
	hurtbox.add_to_group(&"creep")
	var shape := CollisionShape2D.new()
	var circle := CircleShape2D.new()
	circle.radius = t.radius
	shape.shape = circle
	hurtbox.add_child(shape)
	add_child(hurtbox)
	_bar = ColorRect.new() # a small health bar, shown once the creep is hurt
	_bar.color = Color(0.4, 1.6, 0.7)
	_bar.size = Vector2(t.radius * 2.0, 3.0)
	_bar.position = Vector2(-t.radius, -t.radius - 9.0)
	_bar_root = Node2D.new()
	_bar_root.top_level = true # it stays level while the creep turns
	_bar_root.visible = false
	_bar_root.z_index = 5
	_bar_root.add_child(_bar)
	add_child(_bar_root)


func _physics_process(delta: float) -> void:
	progress += speed * delta
	_bar_root.global_position = global_position
	if progress_ratio >= 1.0:
		escaped.emit(self)
		queue_free()


func take_damage(amount: int) -> void:
	if health <= 0:
		return
	health -= amount
	_bar_root.visible = true
	_bar.scale.x = clampf(float(health) / max_health, 0.0, 1.0)
	Juice.flash(_sprite, Color(3, 3, 3), 0.08)
	if health <= 0:
		# Out of the group at once: nothing targets a creep that is already gone.
		hurtbox.remove_from_group(&"creep")
		hurtbox.set_deferred(&"monitorable", false)
		died.emit(self)
		queue_free()
