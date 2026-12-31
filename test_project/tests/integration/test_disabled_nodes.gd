extends BlastTest
## Godot's process_mode, one rule for every plugin node: a node that may not
## process (Disabled, its own or a parent's; a paused tree it does not run in)
## does nothing, and goes on where it stood when it may again, without a jump.
## Bullets, beams and what rides on them belong to their factory: they fly on.

const FOES := &"disabled_foes"
const OFF := Node.PROCESS_MODE_DISABLED
const INHERIT := Node.PROCESS_MODE_INHERIT

var room: Node2D


func before_each() -> void:
	await super()
	room = Node2D.new()
	add(room)


func after_each() -> void:
	get_tree().paused = false
	await super()


## Below the room; "own" switches the node itself, "room" the parent.
func _switch(node: Node, how: String, mode: Node.ProcessMode) -> void:
	(node if how == "own" else room).process_mode = mode


func _zone(response := BulletZone2D.RESPONSE_CLEAR) -> BulletZone2D:
	var zone := make_zone(Vector2(100, 0), 40.0, response)
	zone.reparent(room)
	return zone


func _shot(at := Vector2.ZERO, speed := 300.0, life := 20.0) -> BulletVolley2D:
	var d := H.make_volley_data(1, speed, life)
	d.transforms = [Transform2D(0.0, at)]
	return factory.spawn_volley(d)


func _gun(parent: Node = room) -> BulletSpawner2D:
	var gun := BulletSpawner2D.new()
	gun.homing_enabled = false
	gun.spawn_data = H.make_volley_data(1, 100.0, 20.0)
	gun.pattern_source = BulletSpawner2D.PATTERN_FROM_HELPER_RING
	gun.helper_bullets_amount = 4
	gun.shoot_interval_sec = 0.1
	parent.add_child(gun)
	return gun


func _formation() -> BulletFormation2D:
	var f := make_formation(4, Vector2(0, 300))
	f.radius = 40.0
	f.travel_speed = 3000.0
	f.reparent(room)
	return f


func _longest_step(v: BulletVolley2D, ticks: int) -> float:
	var out := 0.0
	var was := origins(v)
	for k in ticks:
		await idle(1)
		var now := origins(v)
		for i in now.size():
			out = maxf(out, now[i].distance_to(was[i]))
		was = now
	return out


func test_a_zone_that_is_off_lets_everyone_through(how: String = use_parameters(["own", "room"])) -> void:
	var zone := _zone()
	_switch(zone, how, OFF)
	var through := _shot()
	await idle(30)
	assert_true(through.is_bullet_status_enabled(0), "it flew through")
	assert_almost_eq(through.get_bullet_transform(0).origin.x, 150.0, 6.0)
	_switch(zone, how, INHERIT)
	var caught := _shot()
	await idle(30)
	assert_false(caught.is_bullet_status_enabled(0), "on again, it clears")
	_switch(zone, how, OFF)
	_shot(Vector2(100, 0), 0.0)
	assert_eq(zone.pulse(), 1, "what a script asks for itself still happens")


func test_a_field_and_a_shield_that_are_off(how: String = use_parameters(["own", "room"])) -> void:
	var field := _zone(BulletZone2D.RESPONSE_LET_THROUGH)
	field.wind = Vector2(0, 500)
	var seen := [0, 0]
	field.bullets_entered.connect(func(_v, _i, _p) -> void: seen[0] += 1)
	field.bullets_exited.connect(func(_v, _i) -> void: seen[1] += 1)
	_switch(field, how, OFF)
	var v := _shot()
	await idle(20) # in the middle
	assert_almost_eq(v.get_bullet_transform(0).origin.y, 0.0, 0.01, "no wind")
	assert_eq(seen, [0, 0], "nobody is told")
	_switch(field, how, INHERIT)
	var step := await _longest_step(v, 1)
	assert_lt(step, 7.0, "no jump")
	assert_eq(seen, [1, 0], "who is in it now meets it anew")
	await idle(20)
	assert_gt(v.get_bullet_transform(0).origin.y, 1.0, "wind again")
	field.free()
	var shield := _zone(BulletZone2D.RESPONSE_REFLECT)
	var turned := _shot()
	await idle(14)
	assert_lt(turned.get_bullet_velocity(0).x, 0.0, "reflected")
	_switch(shield, how, OFF)
	var at := turned.get_bullet_transform(0).origin
	await idle(10)
	assert_almost_eq(turned.get_bullet_transform(0).origin.x, at.x - 50.0, 1.0, "a reflected bullet belongs to the factory: it flies on")


