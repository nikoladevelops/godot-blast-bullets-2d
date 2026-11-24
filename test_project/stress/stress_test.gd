extends "res://examples/common/example.gd"
## The stress test: how many bullets does this machine carry at a steady frame
## rate? Spawners sit on a ring and fire rings inward and outward; your ship's
## gun has an overdrive that fires walls of bullets. Everything is plain
## plugin use: BulletSpawner2D nodes made in code, one hit handler.
##
##   Up / Down      more / fewer spawners (1 to 48)
##   Right / Left   more / fewer bullets per shot (x2, 8 to 4096)
##   G              ramp: keeps doubling the load until the frame rate drops,
##                  then holds the last load that kept it
##   O              overdrive for your gun (a 96-bullet fan, 20 shots a second)
##   H              targets on / off (bullets that hit something cost more)
##   C              the plugin's collision shape debugger on / off
##   I              physics interpolation: Follow Project / Off
##   V              VSync on / off (off shows the real frame time)
##
## The numbers on the left come from BulletFactory2D.get_frame_stats() and
## Performance: live bullets, volleys, the factory's physics tick in
## milliseconds, pool hits and misses, FPS.

const FLOOR_FPS := 55.0
const SPAWNER_RING := 250.0

var spawner_count := 8
var bullets_per_shot := 64
var ramping := false
var overdrive := false
var targets_on := true
var hits := 0
var peak_bullets := 0
var _spawners: Array[BulletSpawner2D] = []
var _data: BulletVolleyData2D
var _ramp_wait := 0.0
var _ramp_best := 0
var _readout_in := 0.0
var _rapid_defaults := {}
@onready var _targets: Node2D = $Targets
@onready var _ring: Node2D = $Spawners


func _ready() -> void:
	super()
	hud.set_hint("Up/Down spawners   Left/Right bullets per shot   G ramp   O overdrive   H targets   C collision shapes   I interpolation   V vsync")
	_data = _make_data()
	factory.area_entered.connect(_on_bullet_hit)
	var rapid: BulletSpawner2D = player.weapons[0]
	for property: String in ["helper_bullets_amount", "helper_fan_spread", "shoot_interval_sec"]:
		_rapid_defaults[property] = rapid.get(property)
	_rebuild()
	_show()


func _process(delta: float) -> void:
	_readout_in -= delta
	if _readout_in <= 0.0:
		_readout_in = 0.25
		_show()
	if ramping:
		_ramp(delta)


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if not event.pressed or event.echo:
		return
	match event.physical_keycode:
		KEY_UP:
			set_load(spawner_count + (1 if spawner_count < 8 else 4), bullets_per_shot)
		KEY_DOWN:
			set_load(spawner_count - (1 if spawner_count <= 8 else 4), bullets_per_shot)
		KEY_RIGHT:
			set_load(spawner_count, bullets_per_shot * 2)
		KEY_LEFT:
			set_load(spawner_count, bullets_per_shot >> 1)
		KEY_G:
			ramping = not ramping
			_ramp_wait = 2.0
			_ramp_best = 0
		KEY_O:
			set_overdrive(not overdrive)
		KEY_H:
			targets_on = not targets_on
			for target: Area2D in _targets.get_children():
				target.visible = targets_on
				target.set_deferred(&"monitorable", targets_on)
		KEY_C:
			factory.is_debugger_enabled = not factory.is_debugger_enabled
		KEY_I:
			var follow := factory.physics_interpolation == BulletFactory2D.INTERPOLATION_FOLLOW_PROJECT
			factory.physics_interpolation = BulletFactory2D.INTERPOLATION_OFF if follow else BulletFactory2D.INTERPOLATION_FOLLOW_PROJECT
		KEY_V:
			var on := DisplayServer.window_get_vsync_mode() != DisplayServer.VSYNC_DISABLED
			DisplayServer.window_set_vsync_mode(DisplayServer.VSYNC_DISABLED if on else DisplayServer.VSYNC_ENABLED)
	_show()


## The load: how many spawners, how many bullets each fires per shot.
func set_load(spawners: int, per_shot: int) -> void:
	spawner_count = clampi(spawners, 1, 48)
	bullets_per_shot = clampi(per_shot, 8, 4096)
	_rebuild()
	_show()


## Bullets in the air once the load has settled: every spawner fires
## bullets_per_shot twice a second and a bullet lives 4 seconds.
func expected_bullets() -> int:
	return roundi(spawner_count * bullets_per_shot / 0.5 * _data.max_life_time)


func set_overdrive(on: bool) -> void:
	overdrive = on
	var rapid: BulletSpawner2D = player.weapons[0]
	if on:
		rapid.helper_bullets_amount = 96
		rapid.helper_fan_spread = 2.6
		rapid.shoot_interval_sec = 0.05
	else:
		for property: String in _rapid_defaults:
			rapid.set(property, _rapid_defaults[property])


