extends Node2D
## A boss of the shooters, driven by data. A definition names its look, its
## health and its PHASES; every phase is a list of ATTACKS it cycles through,
## and an attack is just spawner properties:
##   {"bullets": ["orb_magenta", 170.0, {}],            the spawn data (Arsenal.bullets)
##    "gun": {"pattern_source": RING, ...},             the Gun's properties
##    "colors": [Color, Color],                         optional per-bullet gradient
##    "laser": {"shoot_interval_sec": 3.0},             optional: the Laser fires too
##    "emitter": {"bullets": [...], "gun": {...}, "interval": 0.5}}   optional: bullets that shoot
## The Gun is a BulletSpawner2D, the Laser a LaserSpawner2D, the Template a
## second BulletSpawner2D that emitter bullets fire. Between attacks the Gun
## goes back to its defaults, so attacks never leak settings into each other.

signal phase_started(index: int, title: String, color: Color)
signal defeated

const Arsenal := preload("res://examples/games/common/arsenal.gd")
const Juice := preload("res://examples/common/juice.gd")

var boss_name := ""
var max_health := 1
var health := 1
var phase := -1
var gun: BulletSpawner2D
var template: BulletSpawner2D
var laser: LaserSpawner2D
var hurtbox: Area2D
var alive := true
var _phases: Array = []
var _attack := 0
var _switch_in := 0.0
var _defaults := {}
var _sprite: AnimatedSprite2D
var _home := Vector2.ZERO
var _sway := 0.0
var _clock := 0.0
var _arrived := false


## Builds the boss from its definition (see starfall.gd for three of them).
func setup(definition: Dictionary) -> void:
	boss_name = definition.name
	max_health = definition.hp
	health = max_health
	_phases = definition.phases
	_sprite = AnimatedSprite2D.new()
	_sprite.sprite_frames = Arsenal.frames(definition.frames)
	_sprite.scale = Vector2(definition.scale, definition.scale)
	_sprite.play(&"default")
	add_child(_sprite)
	hurtbox = Area2D.new()
	hurtbox.name = "Hurtbox"
	hurtbox.collision_layer = 4
	hurtbox.collision_mask = 0
	hurtbox.monitorable = false # it cannot be hurt while it flies in
	hurtbox.add_to_group(&"enemy")
	var shape := CollisionShape2D.new()
	var circle := CircleShape2D.new()
	circle.radius = definition.radius
	shape.shape = circle
	hurtbox.add_child(shape)
	add_child(hurtbox)
	gun = BulletSpawner2D.new()
	gun.name = "Gun"
	template = BulletSpawner2D.new()
	template.name = "Template"
	for spawner: BulletSpawner2D in [gun, template]:
		spawner.shooting_enabled = false
		spawner.sound_enabled = true
		spawner.sound_effects = [Arsenal.ENEMY_SHOT] as Array[BulletSoundData2D]
		add_child(spawner)
	gun.emitter = BulletEmitterData2D.new()
	gun.emitter_spawner_path = gun.get_path_to(template)
	laser = LaserSpawner2D.new()
	laser.name = "Laser"
	laser.shooting_enabled = false
	laser.laser_data = _laser_data()
	laser.pattern_source = LaserSpawner2D.PATTERN_FROM_HELPER_FAN
	laser.helper_fan_direction_angle = PI / 2
	laser.sound_enabled = true
	laser.sound_effects = [Arsenal.sound("laser_charge"), Arsenal.sound("laser_fire"), Arsenal.sound("laser_hum")] as Array[LaserSoundData2D]
	add_child(laser)
	# Every property any attack touches, as it is now: the clean slate between attacks.
	var gun_setups := []
	var laser_setups := []
	for p: Dictionary in _phases:
		for attack: Dictionary in p.attacks:
			gun_setups.append(attack.gun)
			laser_setups.append(attack.get("laser", {}))
	_defaults = {gun: Arsenal.defaults_of(gun, gun_setups), laser: Arsenal.defaults_of(laser, laser_setups)}


## Flies in from above to `at`, then opens with phase one.
func enter(at: Vector2, sway := 240.0) -> void:
	_home = at
	_sway = sway
	global_position = at + Vector2(0, -320)
	reset_physics_interpolation() # it starts here: no streak from the origin
	var t := create_tween().set_process_mode(Tween.TWEEN_PROCESS_PHYSICS)
	t.tween_property(self, "global_position", at, 1.4).set_trans(Tween.TRANS_CUBIC).set_ease(Tween.EASE_OUT)
	t.tween_callback(func() -> void:
		_arrived = true
		hurtbox.monitorable = true
		_start_phase(0))