func test_a_formation_that_is_off(how: String = use_parameters(["own", "room"])) -> void:
	var f := _formation()
	f.pulse_amount = 0.3
	f.hold_life_time = false
	var v := seat_volley(f, 4)
	var told := [0]
	f.bullet_launched.connect(func(_v, _i, _s) -> void: told[0] += 1)
	f.auto_launch = BulletFormation2D.AUTO_LAUNCH_INTERVAL
	f.auto_launch_interval_sec = 0.2
	_switch(f, how, OFF)
	await idle(1)
	var at := origins(v)
	var life := v.get_bullet_life_time_left(0)
	await idle(40)
	assert_eq(origins(v), at, "its slots stand still")
	assert_eq([f.get_seated_count(), told[0]], [4, 0], "nobody leaves")
	assert_lt(v.get_bullet_life_time_left(0), life - 0.5, "its bullets are the factory's: they age")
	room.position += Vector2(30, 0)
	await idle(2)
	assert_almost_eq(v.get_bullet_transform(0).origin, at[0] + Vector2(30, 0), Vector2(0.01, 0.01), "moved, they ride along like any child")
	var loose := _gun(self)
	loose.formation_path = loose.get_path_to(f)
	f.slot_count = 12
	loose.shoot_once()
	await idle(3)
	assert_eq(f.get_member_count(), 4, "it takes nobody a spawner shoots")
	loose.shooting_enabled = false
	_switch(f, how, INHERIT)
	assert_lt(await _longest_step(v, 5), 5.0, "on again without a jump")
	await idle(60)
	assert_gt(told[0], 2, "and it launches")


## What it launched flies on: fetched back only when the formation runs again.
func test_a_launched_bullet_of_a_formation_that_is_off() -> void:
	var f := _formation()
	f.return_after_sec = 0.2
	var v := seat_volley(f, 4)
	f.launch(1)
	await idle(2)
	f.process_mode = OFF
	await idle(40)
	assert_eq(f.get_seated_count(), 3, "it flies on")
	assert_gt(await _longest_step(v, 1), 1.0)
	f.recall()
	await idle(60)
	assert_eq(f.get_seated_count(), 4, "a script fetches it all the same")
	f.launch(1)
	await idle(30)
	assert_eq(f.get_seated_count(), 3, "and launches it")
	f.process_mode = INHERIT
	await idle(60)
	assert_eq(f.get_seated_count(), 4, "on again, it comes back by itself")


## The factory flies the bullets, the node decides: both must run.
func test_a_paused_tree(mode: Node.ProcessMode = use_parameters([Node.PROCESS_MODE_INHERIT, Node.PROCESS_MODE_PAUSABLE, Node.PROCESS_MODE_WHEN_PAUSED, Node.PROCESS_MODE_ALWAYS, Node.PROCESS_MODE_DISABLED])) -> void:
	for factory_runs in [true, false]:
		factory.process_mode = Node.PROCESS_MODE_ALWAYS if factory_runs else Node.PROCESS_MODE_PAUSABLE
		var zone := _zone()
		var f := _formation()
		var held := seat_volley(f, 4)
		var gun := _gun()
		var shots := [0]
		gun.volley_fired.connect(func(_v, _n) -> void: shots[0] += 1)
		for n: Node in [zone, f, gun]:
			n.process_mode = mode
		var flying := _shot()
		get_tree().paused = true
		await idle(2)
		var at := origins(held)
		var from := flying.get_bullet_transform(0).origin
		shots[0] = 0
		await idle(40)
		var may := mode == Node.PROCESS_MODE_ALWAYS or mode == Node.PROCESS_MODE_WHEN_PAUSED
		var where := "mode %d, factory %s" % [mode, "runs" if factory_runs else "waits"]
		assert_eq(flying.is_bullet_status_enabled(0), not (factory_runs and may), where + ": the zone")
		if not factory_runs:
			assert_eq(flying.get_bullet_transform(0).origin, from, where + ": bullets stand still")
		assert_eq(origins(held) != at, factory_runs and may, where + ": the formation turns")
		assert_eq(shots[0] > 0, may, where + ": the gun")
		get_tree().paused = false
		for n in [zone, f, gun]:
			n.free()
		factory.process_mode = INHERIT
		factory.clear_active_bullets()
		await idle(2)
	factory.reset()


