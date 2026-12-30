extends BlastBenchmark
## An endless wave that keeps 500 chasing actors alive while 100 a second die:
## frame time holds the actors, their deaths and the copies that replace them.

const ALIVE := 500
const DEATHS_PER_SEC := 100

var target := Node2D.new()
var wave := BulletWave2D.new()
var _due := 0.0
var _turn := 0


func describe() -> String:
	return "500 actors of one wave, 100 deaths and arrivals per second"


func setup() -> void:
	add_child(target)
	target.position = Vector2(640, 360)
	target.add_to_group(&"chase_target")
	var actor := BulletActor2D.new()
	actor.target_group = &"chase_target"
	var state := ActorState2D.new()
	state.move = ActorState2D.MOVE_CHASE
	actor.add_child(state)
	wave.add_child(actor)
	wave.repeat = 0
	wave.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave.repeat_delay_sec = 0.0
	wave.max_alive = ALIVE
	wave.max_per_frame = 0
	wave.seed = 5
	wave.spawn_place = BulletWave2D.PLACE_RING_AROUND_TARGET
	wave.target_group = &"chase_target"
	wave.ring_radius = 400.0
	add_child(wave)


func step(frame: int) -> void:
	target.position = Vector2(640, 360) + Vector2.from_angle(frame * 0.03) * 240
	if wave.get_child_count() < ALIVE:
		return
	_due += DEATHS_PER_SEC / 60.0
	while _due >= 1.0:
		_due -= 1.0
		_turn = (_turn + 37) % ALIVE
		(wave.get_child(_turn) as BulletHurtbox2D).kill()
