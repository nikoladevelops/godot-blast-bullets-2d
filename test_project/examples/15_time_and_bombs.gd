extends "res://examples/common/example.gd"
## The bullet world's controls:
## - Hold Q: slow motion. BulletFactory2D.time_scale scales every bullet,
##   laser, timer and effect; your ship keeps its speed (matrix time).
## - B: a bomb. clear_bullets_in_circle removes the bullets around you; the
##   bullets_cleared signal says where they were (here: a glint on each).
## - The dashed frame is the factory's Despawn Bounds: bullets that leave it
##   are removed at once instead of flying on until their lifetime ends.

const BOMB_RADIUS := 230.0
const SLOW := 0.25

var cleared := 0


func _ready() -> void:
	super()
	hud.set_hint("Q  slow motion      B  bomb      WASD  move      Space  fire")
	hud.set_counter("time", "Time scale", "1.0")
	hud.set_counter("cleared", "Bullets bombed", 0)
	factory.bullets_cleared.connect(_on_bullets_cleared)
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _process(_delta: float) -> void:
	var wanted := SLOW if Input.is_physical_key_pressed(KEY_Q) else 1.0
	if not is_equal_approx(factory.time_scale, wanted) and not factory.has_meta(&"hit_stop"):
		factory.time_scale = wanted
		hud.set_counter("time", "Time scale", "%.2f" % wanted)


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if event.pressed and not event.echo and event.physical_keycode == KEY_B:
		bomb()


func bomb() -> int:
	FX.bomb(factory, player.global_position)
	return factory.clear_bullets_in_circle(player.global_position, BOMB_RADIUS, PLAYER_LAYER)


## One call per volley that lost bullets: `positions` are where they were.
func _on_bullets_cleared(positions: PackedVector2Array, _volley: BulletVolley2D, _bullet_indexes: PackedInt32Array) -> void:
	cleared += positions.size()
	hud.set_counter("cleared", "Bullets bombed", cleared)
	for at in positions:
		factory.spawn_layer_effect(FX.GLINT, Transform2D(randf() * TAU, at))