func test_guns_turrets_waves_and_people(how: String = use_parameters(["own", "room"])) -> void:
	var foe := make_foe(Vector2(0, 200))
	var turret := make_turret()
	turret.reparent(room)
	turret.turn_speed_degrees = 90.0
	var gun := _gun(turret)
	gun.spawn_data.shared_bullet_attachment = make_probe_scene()
	var shots: Array = []
	gun.volley_fired.connect(func(v, _n) -> void: shots.append(v))
	var actor := BulletActor2D.new()
	actor.position = Vector2(-300, 0)
	actor.collision_layer = 8
	actor.body_radius = 20.0
	actor.max_health = 1000.0
	var state := ActorState2D.new()
	state.move = ActorState2D.MOVE_PATROL
	state.points = PackedVector2Array([Vector2.ZERO, Vector2(200, 0)])
	actor.add_child(state)
	var bar := BulletHealthBar.new()
	bar.trail_sec = 1.0
	actor.add_child(bar)
	room.add_child(actor)
	var wave := BulletWave2D.new()
	wave.repeat = 20
	wave.repeat_delay_sec = 0.05
	var one := BulletActor2D.new()
	one.position = Vector2(500, 500)
	wave.add_child(one)
	var born := [0]
	wave.enemy_spawned.connect(func(_e) -> void: born[0] += 1)
	room.add_child(wave)
	await idle(70) # until the turret has found its foe
	actor.take_damage(100.0)
	actor.add_status(BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING))
	await idle(3)
	for n: Node in [turret, actor, wave]:
		_switch(n, how, OFF)
	await idle(1)
	var n_shots := shots.size()
	assert_gt(n_shots, 0)
	var ridden: BulletVolley2D = shots.back()
	var rider := ridden.bullet_get_attachment(0) as Node2D
	var before := [turret.rotation, actor.position, actor.health, born[0], shots.size()]
	var from := ridden.get_bullet_transform(0).origin
	foe.position = Vector2(200, 0)
	await idle(40)
	assert_eq([turret.rotation, actor.position, actor.health, born[0], shots.size()], before, "nobody turns, walks, burns, comes or shoots")
	assert_gt(ridden.get_bullet_transform(0).origin.distance_to(from), 50.0, "what they shot flies on")
	assert_almost_eq(rider.global_position, ridden.get_bullet_transform(0).origin, Vector2(0.1, 0.1), "with what rides on it")
	for n: Node in [turret, actor, wave]:
		_switch(n, how, INHERIT)
	var was := [turret.rotation, actor.position]
	await idle(1)
	assert_lt(absf(angle_difference(turret.rotation, was[0])), 0.06, "the turret turns on from there")
	assert_lt(actor.position.distance_to(was[1]), 10.0, "the actor walks on from there")
	await idle(90)
	assert_gt(shots.size(), before[4], "shots again")
	assert_ne(actor.position, was[1])
	assert_true(is_instance_valid(foe))


## An escort rides on a bullet: its spawner and the template may both be off.
func test_escorts_and_emitters_of_a_gun_that_is_off(how: String = use_parameters(["own", "room"])) -> void:
	var moons := _gun()
	moons.shooting_enabled = false
	var gun := _gun()
	gun.escorts = BulletEscort2D.new()
	gun.escorts.spin_speed_degrees = 180.0
	gun.escorts_spawner_path = gun.get_path_to(moons)
	gun.escorts_enabled = true
	var riders: Array = []
	moons.volley_fired.connect(func(v, _n) -> void: riders.append(v))
	await idle(10)
	assert_gt(riders.size(), 0, "they ride")
	for n: Node in [gun, moons]:
		_switch(n, how, OFF)
	await idle(1)
	var count := riders.size()
	var at: Array = origins(riders[0])
	assert_lt(await _longest_step(riders[0], 20), 20.0, "no jump")
	assert_ne(origins(riders[0]), at, "they circle on")
	assert_eq(riders.size(), count, "no new ones")
	for n: Node in [gun, moons]:
		_switch(n, how, INHERIT)
	assert_lt(await _longest_step(riders[0], 20), 20.0, "no jump")
	assert_gt(riders.size(), count, "new ones again")


## The trail of a bar waits, and runs on from where it stood.
func test_a_health_bar_that_is_off(how: String = use_parameters(["own", "room"])) -> void:
	var box := BulletHurtbox2D.new()
	box.hit_radius = 10.0
	box.max_health = 100.0
	var bar := BulletHealthBar.new()
	bar.trail_sec = 0.5
	box.add_child(bar)
	room.add_child(box)
	await idle(2)
	box.take_damage(50.0)
	await idle(3)
	_switch(bar, how, OFF)
	await idle(60)
	assert_true(bar.is_processing_internal(), "its trail is not over")
	_switch(bar, how, INHERIT)
	await idle(60)
	assert_false(bar.is_processing_internal(), "now it is")


## A template is only read, by the gun that shoots and by the bullets that emit.
func test_a_template_that_is_off_still_serves() -> void:
	var template := _gun()
	template.shooting_enabled = false
	template.process_mode = OFF
	var gun := _gun()
	gun.escorts = BulletEscort2D.new()
	gun.escorts_spawner_path = gun.get_path_to(template)
	gun.escorts_enabled = true
	gun.emitter = BulletEmitterData2D.new()
	gun.emitter.interval_sec = 0.1
	gun.emitter_spawner_path = gun.get_path_to(template)
	gun.emitter_enabled = true
	var made := [0]
	template.volley_fired.connect(func(_v, _n) -> void: made[0] += 1)
	gun.shoot_once()
	assert_eq(made[0], 1, "escorts")
	gun.shooting_enabled = false
	await idle(20)
	assert_gt(made[0], 1, "emitted shots")
