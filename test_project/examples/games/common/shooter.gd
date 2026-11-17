extends "res://examples/games/common/game.gd"
## What the two shooters (Starfall, Void Runner) share:
## - ONE hit handler on the factory for every bullet, yours and theirs;
## - lives and bombs: a bomb turns every dangerous bullet into gems
##   (convert_all_bullets_to_pickups) and ends the lasers;
## - graze: every enemy spawner is armed with one GrazeZone2D around the
##   player, near misses score through the factory's bullet_grazed;
## - gems: a dying enemy's bullets become gems too
##   (BulletSpawner2D.convert_live_bullets_to_pickups);
## - a timeline: the stage is a list of timed steps (run_timeline).

const Enemy := preload("res://examples/games/common/enemy.gd")
const Boss := preload("res://examples/games/common/boss.gd")
const Arsenal := preload("res://examples/games/common/arsenal.gd")
const SND_BOSS := preload("res://shared/kit/sounds/boss_warning.tres")
const SND_PHASE := preload("res://shared/kit/sounds/phase_break.tres")
const SND_POWER := preload("res://shared/kit/sounds/powerup.tres")

@export var lives := 6
@export var bombs := 4
## Every this many gems are worth an extra life.
@export var gems_per_extra_life := 150

var gems := 0
var grazes := 0
var boss: Node2D
var gem: BulletPickupData2D
var graze_zone: GrazeZone2D
var _timeline: Array = []
var _step_in := 0.0
var _waiting_for_clear := false
var _last_glint_msec := 0
@onready var enemies: Node2D = $Enemies


func _ready() -> void:
	super()
	gem = _make_gem()
	graze_zone = GrazeZone2D.new()
	graze_zone.ring_count = 1
	graze_zone.ring_1_radius = 34.0
	factory.area_entered.connect(_on_bullet_hit)
	factory.laser_hit.connect(_on_laser_hit)
	factory.bullet_grazed.connect(_on_grazed)
	factory.pickup_collected.connect(_on_gem_collected)
	hud.set_hint("WASD  move      Shift  focus      Space  fire      1-4  weapon      B  bomb      P  pause")
	_show_stats()


func _process(delta: float) -> void:
	if not playing:
		return
	if _waiting_for_clear:
		if enemies.get_child_count() > 0 or is_instance_valid(boss):
			return
		_waiting_for_clear = false
	_step_in -= delta
	while _step_in <= 0.0 and not _timeline.is_empty() and not _waiting_for_clear and playing:
		var step: Array = _timeline.pop_front()
		_run_step(step)
		if not _timeline.is_empty():
			_step_in += _timeline[0][0]


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if playing and event.pressed and not event.echo and event.physical_keycode == KEY_B:
		bomb()


# ---------------------------------------------------------------- the stage timeline
## Steps are [seconds after the previous step, kind, arguments...]:
##   [1.0, "enemy", type, from x, to x, to y, seconds it stays]
##   [0.0, "banner", text, color]
##   [0.5, "clear"]                  waits here until every enemy and boss is gone
##   [1.0, "boss", definition]
##   [2.0, "win", subtitle]
func run_timeline(steps: Array) -> void:
	_timeline = steps.duplicate()
	_step_in = _timeline[0][0] if not _timeline.is_empty() else 0.0


func _run_step(step: Array) -> void:
	match step[1]:
		"enemy":
			spawn_enemy(step[2], Vector2(step[3], -60.0), Vector2(step[4], step[5]), step[6])
		"banner":
			hud.announce(step[2], step[3] if step.size() > 3 else Color.WHITE)
		"clear":
			_waiting_for_clear = true
		"boss":
			spawn_boss(step[2])
		"win":
			add_score(lives * 5000 + bombs * 1000)
			win(step[2])
		_:
			on_step(step)


## Override for a game's own step kinds.
func on_step(_step: Array) -> void:
	pass


# ---------------------------------------------------------------- enemies
func spawn_enemy(type: String, from: Vector2, at: Vector2, stay: float) -> Node2D:
	var enemy := Enemy.create(type, enemy_health_scale())
	enemies.add_child(enemy)
	arm_graze(enemy.gun)
	enemy.died.connect(_on_enemy_died)
	enemy.fly(from, at, stay)
	return enemy


## Override: later stages are tougher.
func enemy_health_scale() -> float:
	return 1.0


func spawn_boss(definition: Dictionary) -> Node2D:
	boss = Boss.new()
	boss.setup(definition)
	add_child(boss)
	for spawner: Node in boss.spawners():
		arm_graze(spawner)
	boss.phase_started.connect(_on_boss_phase)
	boss.defeated.connect(_on_boss_defeated)
	boss.enter(Vector2(576, 150))
	hud.announce("WARNING", Color(1.0, 0.3, 0.35), 1.2)
	factory.play_sound(SND_BOSS, Vector2.ZERO)
	hud.set_bar("boss", definition.name, definition.hp, definition.hp, definition.get("color", Color(1.0, 0.3, 0.6)))
	return boss


