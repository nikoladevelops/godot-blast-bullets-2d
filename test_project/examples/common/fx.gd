extends RefCounted
## Effects shared by the examples and the games. All of them go through the
## factory (BulletFactory2D.spawn_layer_effect and play_sound), so they pool,
## mix, pause and follow the factory's time scale like the bullets do.

const Juice := preload("res://examples/common/juice.gd")
const HIT_SPARK := preload("res://shared/kit/effects/hit_spark.tres")
const EXPLOSION := preload("res://shared/kit/effects/explosion.tres")
const EXPLOSION_SMALL := preload("res://shared/kit/effects/explosion_small.tres")
const EXPLOSION_BIG := preload("res://shared/kit/effects/explosion_big.tres")
const SHOCKWAVE := preload("res://shared/kit/effects/shockwave.tres")
const SHOCKWAVE_BIG := preload("res://shared/kit/effects/shockwave_big.tres")
const GLINT := preload("res://shared/kit/effects/graze_glint.tres")
const HIT_SOUND := preload("res://shared/kit/sounds/hit.tres")
const HURT_SOUND := preload("res://shared/kit/sounds/player_hurt.tres")
const EXPLOSION_SOUND := preload("res://shared/kit/sounds/explosion.tres")
const EXPLOSION_BIG_SOUND := preload("res://shared/kit/sounds/explosion_big.tres")
const BOMB_SOUND := preload("res://shared/kit/sounds/bomb.tres")
const GRAZE_SOUND := preload("res://shared/kit/sounds/graze.tres")


## A shot landing on something.
static func hit_spark(factory: BulletFactory2D, at: Vector2) -> void:
	factory.spawn_layer_effect(HIT_SPARK, Transform2D(randf() * TAU, at))
	factory.play_sound(HIT_SOUND, at)


static func player_hurt(factory: BulletFactory2D, at: Vector2) -> void:
	factory.spawn_layer_effect(SHOCKWAVE, Transform2D(0.0, at))
	factory.play_sound(HURT_SOUND, at)
	Juice.shake(factory, 0.45)
	Juice.hit_stop(factory, 0.09)


## size: 0 small (a car), 1 normal (a tank), 2 big (a boss).
static func explosion(factory: BulletFactory2D, at: Vector2, size := 1) -> void:
	var layer: EffectLayerData2D = [EXPLOSION_SMALL, EXPLOSION, EXPLOSION_BIG][clampi(size, 0, 2)]
	factory.spawn_layer_effect(layer, Transform2D(0.0, at)) # the layer turns it randomly
	if size >= 1:
		factory.spawn_layer_effect(SHOCKWAVE_BIG if size == 2 else SHOCKWAVE, Transform2D(0.0, at))
	factory.play_sound(EXPLOSION_BIG_SOUND if size == 2 else EXPLOSION_SOUND, at)
	Juice.shake(factory, [0.12, 0.3, 0.8][clampi(size, 0, 2)])


static func glint(factory: BulletFactory2D, at: Vector2) -> void:
	factory.spawn_layer_effect(GLINT, Transform2D(randf() * TAU, at))
	factory.play_sound(GRAZE_SOUND, at)


## A bomb going off around `at`: a big ring, a thump and a hit-stop.
static func bomb(factory: BulletFactory2D, at: Vector2) -> void:
	factory.spawn_layer_effect(SHOCKWAVE_BIG, Transform2D(0.0, at))
	factory.play_sound(BOMB_SOUND, at)
	Juice.shake(factory, 0.6)


## A boss going down: a chain of blasts over its body, then one big one.
static func boss_death(factory: BulletFactory2D, center: Vector2, radius := 60.0) -> void:
	# A tween owned by the factory: a scene change mid-chain stops it with the factory.
	var t := factory.create_tween()
	for i in 7: # seven small blasts 0.12 s apart, then the big one
		t.tween_callback(func() -> void:
			explosion(factory, center + Vector2.from_angle(randf() * TAU) * randf_range(0.2, 1.0) * radius, 1))
		t.tween_interval(0.12)
	t.tween_callback(func() -> void:
		explosion(factory, center, 2)
		Juice.hit_stop(factory, 0.12))


## The BulletFactory2D a node's bullets go to, wherever both sit in the scene:
## the nearest one found beside the node or beside one of its ancestors
## (like the plugin's own spawner fallback, placement does not matter).
static func factory_of(node: Node) -> BulletFactory2D:
	var at := node
	while at != null:
		for child in at.get_children():
			if child is BulletFactory2D:
				return child
		at = at.get_parent()
	return null
