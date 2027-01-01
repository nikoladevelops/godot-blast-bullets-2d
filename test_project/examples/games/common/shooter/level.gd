extends Node2D
## A shooter's level, laid out in the editor (starfall/level.tscn). Its children are stages
## (stage.gd), a stage's children are waves (wave.gd) and a wave's children
## bring the enemies: EnemySpawn markers (one plane flying in to the marker)
## and Formation paths (ships following a Path2D). They play in tree order.
## Hide every stage but one to edit it on its own; the markers are not drawn
## in the game.
##
## A stage starts once every enemy of the stage before it is gone.
## The level only brings enemies. The game connects enemy_spawned to hook
## them up (score, boss bar) and finished to win.

signal stage_started(stage: Node2D)
signal enemy_spawned(enemy: Node2D)
signal finished

## Where the enemies go (the level's Enemies node).
@export var enemy_parent: Node
## The pause after the last enemy is gone, before finished.
@export var finish_delay_sec := 2.5

var _steps: Array[Array] = [] # [seconds to wait, what to do], or [0.0, Callable()] for "wait until clear"
var _wait := 0.0
var _alive := [] # untyped: it may hold freed ships until the next count


func _ready() -> void:
	hide()
	set_physics_process(false)


## Plays every stage from the start.
func start() -> void:
	_steps.clear()
	for stage: Node2D in get_children():
		_steps.append([0.0, Callable()])
		_steps.append([stage.delay_sec, stage_started.emit.bind(stage)])
		for wave: Node2D in stage.get_children():
			if wave.wait_until_clear:
				_steps.append([0.0, Callable()])
			var lead: float = wave.delay_sec
			for spawn: Node2D in wave.get_children():
				_steps.append([lead + spawn.delay_sec, _spawn.bind(spawn, stage)])
				lead = 0.0
	_steps.append([0.0, Callable()])
	_steps.append([finish_delay_sec, finished.emit])
	_wait = _steps[0][0]
	set_physics_process(true)


## Brings nothing more (the game is over, or a test brings its own enemies).
func stop() -> void:
	_steps.clear()
	set_physics_process(false)


func enemies_alive() -> int:
	var still := []
	for enemy in _alive:
		if is_instance_valid(enemy) and not enemy.is_queued_for_deletion():
			still.append(enemy)
	_alive = still
	return _alive.size()


func _physics_process(delta: float) -> void:
	_wait -= delta
	while _wait <= 0.0 and not _steps.is_empty():
		var action: Callable = _steps[0][1]
		if not action.is_valid(): # wait until every enemy is gone
			if enemies_alive() > 0:
				_wait = 0.0
				return
		_steps.pop_front()
		if action.is_valid():
			action.call()
		if not _steps.is_empty():
			_wait += _steps[0][0]
	if _steps.is_empty():
		set_physics_process(false)


func _spawn(spawn: Node2D, stage: Node2D) -> void:
	for enemy: Node2D in spawn.spawn(enemy_parent):
		if spawn.scale_with_stage:
			enemy.scale_health(stage.enemy_health_scale)
		_alive.append(enemy)
		enemy_spawned.emit(enemy)
