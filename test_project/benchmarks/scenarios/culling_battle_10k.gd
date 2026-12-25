extends BlastBenchmark
## Collision culling in a battle: ~10k bullets on the default layers (enemy
## fans hunting one player, player fans hunting 60 roaming enemies) and 400
## scenery bodies nothing is meant to hit. BLAST_COLLISION_CULLING=0 runs it
## without, to compare (=1 turns culling on in every other scenario).
var _player: Area2D
var _enemies: Array[Area2D] = []
var _enemy_data: BulletVolleyData2D
var _player_data: BulletVolleyData2D


func describe() -> String:
	return "collision culling: ~10k bullets, 1 player + 60 moving enemies, 400 scenery bodies"


func _target(pos: Vector2, radius: float, layer: int) -> Area2D:
	var a := Area2D.new()
	a.collision_layer = layer
	a.collision_mask = 0
	a.position = pos
	var cs := CollisionShape2D.new()
	cs.shape = H.make_circle_shape(radius)
	a.add_child(cs)
	add_child(a)
	return a


func setup() -> void:
	warmup_frames = 300
	factory.collision_culling_enabled = OS.get_environment("BLAST_COLLISION_CULLING") != "0"
	_player = _target(Vector2(960, 900), 8.0, 1 << 1)
	for i in 60:
		_enemies.append(_target(Vector2(80 + 32 * i, 80 + 40 * (i % 8)), 20.0, 1 << 2))
	for i in 400:
		make_static_box(Vector2(16 + 128 * (i % 40), -400 - 64 * floori(i / 40.0)), Vector2(24, 24))
	_enemy_data = bench_data(4, 160.0, 5.0)
	_enemy_data.collision_mask = 1 << 1
	_player_data = bench_data(4, 700.0, 2.0)
	_player_data.collision_mask = 1 << 2


func step(frame: int) -> void:
	var t := frame / 60.0
	_player.position = Vector2(960 + 500 * sin(t * 0.7), 880 + 100 * sin(t * 1.9))
	for i in _enemies.size():
		_enemies[i].position = Vector2(80 + 30 * i + 60 * sin(t + i), 80 + 40 * (i % 8) + 30 * cos(t * 1.3 + i))
	var e := _enemies[(frame * 7) % _enemies.size()]
	factory.spawn_volley(_ring(_enemy_data, 32, e.position, t))
	if frame % 4 == 0:
		factory.spawn_volley(_ring(_player_data, 24, _player.position, t))


func _ring(data: BulletVolleyData2D, n: int, center: Vector2, turn: float) -> BulletVolleyData2D:
	var arr: Array[Transform2D] = []
	for i in n:
		arr.append(Transform2D(turn + TAU * i / n, center))
	data.transforms = arr
	return data