func _rebuild() -> void:
	_spawners.assign(_spawners.filter(func(s) -> bool: return is_instance_valid(s) and not s.is_queued_for_deletion())) # one deleted from the remote tree
	while _spawners.size() > spawner_count:
		_spawners.pop_back().queue_free() # its bullets fly on (orphaned volleys go to the factory)
	while _spawners.size() < spawner_count:
		var spawner := BulletSpawner2D.new()
		spawner.spawn_data = _data
		spawner.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
		spawner.helper_ring_radius = 20.0
		spawner.shoot_interval_sec = 0.5
		spawner.shoot_initial_delay_sec = 0.5 * (_spawners.size() % 8) / 8.0 # staggered: their volleys never all join the physics space in one tick
		spawner.spin_enabled = true
		spawner.spin_speed_deg_per_sec = 40.0 if _spawners.size() % 2 == 0 else -40.0
		spawner.bullet_color_mode = BulletSpawner2D.COLOR_MODE_GRADIENT_ACROSS_PATTERN
		spawner.bullet_color_shift_per_shot = 0.07
		_ring.add_child(spawner)
		_spawners.append(spawner)
	for i in _spawners.size():
		_spawners[i].position = Vector2.from_angle(TAU * i / _spawners.size()) * (SPAWNER_RING if _spawners.size() > 1 else 0.0)
		_spawners[i].helper_bullets_amount = bullets_per_shot
		# A ring wide enough for its bullets: thousands of shapes packed into a
		# few pixels make Godot's physics broadphase stall (and, past ~35k
		# clustered shapes, abort). Spread out, the same count runs fine.
		_spawners[i].helper_ring_radius = clampf(bullets_per_shot * 0.08, 20.0, 300.0)


## Doubles the load every two seconds while the frame rate holds; at the first
## drop it goes back to the last load that held and stops.
func _ramp(delta: float) -> void:
	_ramp_wait -= delta
	if _ramp_wait > 0.0:
		return
	_ramp_wait = 2.5
	if Engine.get_frames_per_second() >= FLOOR_FPS and expected_bullets() < 400000:
		_ramp_best = expected_bullets()
		if spawner_count < 16:
			set_load(spawner_count * 2, bullets_per_shot)
		else:
			set_load(spawner_count, bullets_per_shot * 2)
	elif _ramp_best == 0:
		# Already at the ceiling (or already dropping) when the ramp started:
		# nothing held yet to go back to, so keep this load and say so.
		ramping = false
		hud.announce("RAMP STOPS AT %s BULLETS" % _thousands(expected_bullets()), Color(0.4, 1.0, 0.7), 2.0)
	else:
		ramping = false
		if spawner_count > 16 or bullets_per_shot <= 8:
			set_load(spawner_count >> 1, bullets_per_shot)
		else:
			set_load(spawner_count, bullets_per_shot >> 1)
		hud.announce("HOLDS ABOUT %s BULLETS" % _thousands(_ramp_best), Color(0.4, 1.0, 0.7), 2.0)


func _on_bullet_hit(target: Object, _volley: BulletVolley2D, _bullet_index: int) -> void:
	hits += 1
	if target == player:
		player.hit()


func _show() -> void:
	var stats: Dictionary = factory.get_frame_stats()
	peak_bullets = maxi(peak_bullets, stats.active_bullets)
	hud.set_counter("fps", "FPS", "%d" % Engine.get_frames_per_second())
	hud.set_counter("bullets", "Bullets", "%s   (peak %s)" % [_thousands(stats.active_bullets), _thousands(peak_bullets)])
	hud.set_counter("volleys", "Volleys", "%d flying   %d pooled" % [stats.active_volleys, stats.pooled_volleys])
	hud.set_counter("tick", "Factory tick", "%.2f ms   (peak %.2f)" % [stats.physics_tick_usec / 1000.0, stats.peak_physics_tick_usec / 1000.0])
	hud.set_counter("pool", "Pool", "%s hits   %s misses" % [_thousands(stats.pool_hits), _thousands(stats.pool_misses)])
	hud.set_counter("load", "Load", "%d spawners x %d bullets, twice a second  =  %s in the air" % [spawner_count, bullets_per_shot, _thousands(expected_bullets())])
	hud.set_counter("hits", "Hits handled", _thousands(hits))
	var modes := "%s%s%s%s" % ["RAMP  " if ramping else "", "OVERDRIVE  " if overdrive else "", "SHAPES  " if factory.is_debugger_enabled else "",
			"interpolation off  " if not factory.is_physics_interpolation_active() else ""]
	hud.set_counter("modes", "Modes", modes if modes != "" else "-")
	factory.reset_frame_stats()


func _thousands(value: int) -> String:
	var text := str(value)
	var out := ""
	while text.length() > 3:
		out = " " + text.right(3) + out
		text = text.left(text.length() - 3)
	return text + out


## One spawn data for every spawner: one pool, the cheapest path. White orbs
## tinted per bullet by each spawner's Bullet Colors group.
func _make_data() -> BulletVolleyData2D:
	var data := BulletVolleyData2D.new()
	data.texture = preload("res://shared/art/bullets/orb_white.png")
	data.texture_size = Vector2(26, 26)
	data.max_life_time = 4.0
	data.collision_layer = 0
	data.collision_mask = PLAYER_LAYER | ENEMY_LAYER
	var shape := CircleShape2D.new()
	shape.radius = 4.0
	data.collision_shape = shape
	var motion := BulletSpeedData2D.new()
	motion.speed = 150.0
	motion.max_speed = 150.0
	data.shared_bullet_speed_data = motion
	return data
