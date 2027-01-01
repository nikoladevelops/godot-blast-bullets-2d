extends BlastTest
## The debugger names what was first drawn without a warm-up, and how long that
## frame took. It hears nothing while it is closed, and a look made ready by a
## spawner, by `warm_up` or by an earlier shot is never named. A release library
## has no hints at all.

const MANIFEST := "res://addons/blastbullets2d/blastbullets2d.gdextension"



## Holds the frame up after the debugger looked at the clock, as a compiling shader does.
class Hitch extends Node:
	var msec := 60

	func _init() -> void:
		process_priority = 1000

	func _process(_delta: float) -> void:
		OS.delay_msec(msec)
		msec = 0


func _dressed(preset := BulletLook2D.PRESET_FIREBALL) -> BulletVolleyData2D:
	var data := H.make_volley_data(4, 50.0, 5.0)
	data.look = BulletLook2D.create_preset(preset)
	return data


func _hints() -> PackedStringArray:
	return factory.debug_get_warm_up_hints()


## Hints after `named` unprepared first frames: none from a release library
## (CI: its manifest names no debug build. tools/run_release_tests.py says so).
func _expected(named: int) -> int:
	var is_release := OS.has_environment("GODOTPP_RELEASE_LIBRARY") or not FileAccess.get_file_as_string(MANIFEST).contains("template_debug")
	return 0 if is_release else named


func _painted() -> ShaderMaterial:
	var material := ShaderMaterial.new()
	material.shader = Shader.new()
	material.shader.code = "shader_type canvas_item; // %d" % material.get_instance_id()
	return material


func test_the_first_frame_of_an_unprepared_look_is_named_once() -> void:
	factory.is_debugger_enabled = true
	await idle(2)
	factory.spawn_volley(_dressed())
	assert_eq(_hints().size(), 0, "its frame is not over")
	add(Hitch.new())
	await idle(3)
	assert_eq(_hints().size(), _expected(1))
	if _hints().is_empty():
		return
	var words := RegEx.create_from_string("^First frame using Fireball took (\\d+) ms\\. Call factory\\.warm_up\\(data\\) while the level loads\\.$").search(_hints()[0])
	assert_not_null(words, _hints()[0])
	if words != null:
		assert_between(int(words.get_string(1)), 60, 2000, "the measured frame")
	factory.spawn_volley(_dressed())
	await idle(3)
	assert_eq(_hints().size(), 1, "only the first time")
	expect_no_errors()


func test_what_was_made_ready_is_not_named(how: String = use_parameters(["warm_up", "spawner", "warm_up before a reset", "closed"])) -> void:
	var data := _dressed()
	factory.is_debugger_enabled = how != "closed"
	match how:
		"warm_up":
			assert_true(factory.warm_up(data))
		"spawner":
			make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
			await idle(2)
		"warm_up before a reset":
			assert_true(factory.warm_up(data))
			await idle(5)
			factory.reset()
			await idle(3)
	var v := factory.spawn_volley(data)
	await idle(3)
	v.clear_all_bullets()
	await physics(2)
	await idle(3)
	assert_eq(_hints(), PackedStringArray(), "nothing to say")
	if how == "closed":
		factory.is_debugger_enabled = true
		factory.spawn_volley(data)
		await idle(3)
		assert_eq(_hints(), PackedStringArray(), "it was drawn before the debugger opened")
	expect_no_errors()


func test_closing_forgets_the_hints() -> void:
	factory.is_debugger_enabled = true
	factory.spawn_volley(_dressed())
	await idle(3)
	assert_eq(_hints().size(), _expected(1))
	factory.is_debugger_enabled = false
	assert_eq(_hints(), PackedStringArray())


func test_everything_warm_up_prepares_is_named(what: String = use_parameters(["set_look", "burst", "material", "colors", "beam", "lightning", "beam material", "effect"])) -> void:
	var prepared: Resource
	var fire: Callable
	var named := ""
	match what:
		"set_look":
			var look := BulletLook2D.create_preset(BulletLook2D.PRESET_WATER)
			var v := factory.spawn_volley(H.make_volley_data(4, 0.0, 30.0))
			prepared = look
			named = "Water"
			fire = func() -> void: v.set_look(look)
		"burst":
			var burst := LookBurst2D.new()
			burst.layers = [LookParticles2D.new()]
			burst.resource_name = "Boom"
			prepared = burst
			named = "Boom"
			fire = func() -> void: factory.play_burst(burst, Vector2.ZERO)
		"material", "colors":
			var data := H.make_volley_data(4, 50.0, 5.0)
			data.material = _painted()
			data.material.resource_name = "Glow"
			if what == "colors":
				data.use_bullet_colors = true
			prepared = data
			named = "Glow"
			fire = func() -> void: factory.spawn_volley(data)
		"beam", "lightning", "beam material":
			var laser := H.make_laser()
			if what == "beam":
				laser.body_look = LaserBodyLook2D.new()
				laser.body_look.resource_name = "Ray"
				named = "Ray"
			elif what == "lightning":
				laser.lightning = LaserLightning2D.new()
				laser.lightning.resource_name = "Arc"
				laser.lightning.material = _painted()
				named = "Arc"
			else:
				laser.body_material = _painted()
				laser.body_material.resource_name = "Hot"
				named = "Hot"
			prepared = laser
			fire = func() -> void: factory.spawn_laser(laser, [Transform2D.IDENTITY])
		"effect":
			var layer := H.make_effect_layer(EffectLayerData2D.EFFECT_ON_SPAWN)
			layer.material = _painted()
			layer.material.resource_name = "Flash"
			prepared = layer
			named = "Flash"
			fire = func() -> void: factory.spawn_layer_effect(layer, Transform2D.IDENTITY)
	factory.is_debugger_enabled = true
	await idle(2)
	fire.call()
	await idle(3)
	assert_eq(_hints().size(), _expected(1), what)
	if _expected(1) == 1:
		assert_string_contains(" ".join(_hints()), "First frame using %s took" % named)
	fire.call()
	await idle(3)
	assert_eq(_hints().size(), _expected(1), "once")
	# The same on a factory that was warmed up.
	factory.is_debugger_enabled = false
	var other: BulletFactory2D = add(BulletFactory2D.new())
	other.is_debugger_enabled = true
	assert_true(other.warm_up(prepared))
	factory = other
	if what != "set_look":
		fire.call()
		await idle(3)
	assert_eq(_hints(), PackedStringArray(), "ready")
	expect_no_errors()