## Near misses around the player count for every bullet this spawner fires.
func arm_graze(spawner: Node) -> void:
	spawner.graze_zones = [graze_zone] as Array[GrazeZone2D]
	spawner.graze_node_group = &"player"
	spawner.graze_enabled = true


func _on_enemy_died(enemy: Node2D) -> void:
	add_score(enemy.score_value)
	FX.explosion(factory, enemy.global_position, 1 if enemy.type == "bomber" else 0)
	enemy.gun.convert_live_bullets_to_pickups(gem, player) # its bullets become gems
	on_enemy_died(enemy)


## Override: drops, counters.
func on_enemy_died(_enemy: Node2D) -> void:
	pass


func _on_boss_phase(index: int, phase_title: String, color: Color) -> void:
	if index > 0: # a phase break: the screen clears into gems
		factory.convert_all_bullets_to_pickups(gem, player, PLAYER_LAYER)
		factory.clear_active_lasers(true)
		FX.explosion(factory, boss.global_position, 2)
		factory.play_sound(SND_PHASE, boss.global_position)
	hud.announce(phase_title, color)


func _on_boss_defeated() -> void:
	add_score(boss.max_health * 20)
	factory.convert_all_bullets_to_pickups(gem, player, PLAYER_LAYER)
	factory.clear_active_lasers(true)
	FX.boss_death(factory, boss.global_position, 80.0)
	hud.remove_bar("boss")
	boss.hide()
	boss.queue_free()
	boss = null


# ---------------------------------------------------------------- hits, bombs, graze, gems
## Every bullet in the game reports here.
func _on_bullet_hit(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	if target == player:
		player_hit()
	elif target is Area2D and target.is_in_group(&"enemy"):
		target.get_parent().take_damage(damage_of(volley, bullet_index))
		if is_instance_valid(boss) and target == boss.hurtbox:
			hud.set_bar("boss", boss.boss_name, boss.health, boss.max_health, Color.WHITE)


func _on_laser_hit(target: Object, _laser: LaserVolley2D, _beam_index: int, _at: Vector2) -> void:
	if target == player:
		player_hit()


func player_hit() -> void:
	if over or not player.hit(): # false while the ship is still invulnerable
		return
	lives -= 1
	factory.clear_bullets_in_circle(player.global_position, 260.0, PLAYER_LAYER) # room to breathe
	_show_stats()
	if lives <= 0:
		FX.explosion(factory, player.global_position, 1)
		player.die()
		lose("Shot down.")
	else:
		player.make_invulnerable(2.5)


## Turns every bullet that can hit the player into gems and ends the lasers.
## Returns how many gems it made (0: no bomb left).
func bomb() -> int:
	if bombs <= 0 or over:
		return 0
	bombs -= 1
	FX.bomb(factory, player.global_position)
	Juice.hit_stop(factory, 0.12)
	player.make_invulnerable(1.5)
	factory.clear_active_lasers(true)
	var made := 0
	for volley: BulletVolley2D in factory.convert_all_bullets_to_pickups(gem, player, PLAYER_LAYER):
		made += volley.get_active_bullet_count()
	_show_stats()
	return made


func _on_grazed(_target: Node2D, volley: BulletVolley2D, bullet_index: int, _zone: GrazeZone2D, _ring_index: int) -> void:
	if over:
		return
	grazes += 1
	add_score(10)
	hud.set_counter("graze", "Graze", grazes)
	if Time.get_ticks_msec() - _last_glint_msec > 60: # a few glints a second are enough
		_last_glint_msec = Time.get_ticks_msec()
		FX.glint(factory, volley.get_bullet_transform(bullet_index).origin)


func _on_gem_collected(_target: Node2D, _at: Vector2, _volley: BulletVolley2D, _bullet_index: int, value: Variant) -> void:
	var before := gems
	gems += int(value)
	add_score(int(value) * 20)
	hud.set_counter("gems", "Gems", gems)
	@warning_ignore("integer_division") # whole lives only
	if gems_per_extra_life > 0 and gems / gems_per_extra_life > before / gems_per_extra_life and not over:
		lives += 1
		factory.play_sound(SND_POWER, player.global_position)
		hud.announce("EXTRA LIFE", Color(1.0, 0.5, 0.8), 0.5)
		_show_stats()


func _show_stats() -> void:
	hud.set_counter("score", "Score", score)
	hud.set_counter("lives", "Lives", maxi(lives, 0))
	hud.set_counter("bombs", "Bombs", bombs)
	hud.set_counter("graze", "Graze", grazes)
	hud.set_counter("gems", "Gems", gems)


func _make_gem() -> BulletPickupData2D:
	var pickup := BulletPickupData2D.new()
	pickup.texture = preload("res://shared/art/pickups/gem.png")
	pickup.texture_size = Vector2(26, 26)
	pickup.value = 1
	pickup.scatter_speed_min = 60.0
	pickup.scatter_speed_max = 200.0
	pickup.magnet_delay_sec = 0.35
	pickup.magnet_acceleration = 2600.0
	pickup.magnet_max_speed = 1400.0
	pickup.collect_radius = 30.0
	pickup.collect_sound = Arsenal.sound("gem")
	return pickup
