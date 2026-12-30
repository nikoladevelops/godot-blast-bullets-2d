extends BlastTest
## The three volley/laser retarget timers keep their phase at every tick rate:
## a pick falls on the first tick at or after each deadline (first pick, then
## every interval later), instead of restarting the wait from the late tick.

const INTERVAL := 0.11
const SECONDS := 1.0


## The first pick is due at once (tick 1). A re-pick clock then starts at that
## pick (`from_pick`); the homing update timer keeps the phase of time 0.
func _expected(dt: float, from_pick := true) -> Array:
	var out: Array = [1]
	var k := 1
	while true:
		var t := (dt if from_pick else 0.0) + k * INTERVAL
		var tick := int(ceil(t / dt - 1e-6))
		if tick > int(SECONDS / dt):
			break
		out.append(tick)
		k += 1
	return out


var _targets: BulletTargets2D


## One point per tick; point `tick` is the only near one on that tick, so the
## point held tells the tick of the last pick (points are read every sweep).
func _place(tick: int) -> void:
	var pts := PackedVector2Array()
	pts.resize(int(SECONDS * 240) + 2)
	pts.fill(Vector2(500, 0))
	pts[tick] = Vector2(10 + tick, 0)
	_targets.positions = pts


func _picks(get_held: Callable, dt: float) -> Array:
	var picks: Array = []
	var last = null
	for tick in range(1, int(SECONDS / dt) + 1):
		_place(tick)
		step_factory(1, dt)
		var held = get_held.call()
		if held != last and held != null:
			picks.append(tick)
		last = held
	return picks


func test_laser_track_retarget_keeps_phase(hz: int = use_parameters([30, 60, 120, 240])) -> void:
	var dt := 1.0 / hz
	_targets = BulletTargets2D.from_positions(PackedVector2Array([Vector2(500, 0)]))
	var data := H.make_laser(0.0, 0.0, 0.0, 0.0, 200.0)
	data.aim = LaserData2D.LASER_AIM_LOCK_ON
	var l := factory.spawn_laser(data, [Transform2D.IDENTITY] as Array[Transform2D])
	assert_true(l.track(_targets, INTERVAL), "tracks")
	var picks := _picks(func(): return l.get_beam_target(0), dt)
	assert_eq(picks, _expected(dt), "laser track picks at %d Hz" % hz)


func test_bullet_follow_retarget_keeps_phase(hz: int = use_parameters([30, 60, 120, 240])) -> void:
	var dt := 1.0 / hz
	_targets = BulletTargets2D.from_positions(PackedVector2Array([Vector2(500, 0)]))
	var v := quick_volley(1, 0.0, 60.0)
	assert_true(v.homing_follow(_targets, INTERVAL, BulletVolley2D.HOMING_FOLLOW_EACH_NEAREST), "follows")
	var picks := _picks(func(): return v.bullet_get_current_homing_target(0), dt)
	assert_eq(picks, _expected(dt), "bullet follow picks at %d Hz" % hz)


func test_homing_update_timer_keeps_phase(hz: int = use_parameters([30, 60, 120, 240])) -> void:
	var dt := 1.0 / hz
	var foe := add(Node2D.new())
	foe.position = Vector2(500, 0)
	var v := quick_volley(1, 0.0, 60.0)
	v.set_homing_update_interval(INTERVAL)
	v.shared_homing_deque_push_back_node2d_target(foe)
	var fires: Array = []
	var prev := 0.0
	for tick in range(1, int(SECONDS / dt) + 1):
		step_factory(1, dt)
		var t: float = v.debug_get_clocks()["homing_update_timer"]
		if t > prev:
			fires.append(tick)
		prev = t
	assert_eq(fires, _expected(dt, false), "homing update fires at %d Hz" % hz)
