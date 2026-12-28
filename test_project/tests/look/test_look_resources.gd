extends BlastTest
## The looks as resources: presets are ordinary layers, one layer serves many
## looks, every edit is heard once, broken arrays are refused, scenes keep
## everything. (Wrong values: data/test_data_setter_contract.)


func test_presets_replace_the_layers_and_keep_the_colors() -> void:
	var look := BulletLook2D.new()
	assert_eq(look.get_matching_preset(), BulletLook2D.PRESET_CUSTOM, "nothing yet")
	look.recolor = true
	look.color = Color.CYAN
	look.size = 2.0
	look.apply_preset(BulletLook2D.PRESET_FIREBALL)
	assert_eq(look.get_matching_preset(), BulletLook2D.PRESET_FIREBALL, "a fireball")
	assert_eq([look.recolor, look.color, look.size], [true, Color.CYAN, 2.0], "a blue one, twice as big")
	(look.layers[0] as LookLayer2D).brightness += 0.5
	assert_eq(look.get_matching_preset(), BulletLook2D.PRESET_CUSTOM, "changed by hand")
	look.apply_preset(99 as BulletLook2D.Preset)
	expect_error_sequence(["BulletLook2D.apply_preset: unknown preset, keeping the old look."])
	assert_null(BulletLook2D.create_preset(0 as BulletLook2D.Preset), "Custom is nothing to make")
	assert_null(BulletLook2D.create_preset(BulletLook2D.get_preset_names().size() as BulletLook2D.Preset), "nor is this")
	expect_error_sequence(["BulletLook2D.create_preset: preset must be between 1 and 60, nothing created.", "BulletLook2D.create_preset: preset must be between 1 and 60, nothing created."])


func test_names_and_constants_agree() -> void:
	var names := BulletLook2D.get_preset_names()
	var constants := ClassDB.class_get_enum_constants("BulletLook2D", "Preset")
	assert_eq(names.size(), constants.size(), "one name each")
	for i in names.size():
		var constant: String = "PRESET_" + names[i].to_upper().replace(" ", "_")
		assert_eq(ClassDB.class_get_integer_constant("BulletLook2D", constant), i, constant)


func test_every_edit_is_heard_once() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_ICE_SHARD)
	watch_signals(look)
	look.size = 1.5
	assert_signal_emit_count(look, "changed", 1, "its own")
	look.size = 1.5
	assert_signal_emit_count(look, "changed", 1, "the same value is no edit")
	(look.layers[0] as LookLayer2D).glow = 0.123
	assert_signal_emit_count(look, "changed", 2, "a layer's")
	(look.bursts[0] as LookBurst2D).chance = 0.4
	assert_signal_emit_count(look, "changed", 3, "a burst's")
	((look.bursts[0] as LookBurst2D).layers[0] as LookLayer2D).brightness = 0.77
	assert_signal_emit_count(look, "changed", 4, "a burst's layer's")
	var ramp := Gradient.new()
	look.gradient = ramp
	ramp.set_color(0, Color.RED)
	assert_signal_emit_count(look, "changed", 6, "a gradient, and an edit of it")
	var old: LookLayer2D = look.layers[0]
	look.layers = [LookBody2D.new()]
	assert_signal_emit_count(look, "changed", 7, "other layers")
	old.glow = 0.5
	assert_signal_emit_count(look, "changed", 7, "the old ones are not listened to any more")


func test_one_layer_serves_two_looks() -> void:
	var shards := LookSatellites2D.new()
	var a := BulletLook2D.new()
	var b := BulletLook2D.new()
	a.layers = [shards]
	b.layers = [shards, shards] # twice in one look: heard once
	watch_signals(a)
	watch_signals(b)
	shards.count = 9
	assert_signal_emit_count(a, "changed", 1)
	assert_signal_emit_count(b, "changed", 1)


func test_looks_are_saved_whole() -> void:
	var look := BulletLook2D.create_preset(BulletLook2D.PRESET_METEOR)
	look.gradient = Gradient.new()
	look.gradient_mode = BulletLook2D.GRADIENT_OVER_TIME
	var path := "user://zz_look.tres"
	assert_eq(ResourceSaver.save(look, path), OK)
	assert_false(FileAccess.get_file_as_string(path).contains("\npreset ="), "the preset itself is never saved")
	var back: BulletLook2D = ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE)
	DirAccess.remove_absolute(path)
	assert_eq(back.get_matching_preset(), BulletLook2D.PRESET_METEOR, "every layer and burst came back")
	assert_eq(back.gradient_mode, BulletLook2D.GRADIENT_OVER_TIME)


func test_holes_and_too_many_layers_are_no_trouble() -> void:
	var look := BulletLook2D.new()
	var many: Array[LookLayer2D] = [null]
	for i in 70:
		many.append(LookBody2D.new())
	look.layers = many
	look.bursts = [null, LookBurst2D.new()]
	var d := H.make_volley_data(1)
	d.look = look
	var v := factory.spawn_volley(d)
	step_factory(2)
	assert_eq(v.debug_check_invariants(), "")
	expect_warning_sequence(["BulletLook2D: a look or burst draws at most 64 layers, the rest is left out."])


func test_a_preset_menu_edit_shows_in_the_inspector() -> void:
	var look := BulletLook2D.new()
	assert_false(is_editor_visible(look, "color"), "recolor is off")
	assert_false(is_editor_visible(look, "gradient_mode"), "no gradient")
	look.recolor = true
	look.gradient = Gradient.new()
	assert_true(is_editor_visible(look, "color"))
	assert_true(is_editor_visible(look, "gradient_mode"))
	assert_false(is_editor_visible(look, "gradient_speed"), "only over time")
	look.gradient_mode = BulletLook2D.GRADIENT_OVER_TIME
	assert_true(is_editor_visible(look, "gradient_speed"))
