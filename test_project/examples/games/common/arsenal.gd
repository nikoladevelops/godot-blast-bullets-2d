extends RefCounted
## Bullets and spawner setups made from code (the examples do the same in the
## inspector). The shooters describe every enemy gun and boss attack as a
## small Dictionary; these helpers turn one into plugin resources.

const KIT := "res://shared/kit/"
const PLAYER_LAYER := 2
const ENEMY_SHOT := preload("res://shared/kit/sounds/enemy_shot.tres")

static var _cache := {}


## A BulletVolleyData2D for an enemy bullet. `sprite` names a kit bullet
## ("orb_magenta"); `more` sets any other property of the data by name
## (texture_size, max_life_time, effect_layers ...). Equal requests share one
## resource, so equal volleys share one pool.
static func bullets(sprite: String, speed: float, more := {}) -> BulletVolleyData2D:
	var key := [sprite, speed, more]
	if _cache.has(key):
		return _cache[key]
	var data := BulletVolleyData2D.new()
	data.sprite_frames = load(KIT + "frames/bullet_%s.tres" % sprite)
	data.texture_size = Vector2(40, 40)
	data.max_life_time = 7.0
	data.scale_in_sec = 0.15
	data.collision_layer = 0
	data.collision_mask = PLAYER_LAYER
	var shape := CircleShape2D.new()
	shape.radius = more.get("radius", 6.0)
	data.collision_shape = shape
	var motion := BulletSpeedData2D.new()
	motion.speed = speed
	motion.acceleration = more.get("acceleration", 0.0)
	motion.max_speed = more.get("max_speed", speed)
	data.shared_bullet_speed_data = motion
	for property: String in more:
		if property not in ["radius", "acceleration", "max_speed"]:
			_assign(data, property, more[property])
	_cache[key] = data
	return data


## Writes a Dictionary of properties to a spawner (or any object). A name
## the object does not have is an error here: Object.set() alone would
## ignore a typo silently.
static func configure(target: Object, properties: Dictionary) -> void:
	for property: String in properties:
		_assign(target, property, properties[property])


## Remembers the current value of every property the Dictionaries will touch,
## so configure(target, defaults) puts a spawner back before the next attack.
static func defaults_of(target: Object, setups: Array) -> Dictionary:
	var out := {}
	for setup: Dictionary in setups:
		for property: String in setup:
			if property in target:
				out[property] = target.get(property)
	return out


static func _assign(target: Object, property: String, value: Variant) -> void:
	if property in target:
		target.set(property, value)
	else:
		push_error("%s has no property '%s'" % [target.get_class(), property])


static func frames(name: String) -> SpriteFrames:
	return load(KIT + "frames/%s.tres" % name)


static func sound(name: String) -> Resource:
	return load(KIT + "sounds/%s.tres" % name)


static func effect(name: String) -> EffectLayerData2D:
	return load(KIT + "effects/%s.tres" % name)
