extends BlastTest
## The runtime model's free rule (core/user_code_scope2d.hpp): inside user
## code the plugin called, a free() of ANY plugin object (factory, volley,
## laser, both spawners, an attachment) acts like queue_free(). The object is
## still valid right after the call (Godot detached it: refused in its
## PREDELETE), queued for deletion, and gone at the end of the frame; the
## running operation stops touching it; nothing leaks, nothing reports an
## error, and the books stay balanced. Every victim x channel (a factory
## signal handler, a volley timer callback, an attachment callback) x way of
## freeing (free(), the release build's delete, freeing a user parent) is
## covered; tools/run_sanitizer_tests.py runs it under AddressSanitizer.
## Outside user code, free() deletes at once (Godot's own rule).

const VICTIMS := ["factory", "volley", "laser", "bullet_spawner", "laser_spawner", "attachment"]
const CHANNELS := ["signal", "timer", "attachment"]
const HOWS := ["free", "release", "parent"]
const DT := 1.0 / 60.0

var holder: Node2D # a user node above the factory and the spawners
var own: BulletFactory2D
var seen: Array = [] # [valid, queued, in_scope] right after the free


func before_each() -> void:
	await super()
	AttachmentHookProbe2D.clear_hook()
	check_factory_after = false
	holder = Node2D.new()
	add(holder)
	own = BulletFactory2D.new()
	holder.add_child(own)
	seen = []
	await idle(1)


func after_each() -> void:
	AttachmentHookProbe2D.clear_hook()
	await super()


func _cases() -> Array:
	var out: Array = []
	for victim in VICTIMS:
		for channel in CHANNELS:
			for how in HOWS:
				if victim == "factory" and channel == "signal" and how == "free":
					continue # the factory emits that signal: debug Godot refuses free() of an emitting object itself (the "release" row is the same moment)
				out.append([victim, channel, how])
	return out


func _spawner(laser: bool) -> PatternSpawner2D:
	var sp: PatternSpawner2D
	if laser:
		var ls := LaserSpawner2D.new()
		ls.laser_data = H.make_laser(0.0, 0.0, 5.0, 0.0, 50.0)
		sp = ls
	else:
		var bs := BulletSpawner2D.new()
		bs.spawn_data = H.make_volley_data(2, 0.0, 30.0)
		bs.set_homing_enabled(false)
		sp = bs
	sp.set_shooting_enabled(false)
	sp.pattern_source = PatternSpawner2D.PATTERN_FROM_HELPER_RING
	sp.helper_bullets_amount = 2
	var parent := Node2D.new() # a user node (an enemy) holding the spawner
	holder.add_child(parent)
	parent.add_child(sp)
	sp.set_bullet_factory(own)
	handle_events(sp)
	assert_true(sp.shoot_once(), "the spawner owns something in flight")
	return sp


func _victim(kind: String) -> Object:
	match kind:
		"factory":
			return own
		"volley":
			return own.spawn_volley(H.make_volley_data(2, 0.0, 30.0))
		"laser":
			return own.spawn_laser(H.make_laser(0.0, 0.0, 5.0, 0.0, 50.0), [Transform2D.IDENTITY] as Array[Transform2D])
		"bullet_spawner":
			return _spawner(false)
		"laser_spawner":
			return _spawner(true)
		"attachment":
			var d := H.make_volley_data(1, 0.0, 30.0)
			d.shared_bullet_attachment = make_probe_scene()
			var v: BulletVolley2D = own.spawn_volley(d)
			return v.bullet_get_attachment(0)
	return null


func _free(victim: Object, how: String) -> void:
	match how:
		"free":
			victim.free()
		"release":
			BulletFactory2D.debug_free_like_release(victim)
		"parent":
			# A user node above it: the factory's holder, a spawner's enemy
			# node; volleys, lasers and attachments live in the factory, so
			# their user ancestor is the holder of the factory itself.
			var p: Node = (victim as Node).get_parent()
			if victim is BulletVolley2D or victim is LaserVolley2D or victim is BulletAttachment2D:
				p = holder
			p.free()
	seen.append([is_instance_valid(victim), is_instance_valid(victim) and (victim as Node).is_queued_for_deletion(), BulletFactory2D.debug_in_user_code_scope()])


func test_a_free_inside_user_code_acts_like_queue_free(c: Array = use_parameters(_cases())) -> void:
	var victim_kind: String = c[0]
	var channel: String = c[1]
	var how: String = c[2]
	var victim: Object = _victim(victim_kind)
	assert_not_null(victim, "%s: the victim exists" % victim_kind)
	var victim_ref: WeakRef = weakref(victim)
	var fire := func() -> void:
		if seen.is_empty() and victim_ref.get_ref() != null:
			_free(victim_ref.get_ref(), how)
	# The trigger: a factory volley that expires on its second tick, carries
	# a timer and an attachment whose disable callback runs the hook.
	var d := H.make_volley_data(1, 0.0, DT * 1.5)
	d.is_life_time_over_signal_enabled = true
	if channel == "attachment":
		d.shared_bullet_attachment = _hook_scene()
		AttachmentHookProbe2D.hook_on = ["disable"]
		AttachmentHookProbe2D.hook = fire
	var trigger: BulletVolley2D = own.spawn_volley(d)
	if channel == "signal":
		own.life_time_over.connect(func(_v, _i) -> void: fire.call())
	else:
		handle_events(own)
	if channel == "timer":
		trigger.attach_time_based_function(DT * 0.5, fire, false, true)
	for i in 6:
		if not seen.is_empty():
			break
		await idle(1)
	var label := "%s / %s / %s" % c
	assert_eq(seen.size(), 1, "%s: the free ran inside the channel" % label)
	if seen.size() == 1:
		assert_true(seen[0][2], "%s: inside the user-code scope" % label)
		assert_true(seen[0][0], "%s: still valid right after free() (refused, detached)" % label)
		assert_true(seen[0][1], "%s: queued for deletion" % label)
	await idle(2)
	assert_null(victim_ref.get_ref(), "%s: gone at the end of the frame" % label)
	if is_instance_valid(own):
		var books: Dictionary = own.debug_assert_no_dangling()
		assert_true(books.get("ok", false), "%s: books balanced: %s" % [label, books.get("error", "")])
	assert_eq(get_errors().filter(func(e): return not e.handled).map(func(e): return str(e.code)), [], "%s: no error" % label)


func _hook_scene() -> PackedScene:
	var probe := AttachmentHookProbe2D.new()
	var scene := PackedScene.new()
	assert_eq(scene.pack(probe), OK, "the hook probe packs")
	probe.free()
	return scene


func test_outside_user_code_free_deletes_at_once() -> void:
	var v: BulletVolley2D = own.spawn_volley(H.make_volley_data(2, 0.0, 30.0))
	assert_false(BulletFactory2D.debug_in_user_code_scope(), "game code runs outside the scope")
	v.free()
	assert_false(is_instance_valid(v), "Godot's own rule: deleted at once")
	var sp := _spawner(false)
	sp.free()
	assert_false(is_instance_valid(sp), "a spawner too")
	await idle(1)
	assert_true(own.debug_assert_no_dangling().get("ok", false), "books balanced")
