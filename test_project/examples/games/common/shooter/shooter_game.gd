extends "res://examples/games/common/game.gd"
## What the two shooters (Starfall, Void Runner) share:
## - ONE hit handler on the factory for every bullet, yours and theirs: the
##   player loses a life, a HurtboxComponent takes the bullet's damage;
## - lives and bombs: a bomb turns every dangerous bullet into gems
##   (convert_all_bullets_to_pickups) and ends the lasers;
## - graze: near misses score through the factory's bullet_grazed (every
##   enemy gun has a Graze group around the "player" group, in its scene);
## - gems: collected through the factory's pickup_collected;
## - the level: a Level node (level.gd) brings the enemies, this script
##   hooks each one up as it arrives and wins when the level is done.

const Boss := preload("res://examples/games/common/shooter/boss.gd")
const SND_BOSS := preload("res://shared/kit/sounds/boss_warning.tres")
const SND_PHASE := preload("res://shared/kit/sounds/phase_break.tres")
const SND_POWER := preload("res://shared/kit/sounds/powerup.tres")

@export var lives := 6
@export var bombs := 4
## Every this many gems are worth an extra life.
@export var gems_per_extra_life := 150
## What the bullets turn into on a bomb or a boss's phase break.
@export var gem: BulletPickupData2D
## The last line of the victory card.
@export var win_text := "Every enemy down."

var gems := 0
var grazes := 0
var boss: Node2D
var _last_glint_msec := 0
@onready var enemies: Node2D = $Enemies
@onready var level: Node2D = $Level


func _ready() -> void:
	super()
	factory.area_entered.connect(_on_bullet_hit)
	factory.laser_hit.connect(_on_laser_hit)
	factory.bullet_grazed.connect(_on_grazed)
	factory.pickup_collected.connect(_on_gem_collected)
	level.enemy_spawned.connect(add_enemy)
	level.finished.connect(_on_level_finished)
	_show_stats()


func start_game() -> void:
	level.start()


func _unhandled_key_input(event: InputEvent) -> void:
	super(event)
	if playing and event.pressed and not event.echo and event.physical_keycode == KEY_B:
		bomb()


# ---------------------------------------------------------------- enemies
## Brings one enemy from a scene by hand (the level does the same).
func spawn_enemy(scene: PackedScene, from: Vector2, at: Vector2, stay_sec: float) -> Node2D:
	var enemy: Node2D = scene.instantiate()
	enemies.add_child(enemy)
	enemy.fly(from, at, stay_sec)
	add_enemy(enemy)
	return enemy


## Hooks up an enemy that has just arrived (from the level or by hand).
func add_enemy(enemy: Node2D) -> void:
	enemy.died.connect(_on_enemy_died)
	if enemy is Boss:
		boss = enemy
		boss.phase_started.connect(_on_boss_phase)
		boss.health.changed.connect(func(health: int, max_health: int) -> void:
			hud.set_bar("boss", boss.boss_name, health, max_health))
		hud.set_bar("boss", boss.boss_name, boss.health.health, boss.health.max_health)
		hud.announce("WARNING", Color(1.0, 0.3, 0.35), 1.2)
		factory.play_sound(SND_BOSS, Vector2.ZERO)


func _on_enemy_died(enemy: Node2D) -> void:
	add_score(enemy.score)
	if enemy is Boss:
		factory.convert_all_bullets_to_pickups(gem, player, PLAYER_LAYER)
		factory.clear_active_lasers(true)
		hud.remove_bar("boss")
		boss = null
	on_enemy_died(enemy)


## Override: drops, counters.
func on_enemy_died(_enemy: Node2D) -> void:
	pass


func _on_boss_phase(phase: Node) -> void:
	if phase != boss.phases[0]: # a phase break: the screen clears into gems
		factory.convert_all_bullets_to_pickups(gem, player, PLAYER_LAYER)
		factory.clear_active_lasers(true)
		FX.explosion(factory, boss.global_position, 2)
		factory.play_sound(SND_PHASE, boss.global_position)
		hud.announce(phase.title, phase.color) # the first phase is named like the boss: the bar says it


func _on_level_finished() -> void:
	add_score(lives * 5000 + bombs * 1000)
	win(win_text)


# ---------------------------------------------------------------- hits, bombs, graze, gems
## Every bullet in the game reports here.
func _on_bullet_hit(target: Object, volley: BulletVolley2D, bullet_index: int) -> void:
	if target == player:
		player_hit()
	elif target is HurtboxComponent:
		target.hit(damage_of(volley, bullet_index))


func _on_laser_hit(target: Object, _laser: LaserVolley2D, _beam_index: int, _at: Vector2) -> void:
	if target == player:
		player_hit()


func player_hit() -> void:
	if over or not player.hit(): # false while the player is still invulnerable
		return
	lives -= 1
	factory.clear_bullets_in_circle(player.global_position, 260.0, PLAYER_LAYER) # room to breathe
	_show_stats()
	if lives <= 0:
		FX.explosion(factory, player.global_position, 1)
		player.die()
		level.stop()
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
