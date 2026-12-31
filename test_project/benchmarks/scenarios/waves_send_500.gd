extends BlastBenchmark
## Replace all 500 at once. The first wave_started starts the clock after
## collection, the 500th enemy_spawned stops it. Frame time includes both.

const COUNT := 500
var wave := BulletWave2D.new()
var _start := 0
var _sent := 0
var _samples: Array[int] = []
var _reused := 0


func describe() -> String:
	return "Send 500 pooled actors with one state each, every frame"


func setup() -> void:
	var actor := BulletActor2D.new()
	actor.add_child(ActorState2D.new())
	wave.add_child(actor)
	wave.reuse_characters = true
	wave.repeat = 0
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 0
	wave.max_alive = COUNT
	wave.max_per_frame = 0
	wave.wave_started.connect(func(_n):
		if _sent == 0:
			_start = Time.get_ticks_usec()
	)
	wave.character_reused.connect(func(_c): _reused += 1)
	wave.enemy_spawned.connect(func(_c):
		_sent += 1
		if _sent == COUNT:
			if _reused == COUNT:
				_samples.append(Time.get_ticks_usec() - _start)
			_sent = 0
			_reused = 0
	)
	add_child(wave)


func step(frame: int) -> void:
	if frame == warmup_frames:
		_samples.clear()
	if frame == warmup_frames + measure_frames - 1:
		_samples.sort()
		extra["warm_batches"] = _samples.size()
		if not _samples.is_empty():
			extra["send_us_per_foe"] = float(_samples[_samples.size() >> 1]) / COUNT
	for actor in wave.get_children():
		actor.kill()