func spawners() -> Array:
	return [gun, template, laser]


## Physics step: with physics interpolation on, Godot smooths what moves here.
func _physics_process(delta: float) -> void:
	if not _arrived or not alive:
		return
	_clock += delta
	var p: Dictionary = _phases[phase]
	global_position = _home + Vector2(sin(_clock * p.get("sway_speed", 0.6)) * _sway, sin(_clock * 1.3) * 10.0)
	_switch_in -= delta
	if _switch_in <= 0.0:
		_attack += 1
		_apply_attack()
	if p.get("rage", false): # the last stand: the hull pulses
		_sprite.self_modulate = Color.WHITE.lerp(Color(2.2, 0.5, 0.5), 0.5 + 0.5 * sin(_clock * 11.0))


func take_damage(amount: int) -> void:
	if not alive or not _arrived:
		return
	health = maxi(health - amount, 0)
	Juice.flash(_sprite, Color(3, 3, 3), 0.07)
	if health == 0:
		alive = false
		for spawner: Node in spawners():
			spawner.shooting_enabled = false
		laser.end_live_lasers(true)
		hurtbox.remove_from_group(&"enemy")
		hurtbox.set_deferred(&"monitorable", false)
		defeated.emit()
	elif phase + 1 < _phases.size() and float(health) / max_health <= _phases[phase + 1].below:
		_start_phase(phase + 1)


func _start_phase(index: int) -> void:
	phase = index
	_attack = 0
	_sprite.self_modulate = Color.WHITE
	phase_started.emit(index, _phases[index].title, _phases[index].get("color", Color.WHITE))
	_apply_attack()


func _apply_attack() -> void:
	var p: Dictionary = _phases[phase]
	var attack: Dictionary = p.attacks[_attack % p.attacks.size()]
	_switch_in = attack.get("time", p.get("switch_sec", 4.0))
	Arsenal.configure(gun, _defaults[gun])
	Arsenal.configure(laser, _defaults[laser])
	gun.spawn_data = Arsenal.bullets(attack.bullets[0], attack.bullets[1], attack.bullets[2] if attack.bullets.size() > 2 else {})
	Arsenal.configure(gun, attack.gun)
	if gun.pattern_source == BulletSpawner2D.PATTERN_FROM_HELPER_AIMED:
		var player := get_tree().get_first_node_in_group(&"player") as Node2D
		if player != null:
			gun.helper_aimed_target = gun.get_path_to(player)
	if attack.has("colors"):
		var gradient := Gradient.new()
		gradient.colors = PackedColorArray(attack.colors)
		gun.bullet_color_gradient = gradient
		gun.bullet_color_mode = BulletSpawner2D.COLOR_MODE_GRADIENT_ACROSS_PATTERN
	else:
		gun.bullet_color_mode = BulletSpawner2D.COLOR_MODE_OFF
	gun.emitter_enabled = attack.has("emitter")
	if attack.has("emitter"):
		var e: Dictionary = attack.emitter
		template.spawn_data = Arsenal.bullets(e.bullets[0], e.bullets[1], e.bullets[2] if e.bullets.size() > 2 else {})
		Arsenal.configure(template, e.gun)
		gun.emitter.interval_sec = e.get("interval", 0.5)
		gun.emitter.start_delay_sec = e.get("delay", 0.4)
	gun.shooting_enabled = true
	laser.shooting_enabled = attack.has("laser")
	if attack.has("laser"):
		Arsenal.configure(laser, attack.laser)


## The boss's beam: a warning line, then a sweep across the field.
func _laser_data() -> LaserData2D:
	var data := LaserData2D.new()
	data.length = 900.0
	data.width = 16.0
	data.charge_sec = 0.9
	data.grow_sec = 0.12
	data.active_sec = 1.8
	data.fade_sec = 0.3
	data.warning_color = Color(1.0, 0.3, 0.4, 0.8)
	data.sweep_speed_degrees = 34.0
	data.sweep_arc_degrees = 70.0
	data.collision_mask = Arsenal.PLAYER_LAYER
	data.hit_interval_sec = 0.4
	data.modulate = Color(1.7, 0.45, 0.6)
	data.body_frames = Arsenal.frames("laser_beam")
	data.body_mode = LaserData2D.BODY_TILE
	data.body_scroll_speed = 700.0
	var muzzle := LaserSpriteLook2D.new()
	muzzle.frames = Arsenal.frames("laser_orb")
	muzzle.scale = Vector2(0.6, 0.6)
	data.muzzle_look = muzzle
	var charge := LaserSpriteLook2D.new()
	charge.frames = Arsenal.frames("laser_charge")
	data.charge_look = charge
	return data
