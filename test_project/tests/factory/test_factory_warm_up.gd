extends BlastTest
## Warm-up: what the first shot of something needs (looks painted, shaders
## compiled, frames cut out of their sheet) is made ready before it, by the
## spawners themselves or by `BulletFactory2D.warm_up(resource)`. Nothing of it
## is seen, nothing stays, nothing changes a shot.


func _stages() -> int:
	return factory.debug_get_look_stats().get("looks", 0)


func _dressed(preset: int) -> BulletVolleyData2D:
	var data := H.make_volley_data(4, 50.0, 5.0)
	data.look = BulletLook2D.create_preset(preset)
	return data


## Until nothing of the warm-up is drawn any more.
func _drawn_out(limit: int = 600) -> int:
	for i in limit:
		if factory.debug_get_warm_up_draws() == 0:
			return i
		await idle(1)
	return limit


func test_a_spawner_makes_its_look_ready_before_its_first_shot() -> void:
	var sp := make_spawner(_dressed(BulletLook2D.PRESET_FIREBALL), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	assert_eq(_stages(), 0, "not in the middle of _ready")
	await idle(1)
	assert_eq(_stages(), 1, "its look is painted")
	assert_gt(factory.debug_get_warm_up_draws(), 1, "the flight, the bursts and the afterglow are drawn once")
	assert_eq(factory.debug_get_active_volleys_amount(), 0, "nothing was fired")
	assert_lt(await _drawn_out(), 600, "and put away again")
	assert_true(sp.shoot_once(), "fires")
	await idle(3)
	assert_eq(_stages(), 1, "the shot wears what was made ready")
	assert_eq(factory.debug_get_warm_up_draws(), 0, "nothing new to compile")
	expect_no_errors()


## A level's spawners come in together: everything is drawn in the next frame.
## Later on every new shader waits for a frame of its own.
func test_a_level_in_progress_gets_one_new_shader_per_frame() -> void:
	make_spawner(_dressed(BulletLook2D.PRESET_FIREBALL), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	var shaders: int = factory.debug_get_warm_up_draws()
	assert_lt(await _drawn_out(), 6, "all %d at once while the level begins" % shaders)
	await idle(20)
	make_spawner(_dressed(BulletLook2D.PRESET_WATER), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	shaders = factory.debug_get_warm_up_draws()
	assert_gt(shaders, 2, "the case is there")
	assert_between(await _drawn_out(), shaders + 1, shaders + 5, "one after the other")


func test_new_data_and_edited_data_are_made_ready_too() -> void:
	var sp := make_spawner(H.make_volley_data(4, 50.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	assert_eq(_stages(), 0, "a plain bullet has no look")
	sp.spawn_data = _dressed(BulletLook2D.PRESET_ICE_SHARD)
	await idle(1)
	assert_eq(_stages(), 1, "another resource")
	sp.spawn_data.look = BulletLook2D.create_preset(BulletLook2D.PRESET_WATER)
	await idle(1)
	assert_eq(_stages(), 2, "the same resource with another look")
	var split := BulletSplitData2D.new()
	var stage := BulletSplitStage2D.new()
	stage.child_data = _dressed(BulletLook2D.PRESET_SMOKE)
	split.stages = [stage] as Array[BulletSplitStage2D]
	sp.split_data = split
	await idle(1)
	assert_eq(_stages(), 2, "splitting is off")
	sp.split_enabled = true
	await idle(1)
	assert_eq(_stages(), 3, "what its bullets burst into")


func test_a_laser_spawner_does_it_as_well() -> void:
	var sp := LaserSpawner2D.new()
	sp.shooting_enabled = false
	var data := LaserData2D.new()
	data.body_look = LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_FLAME_JET)
	data.lightning = LaserLightning2D.new()
	sp.laser_data = data
	add(sp)
	await idle(1)
	assert_gt(factory.debug_get_warm_up_draws(), 1, "the body's shader and the lightning's material")
	assert_lt(await _drawn_out(), 600, "put away again")


## Each thing a beam is painted with is drawn once, by itself.
func test_a_beams_look_and_its_lightning_are_both_drawn() -> void:
	var before := 0
	for resource: Resource in [LaserData2D.new(), LaserBodyLook2D.create_preset(LaserBodyLook2D.PRESET_FLAME_JET), LaserLightning2D.new()]:
		assert_true(factory.warm_up(resource), resource.get_class())
		var now: int = factory.debug_get_warm_up_draws()
		assert_gt(now, before, "%s: something new to draw" % resource.get_class())
		before = now


## Drivers build into a shader whether bullets have a color each: the first colored
## shot of a look waited again (radeonsi, Compatibility: 13 ms).
func test_colored_bullets_are_drawn_by_themselves() -> void:
	for data: BulletVolleyData2D in [_dressed(BulletLook2D.PRESET_FLAME), H.make_volley_data(4, 50.0, 5.0)]:
		assert_true(factory.warm_up(data))
		var plain: int = factory.debug_get_warm_up_draws()
		assert_true(factory.warm_up(data))
		assert_eq(factory.debug_get_warm_up_draws(), plain, "known")
		data.use_bullet_colors = true
		assert_true(factory.warm_up(data))
		assert_eq(factory.debug_get_warm_up_draws(), plain + 1, "its bullets once more, with colors")
	expect_no_errors()


func test_a_spawner_that_colors_its_bullets_makes_that_ready() -> void:
	var sp := make_spawner(_dressed(BulletLook2D.PRESET_WATER), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	assert_lt(await _drawn_out(), 600)
	sp.bullet_color_mode = BulletSpawner2D.COLOR_MODE_RANDOM_FROM_GRADIENT
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 1, "only the bullets themselves")


func test_a_spawner_without_a_factory_says_nothing() -> void:
	var sp := BulletSpawner2D.new()
	sp.shooting_enabled = false
	sp.spawn_data = _dressed(BulletLook2D.PRESET_FIREBALL)
	add_in_own_world(sp)
	await idle(3)
	expect_warning_sequence([])
	expect_no_errors()


func test_everything_that_draws_can_be_made_ready_by_hand() -> void:
	var layer := H.make_effect_layer(EffectLayerData2D.EFFECT_ON_HIT)
	var effect := LaserEffectData2D.new()
	effect.effect = layer
	effect.burst = LookBurst2D.new()
	var laser := LaserData2D.new()
	laser.muzzle_look = LaserSpriteLook2D.new()
	laser.muzzle_look.frames = H.make_sprite_frames()
	laser.effects = [effect]
	var pickup := BulletPickupData2D.new()
	pickup.look = BulletLook2D.create_preset(BulletLook2D.PRESET_GOLD)
	for resource: Resource in [_dressed(BulletLook2D.PRESET_FLAME), BulletLook2D.create_preset(BulletLook2D.PRESET_POISON_DROP), LaserBodyLook2D.new(), LaserLightning2D.new(), LookBurst2D.new(), layer, effect, laser, pickup, BulletSplitData2D.new()]:
		assert_true(factory.warm_up(resource), resource.get_class())
		assert_true(factory.warm_up(resource), "%s again" % resource.get_class())
	assert_eq(_stages(), 3, "flame, poison and the pickup's gold")
	expect_no_errors()


## What a pickup shows when it is collected is drawn by a material of its own.
func test_the_collect_effect_of_a_pickup_is_made_ready() -> void:
	var pickup := BulletPickupData2D.new()
	assert_true(factory.warm_up(pickup))
	var plain: int = factory.debug_get_warm_up_draws()
	pickup.collect_effect = H.make_effect_layer(EffectLayerData2D.EFFECT_ON_HIT)
	pickup.collect_effect.material = CanvasItemMaterial.new()
	(pickup.collect_effect.material as CanvasItemMaterial).blend_mode = CanvasItemMaterial.BLEND_MODE_ADD
	assert_true(factory.warm_up(pickup))
	assert_eq(factory.debug_get_warm_up_draws(), plain + 1)
	expect_no_errors()


func test_what_draws_nothing_is_refused() -> void:
	assert_false(factory.warm_up(null))
	expect_error_sequence(["BulletFactory2D.warm_up: resource is null."])
	assert_false(factory.warm_up(BulletSpeedData2D.new()))
	expect_error_sequence(["BulletFactory2D.warm_up: nothing is drawn with a BulletSpeedData2D. Pass a BulletVolleyData2D, LaserData2D, BulletPickupData2D, BulletSplitData2D, BulletLook2D, LookBurst2D, LaserBodyLook2D, LaserLightning2D, EffectLayerData2D, LaserEffectData2D, BulletStatus2D or BulletExplosion2D."])
	var outside: BulletFactory2D = BulletFactory2D.new()
	assert_false(outside.warm_up(LookBurst2D.new()))
	expect_error_sequence(["BulletFactory2D.warm_up: the factory is not in the scene tree. Add it first."])
	outside.free()


## A sheet is cut before the shot, once however many spawners share it.
func test_frames_of_a_sheet_are_cut_before_the_shot() -> void:
	var sheet := ImageTexture.create_from_image(Image.create_empty(64, 16, false, Image.FORMAT_RGBA8))
	var frames := SpriteFrames.new()
	for i in 4:
		var part := AtlasTexture.new()
		part.atlas = sheet
		part.region = Rect2(16 * i, 0, 16, 16)
		frames.add_frame("default", part)
	var data := H.make_volley_data(4, 50.0, 5.0)
	data.sprite_frames = frames
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	var cut: Dictionary = factory.debug_get_frame_cache_stats()
	assert_eq(cut.builds, 4, "every frame, once")
	assert_eq(cut.sheet_reads, 1, "the sheet was read once")
	assert_true(sp.shoot_once())
	assert_eq(factory.debug_get_frame_cache_stats().builds, 4, "the shot finds them")


func test_a_full_reset_keeps_the_shaders_but_lets_go_of_the_rest() -> void:
	factory.warm_up(_dressed(BulletLook2D.PRESET_FIREBALL))
	assert_gt(factory.debug_get_warm_up_draws(), 0)
	var shaders: int = factory.debug_get_look_stats().shaders
	await idle(1)
	factory.reset()
	assert_eq(factory.debug_get_warm_up_draws(), 0, "nothing left to draw")
	assert_eq(_stages(), 0, "no look either")
	factory.warm_up(_dressed(BulletLook2D.PRESET_FIREBALL))
	assert_eq(factory.debug_get_look_stats().shaders, shaders, "compiled once per game")


## Handlers of a look edited in place run inside the warm-up: they may free the
## factory or the spawner.
func test_user_code_inside_may_free_everything(who: String = use_parameters(["factory", "spawner", "both"])) -> void:
	var data := _dressed(BulletLook2D.PRESET_FIREBALL)
	var sp := make_spawner(data, BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(2)
	var bursts: Array = data.look.bursts
	var fresh := LookBurst2D.new()
	data.look.changed.connect(func() -> void:
		if who != "spawner" and is_instance_valid(factory):
			factory.queue_free()
		if who != "factory" and is_instance_valid(sp):
			sp.queue_free())
	bursts.append(fresh)
	assert_eq(factory.warm_up(data), who == "spawner", "false once the factory is on its way out")
	await idle(3)
	assert_eq(is_instance_valid(factory), who == "spawner", "the factory")
	assert_eq(is_instance_valid(sp), who == "factory", "the spawner")
	expect_no_errors()


## Nobody's material lives longer for the warm-up. A shader does, for a moment:
## the last thing that holds a scripted one may be the warm-up itself.
func test_a_shaders_farewell_may_ask_for_more() -> void:
	var script := GDScript.new()
	script.source_code = "extends Shader\nvar on_farewell: Callable\nfunc _notification(what: int) -> void:\n\tif what == NOTIFICATION_PREDELETE and on_farewell.is_valid():\n\t\ton_farewell.call()\n"
	script.reload()
	var said: Array = []
	var f := factory
	var data := H.make_volley_data(4, 50.0, 5.0)
	var shader := Shader.new()
	shader.set_script(script)
	shader.set("code", "shader_type canvas_item;\nuniform float own = 1.0;\nvoid fragment() { COLOR.r = own; }")
	shader.set("on_farewell", func() -> void:
		said.append(f.warm_up(LookBurst2D.new())))
	var material := ShaderMaterial.new()
	material.shader = shader
	data.material = material
	var held: WeakRef = weakref(material)
	factory.warm_up(data)
	shader = null
	material = null
	data = null
	assert_null(held.get_ref(), "the material went with its data")
	assert_eq(said, [], "the shader is still needed")
	for i in 600:
		if not said.is_empty():
			break
		await idle(1)
	assert_eq(said, [true], "and one more was made ready")
	assert_lt(await _drawn_out(), 600, "which goes away too")


## The dice of looks and sounds are where they were: a level plays the same.
func test_warming_up_rolls_nothing() -> void:
	var rolls: Array = []
	for warm: bool in [false, true]:
		factory.debug_seed_cosmetic_rng(7)
		seed(7)
		if warm:
			factory.warm_up(_dressed(BulletLook2D.PRESET_SAND))
		var volley: BulletVolley2D = factory.spawn_volley(_dressed(BulletLook2D.PRESET_WATER))
		await idle(2)
		rolls.append([randi(), Array(volley.multimesh.buffer)])
		factory.reset()
		await idle(1)
	assert_eq(rolls[0], rolls[1])


func test_status_warms_both_the_carrier_and_shell_once() -> void:
	var status := BulletStatus2D.new()
	status.surface = BulletStatus2D.SURFACE_ICE
	assert_true(factory.warm_up(status))
	assert_eq(factory.debug_get_warm_up_draws(), 2)
	assert_true(factory.warm_up(status))
	assert_eq(factory.debug_get_warm_up_draws(), 2)


# ---- What others than the shots draw ------------------------------------------------------


func _fire_status() -> BulletStatus2D:
	return BulletStatus2D.create_preset(BulletStatus2D.PRESET_BURNING)


func _draws_after(node: Node) -> int:
	assert_eq(factory.debug_get_warm_up_draws(), 0, "nothing yet")
	add(node)
	await idle(1)
	return factory.debug_get_warm_up_draws()


func test_what_a_clash_gives_is_made_ready() -> void:
	var sp := make_spawner(H.make_volley_data(4, 50.0, 5.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	await idle(1)
	assert_lt(await _drawn_out(), 600)
	sp.clash = BulletClash2D.new()
	sp.clash.gives_statuses = [_fire_status()] as Array[BulletStatus2D]
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 0, "clashing is off")
	sp.clash_enabled = true
	await idle(1)
	assert_gt(factory.debug_get_warm_up_draws(), 0)
	expect_no_errors()


func test_what_a_zone_gives_is_made_ready(what: String = use_parameters(["bullet_status", "reflected_data", "pickup"])) -> void:
	var zone := BulletZone2D.new()
	assert_eq(await _draws_after(zone), 0, "an empty one has nothing")
	match what:
		"bullet_status": zone.bullet_status = _fire_status()
		"reflected_data": zone.reflected_data = _dressed(BulletLook2D.PRESET_FLAME)
		"pickup": zone.pickup = BulletPickupData2D.new()
	await idle(1)
	assert_gt(factory.debug_get_warm_up_draws(), 0, "set later")
	expect_no_errors()


func test_what_a_hurtbox_gives_is_made_ready(what: String = use_parameters(["touch_statuses", "start_statuses", "death_explosion"])) -> void:
	var body := Node2D.new()
	var box := BulletHurtbox2D.new()
	body.add_child(box)
	var explosion := BulletExplosion2D.new()
	explosion.bursts = [LookBurst2D.new()] as Array[LookBurst2D]
	explosion.bursts[0].layers = [LookBody2D.new()] as Array[LookLayer2D]
	var statuses: Array[BulletStatus2D] = [_fire_status()]
	box.set(what, explosion if what == "death_explosion" else statuses)
	assert_gt(await _draws_after(body), 0)
	expect_no_errors()


func test_what_a_state_begins_with_is_made_ready() -> void:
	var actor := BulletActor2D.new()
	var state := ActorState2D.new()
	actor.add_child(state)
	assert_eq(await _draws_after(actor), 1, "a plain one has its flash")
	assert_lt(await _drawn_out(), 600)
	var dark := BulletActor2D.new()
	dark.flash_sec = 0.0
	assert_eq(await _draws_after(dark), 0, "one that never flashes has nothing")
	state.entry_status = _fire_status()
	await idle(1)
	assert_gt(factory.debug_get_warm_up_draws(), 0)
	expect_no_errors()


## Five hundred mobs share their resources: only the first asks for them.
func test_a_crowd_asks_once() -> void:
	var status := _fire_status()
	status.bursts = [LookBurst2D.new()] as Array[LookBurst2D]
	for i in 20:
		var box := BulletHurtbox2D.new()
		box.touch_statuses = [status] as Array[BulletStatus2D]
		var body := Node2D.new()
		body.add_child(box)
		add(body)
	await idle(1)
	assert_gt(factory.debug_get_warm_up_draws(), 0)
	assert_eq(factory.debug_get_warm_up_asked(), 1)
	factory.reset()
	assert_eq(factory.debug_get_warm_up_asked(), 0, "after a reset everything is new again")
	expect_no_errors()


## A row of Y-Sorting gives tinted bullets a color each: another format than theirs.
func test_tinted_bullets_in_y_sorted_rows_are_made_ready(dressed: bool = use_parameters([false, true])) -> void:
	var world := Node2D.new()
	world.y_sort_enabled = true
	add(world)
	factory.y_sort_root = factory.get_path_to(world)
	factory.y_sort_bullets = true
	await idle(2)
	var data := _dressed(BulletLook2D.PRESET_FLAME) if dressed else H.make_volley_data(4, 50.0, 5.0)
	assert_true(factory.warm_up(data))
	var plain: int = factory.debug_get_warm_up_draws()
	data.self_modulate = Color(1, 0.5, 0.5)
	assert_true(factory.warm_up(data))
	assert_eq(factory.debug_get_warm_up_draws(), plain + 1)
	data.self_modulate = Color.WHITE
	data.fade_in_sec = 0.5
	assert_true(factory.warm_up(data))
	assert_eq(factory.debug_get_warm_up_draws(), plain + 1, "a fade tints them the same way")
	factory.y_sort_bullets = false # a freed world is no missing one
	expect_no_errors()


# ---- Whoever shoots, wherever, whenever -----------------------------------------------------


func test_a_turret_makes_the_shots_of_its_gun_ready() -> void:
	var turret := BulletTurret2D.new()
	turret.target_source = BulletTurret2D.SOURCE_MOUSE
	var gun := make_spawner(_dressed(BulletLook2D.PRESET_FLAME), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	gun.get_parent().remove_child(gun)
	turret.add_child(gun)
	assert_gt(await _draws_after(turret), 0)
	assert_lt(await _drawn_out(), 600)
	factory.spawn_volley(gun.spawn_data) # without a target the turret holds its fire
	await idle(2)
	assert_eq(factory.debug_get_warm_up_draws(), 0, "nothing new to compile")
	assert_eq(_stages(), 1)
	expect_no_errors()


## Escort bullets fly with their own volley's look: nothing more to make ready.
func test_escorts_draw_nothing_new() -> void:
	var sp := make_spawner(_dressed(BulletLook2D.PRESET_FLAME), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	sp.escorts = BulletEscort2D.new()
	await idle(1)
	assert_lt(await _drawn_out(), 600)
	var looks: Dictionary = factory.debug_get_look_stats()
	assert_true(sp.shoot_once())
	await idle(3)
	assert_eq(factory.debug_get_look_stats().shaders, looks.shaders)
	assert_eq(_stages(), 1)
	assert_eq(factory.debug_get_warm_up_draws(), 0)
	expect_no_errors()


## Each factory draws with materials of its own; the shaders are the same.
func test_a_second_factory_makes_it_ready_for_itself() -> void:
	var data := _dressed(BulletLook2D.PRESET_FLAME)
	assert_true(factory.warm_up(data))
	var draws: int = factory.debug_get_warm_up_draws()
	var shaders: int = factory.debug_get_look_stats().shaders
	var other := BulletFactory2D.new()
	add(other)
	assert_eq(other.debug_get_warm_up_draws(), 0)
	assert_true(other.warm_up(data))
	assert_eq(other.debug_get_warm_up_draws(), draws)
	assert_eq(other.debug_get_look_stats().shaders, shaders, "nothing compiled twice")
	assert_eq(factory.debug_get_warm_up_draws(), draws, "the first one is not touched")
	other.free()
	assert_lt(await _drawn_out(), 600)
	expect_no_errors()


## A loading screen pauses the game: what is made ready is drawn all the same, and put away after it.
func test_it_works_while_the_game_is_paused() -> void:
	get_tree().paused = true
	assert_true(factory.warm_up(_dressed(BulletLook2D.PRESET_FLAME)))
	var draws: int = factory.debug_get_warm_up_draws()
	assert_gt(draws, 0)
	await idle(10)
	get_tree().paused = false
	assert_lt(await _drawn_out(), 20, "put away once it goes on")
	expect_no_errors()


## The first hit of a level showed its flash with a shader nobody had compiled: 90 ms in
## the middle of the fight, in every game that was started for the first time.
func test_the_flash_of_a_hurtbox_is_made_ready() -> void:
	var first := BulletHurtbox2D.new()
	add(first)
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 1, "the shader that paints a body")
	assert_lt(await _drawn_out(), 600)
	add(BulletHurtbox2D.new())
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 0, "one for all of them")
	for i in 3:
		add(BulletActor2D.new())
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 1, "a character without a picture is a circle")
	expect_no_errors()


## A shader is compiled once per way of drawing: 65 ms more at the first hit of each.
func test_the_flash_is_made_ready_for_every_kind_of_body() -> void:
	var textured := Polygon2D.new()
	textured.texture = PlaceholderTexture2D.new()
	var mesh := MeshInstance2D.new()
	mesh.mesh = QuadMesh.new()
	for body: Node2D in [Sprite2D.new(), Polygon2D.new(), textured, mesh, Line2D.new()]:
		body.add_child(BulletHurtbox2D.new())
		add(body)
		await idle(1)
		assert_eq(factory.debug_get_warm_up_draws(), 1, "%s: a way of its own" % body.get_class())
		assert_lt(await _drawn_out(), 600)
	var animated := AnimatedSprite2D.new()
	animated.add_child(BulletHurtbox2D.new())
	add(animated)
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 0, "drawn like a Sprite2D")
	expect_no_errors()


func test_a_hurtbox_that_never_flashes_asks_for_nothing() -> void:
	var dark := BulletHurtbox2D.new()
	dark.flash_sec = 0.0
	add(dark)
	var clear := BulletHurtbox2D.new()
	clear.flash_color = Color(1, 1, 1, 0)
	add(clear)
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 0)
	dark.flash_sec = 0.1
	await idle(1)
	assert_eq(factory.debug_get_warm_up_draws(), 1, "it does from now on")
	expect_no_errors()


func test_status_and_flash_are_warmed_for_each_body_in_either_order(first: bool = use_parameters([true, false])) -> void:
	var status := BulletStatus2D.new()
	status.surface = BulletStatus2D.SURFACE_ICE
	if first:
		assert_true(factory.warm_up(status))
		assert_lt(await _drawn_out(), 600)
	var body := Polygon2D.new()
	body.add_child(BulletHurtbox2D.new())
	assert_eq(await _draws_after(body), 2 if first else 1, "flash plus any known surface")
	assert_lt(await _drawn_out(), 600)
	if not first:
		assert_true(factory.warm_up(status))
		assert_eq(factory.debug_get_warm_up_draws(), 3, "sprite, shell and the polygon")
		assert_lt(await _drawn_out(), 600)
	var line := Line2D.new()
	var dark := BulletHurtbox2D.new()
	dark.flash_sec = 0.0
	line.add_child(dark)
	assert_eq(await _draws_after(line), 1, "surface only")


func test_an_invisible_status_warms_no_paint_but_still_warms_its_bursts() -> void:
	var status := BulletStatus2D.new()
	status.surface = BulletStatus2D.SURFACE_NONE
	assert_true(factory.warm_up(status))
	assert_eq(factory.debug_get_warm_up_draws(), 0)
	status.surface = BulletStatus2D.SURFACE_ICE
	status.surface_strength = 0.0
	assert_true(factory.warm_up(status))
	assert_eq(factory.debug_get_warm_up_draws(), 0)
	var burst := LookBurst2D.new()
	burst.layers = [LookParticles2D.new()]
	status.bursts = [burst] as Array[LookBurst2D]
	assert_true(factory.warm_up(status))
	assert_gt(factory.debug_get_warm_up_draws(), 0)
