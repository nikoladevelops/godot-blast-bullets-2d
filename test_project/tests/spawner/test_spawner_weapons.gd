extends BlastTest
## Ready-made weapons (apply_weapon_preset, get_weapon_preset_settings and the
## inspector's weapon_preset menu of BulletSpawner2D and LaserSpawner2D): each is
## a list of ordinary settings that shoots, looks like something and hits. A
## change of weapon leaves nothing of the last one behind, keeps what the game
## wired up (masks, targets, custom data) and can be taken back.
## own process: long

const TARGETS := &"weapon_targets"


func _names(lasers: bool) -> PackedStringArray:
	return LaserSpawner2D.get_weapon_preset_names() if lasers else BulletSpawner2D.get_weapon_preset_names()


func _settings(lasers: bool, weapon: int) -> Dictionary:
	return LaserSpawner2D.get_weapon_preset_settings(weapon as LaserSpawner2D.Weapon) if lasers else BulletSpawner2D.get_weapon_preset_settings(weapon as BulletSpawner2D.Weapon)


func _gun(lasers: bool) -> PatternSpawner2D:
	var gun: PatternSpawner2D = LaserSpawner2D.new() if lasers else BulletSpawner2D.new()
	gun.set("shooting_enabled", false)
	gun.set("show_pattern_preview", false)
	add(gun)
	return gun


## Everything a weapon wrote, as plain values (resources by their content).
func _dump(value: Variant, depth := 0) -> Variant:
	if value is Resource and depth < 8:
		var out := {"class": (value as Resource).get_class()}
		for p in (value as Resource).get_property_list():
			if p.usage & PROPERTY_USAGE_STORAGE and not String(p.name).begins_with("resource_") and p.name != "script":
				out[p.name] = _dump((value as Resource).get(p.name), depth + 1)
		return out
	if value is Array:
		return (value as Array).map(func(entry: Variant) -> Variant: return _dump(entry, depth + 1))
	return value


func _state(gun: PatternSpawner2D, keys: Array) -> String:
	var out := {}
	for key: String in keys:
		out[key] = _dump(gun.get(key))
	return var_to_str(out)


func test_the_lists_fit_the_enums() -> void:
	for cls in ["BulletSpawner2D", "LaserSpawner2D"]:
		var names := _names(cls == "LaserSpawner2D")
		var constants := ClassDB.class_get_enum_constants(cls, "Weapon")
		assert_eq(constants.size(), names.size(), "%s: one name per weapon" % cls)
		for id in range(1, names.size()):
			assert_eq(constants[id], "WEAPON_" + names[id].to_upper().replace(" ", "_"), "%s weapon %d" % [cls, id])
		assert_eq(ClassDB.class_get_integer_constant(cls, "WEAPON_NONE"), 0, "none is 0")


func test_every_weapon_sets_the_same_properties_and_only_real_ones(lasers: bool = use_parameters([false, true])) -> void:
	var gun := _gun(lasers)
	var first := _settings(lasers, 1).keys()
	# Only while it homes: whom and how fast it chases stays the spawner's own.
	var homing := ["homing_smoothing", "homing_delay_sec"]
	for id in range(1, _names(lasers).size()):
		var settings := _settings(lasers, id)
		var keys := settings.keys().filter(func(key: String) -> bool: return key not in homing)
		assert_eq(keys, first, "%s sets what the others set" % _names(lasers)[id])
		assert_eq(gun.apply_settings(settings), settings.size(), "%s: every setting is taken" % _names(lasers)[id])
		for key: String in settings:
			if settings[key] is float:
				assert_almost_eq(float(gun.get(key)), float(settings[key]), 0.0001, "%s.%s" % [_names(lasers)[id], key])
			else:
				assert_eq(gun.get(key), settings[key], "%s.%s" % [_names(lasers)[id], key])
	expect_warning_sequence([])


func test_every_weapon_shoots_and_hits(lasers: bool = use_parameters([false, true])) -> void:
	for id in range(1, _names(lasers).size()):
		var title := _names(lasers)[id]
		var hits := [0]
		var gun := _gun(lasers)
		var target: Area2D = make_area(Vector2(120, 0))
		target.add_to_group(TARGETS)
		if lasers:
			(gun as LaserSpawner2D).apply_weapon_preset(id as LaserSpawner2D.Weapon)
			var data := (gun as LaserSpawner2D).laser_data
			data.collision_mask = target.collision_layer
			if data.aim != LaserData2D.LASER_AIM_PATTERN:
				gun.set("laser_target_source", LaserSpawner2D.LASER_TARGET_NODE_GROUP)
				gun.set("laser_target_group", TARGETS)
			(gun as LaserSpawner2D).laser_hit.connect(func(_l: Variant, _b: Variant, _t: Variant, _p: Variant) -> void: hits[0] += 1)
		else:
			gun.set("homing_node_group", TARGETS)
			(gun as BulletSpawner2D).apply_weapon_preset(id as BulletSpawner2D.Weapon)
			(gun as BulletSpawner2D).spawn_data.collision_mask = target.collision_layer
			(gun as BulletSpawner2D).area_entered.connect(func(_t: Variant, _v: Variant, _b: Variant) -> void: hits[0] += 1)
		await idle(1)
		gun.set("shooting_enabled", true)
		for frame in 150:
			await idle(1)
			if hits[0] > 0:
				break
		assert_gt(hits[0], 0, "%s hits a target 120 px ahead" % title)
		gun.set("shooting_enabled", false)
		factory.clear_active_bullets()
		factory.clear_active_lasers()
		gun.queue_free()
		target.queue_free()
		await idle(3)


func test_a_change_of_weapon_leaves_nothing_behind(lasers: bool = use_parameters([false, true])) -> void:
	var count := _names(lasers).size()
	var gun := _gun(lasers)
	for id in range(1, count):
		var fresh := _gun(lasers)
		var keys := _settings(lasers, id).keys()
		fresh.call("apply_weapon_preset", id)
		gun.call("apply_weapon_preset", 1 + (id * 7) % (count - 1))
		gun.call("apply_weapon_preset", id)
		assert_eq(_state(gun, keys), _state(fresh, keys), "%s after another weapon" % _names(lasers)[id])


func test_restore_settings_takes_the_old_weapon_back(lasers: bool = use_parameters([false, true])) -> void:
	var gun := _gun(lasers)
	var payload := "laser_data" if lasers else "spawn_data"
	var own: Resource = LaserData2D.new() if lasers else H.make_volley_data(3)
	gun.set(payload, own)
	gun.set("shoot_interval_sec", 0.77)
	gun.set("helper_bullets_amount", 7)
	var keys := _settings(lasers, 1).keys()
	var before := _state(gun, keys)
	for id in range(1, _names(lasers).size()):
		assert_true(gun.call("apply_weapon_preset", id), "%s fits" % _names(lasers)[id])
	assert_true(gun.has_applied_settings(), "changed")
	gun.restore_settings()
	assert_same(gun.get(payload), own, "the spawner's own data is back")
	assert_eq(_state(gun, keys), before, "and everything else")


func test_what_the_game_wired_up_stays_bullets() -> void:
	var gun := _gun(false) as BulletSpawner2D
	var own: BulletVolleyData2D = H.make_volley_data(1)
	var damage := Resource.new()
	own.collision_layer = 32
	own.collision_mask = 5
	own.monitorable = true
	own.shared_bullets_custom_data = damage
	own.z_index = 9
	own.y_sort_offset = 12.0
	own.ignore_despawn_bounds = true
	gun.spawn_data = own
	gun.homing_node_group = &"mine"
	for id in range(1, _names(false).size()):
		gun.apply_weapon_preset(id as BulletSpawner2D.Weapon)
		var wired: Array[BulletVolleyData2D] = [gun.spawn_data]
		if gun.split_enabled:
			wired.append(gun.split_data.stages[0].child_data)
		for bullets in wired:
			assert_ne(bullets, own, "a weapon has its own bullets")
			assert_eq([bullets.collision_layer, bullets.collision_mask, bullets.monitorable, bullets.shared_bullets_custom_data, bullets.z_index, bullets.y_sort_offset, bullets.ignore_despawn_bounds], [32, 5, true, damage, 9, 12.0, true], "%s hits what the gun hit" % _names(false)[id])
		assert_eq(gun.homing_node_group, &"mine", "and chases whom it chased")
	assert_eq(own.collision_mask, 5, "the game's own data is untouched")
	assert_null(own.look, "and wears no look")


func test_what_the_game_wired_up_stays_lasers() -> void:
	var gun := _gun(true) as LaserSpawner2D
	var own := LaserData2D.new()
	var damage := Resource.new()
	own.collision_mask = 5
	own.wall_mask = 64
	own.collide_with_bodies = false
	own.custom_data = damage
	own.z_index = 9
	own.y_sort_offset = 12.0
	own.ignore_despawn_bounds = true
	gun.laser_data = own
	for id in range(1, _names(true).size()):
		gun.apply_weapon_preset(id as LaserSpawner2D.Weapon)
		var laser := gun.laser_data
		assert_ne(laser, own, "a weapon has its own laser")
		assert_eq([laser.collision_mask, laser.wall_mask, laser.collide_with_bodies, laser.custom_data, laser.z_index, laser.y_sort_offset, laser.ignore_despawn_bounds], [5, 64, false, damage, 9, 12.0, true], "%s hits what the gun hit" % _names(true)[id])


func test_under_a_turret_a_seeking_weapon_takes_its_target() -> void:
	var turret := BulletTurret2D.new()
	turret.target_group = TARGETS
	add(turret)
	var gun := BulletSpawner2D.new()
	gun.shooting_enabled = false
	turret.add_child(gun)
	gun.apply_weapon_preset(BulletSpawner2D.WEAPON_MACHINE_GUN)
	assert_eq(gun.homing_target_source, BulletSpawner2D.HOMING_SOURCE_NODE_GROUP, "a straight shot needs none")
	gun.apply_weapon_preset(BulletSpawner2D.WEAPON_HOMING_MISSILES)
	assert_eq(gun.homing_target_source, BulletSpawner2D.HOMING_SOURCE_TURRET, "missiles chase the turret's target")
	gun.homing_target_source = BulletSpawner2D.HOMING_SOURCE_NODE_GROUP
	gun.homing_node_group = &"mine"
	gun.apply_weapon_preset(BulletSpawner2D.WEAPON_MAGIC_MISSILES)
	assert_eq(gun.homing_target_source, BulletSpawner2D.HOMING_SOURCE_NODE_GROUP, "a chosen group stays")
	var coil := LaserSpawner2D.new()
	coil.shooting_enabled = false
	turret.add_child(coil)
	coil.apply_weapon_preset(LaserSpawner2D.WEAPON_TESLA_COIL)
	assert_eq(coil.laser_target_source, LaserSpawner2D.LASER_TARGET_TURRET, "lightning strikes the turret's target")
	coil.apply_weapon_preset(LaserSpawner2D.WEAPON_LASER_BEAM)
	assert_eq(coil.laser_target_source, LaserSpawner2D.LASER_TARGET_NONE, "a beam goes where the turret looks")


func test_a_held_beam_never_goes_out_and_never_doubles() -> void:
	for id in [LaserSpawner2D.WEAPON_LASER_BEAM, LaserSpawner2D.WEAPON_FLAME_JET, LaserSpawner2D.WEAPON_WATER_JET]:
		var gun := _gun(true) as LaserSpawner2D
		gun.apply_weapon_preset(id as LaserSpawner2D.Weapon)
		gun.shooting_enabled = true
		await idle(6)
		var seen := {}
		for frame in 120:
			await idle(1)
			var burning := 0
			for laser: LaserVolley2D in gun.get_live_lasers():
				burning += int(laser.get_phase() == LaserVolley2D.PHASE_ACTIVE)
			seen[burning] = int(seen.get(burning, 0)) + 1
		assert_eq(seen.keys(), [1], "%s: one beam in every frame (%s)" % [_names(true)[id], seen])
		gun.queue_free()
		await idle(2)


func test_two_guns_never_share_what_they_fire() -> void:
	var a := _gun(false) as BulletSpawner2D
	var b := _gun(false) as BulletSpawner2D
	a.apply_weapon_preset(BulletSpawner2D.WEAPON_FIREBALL)
	b.apply_weapon_preset(BulletSpawner2D.WEAPON_FIREBALL)
	assert_not_same(a.spawn_data, b.spawn_data, "own bullets")
	assert_not_same(a.spawn_data.look, b.spawn_data.look, "own look")
	assert_not_same(a.split_data, b.split_data, "own pieces")
	a.spawn_data.texture_size = Vector2(99, 99)
	assert_ne(b.spawn_data.texture_size, Vector2(99, 99), "an upgrade of one gun is its own")


func test_unknown_weapons_change_nothing() -> void:
	var gun := _gun(false) as BulletSpawner2D
	gun.apply_weapon_preset(BulletSpawner2D.WEAPON_BOW)
	var bow := gun.spawn_data
	var last := _names(false).size() - 1
	for id in [0, -1, last + 1, 1 << 30]:
		assert_false(gun.apply_weapon_preset(id as BulletSpawner2D.Weapon), "%d is no weapon" % id)
		assert_eq(BulletSpawner2D.get_weapon_preset_settings(id as BulletSpawner2D.Weapon), {}, "%d has no settings" % id)
		expect_error_sequence(["BulletSpawner2D: weapon must be between 1 and %d, keeping the old value." % last, "BulletSpawner2D: weapon must be between 1 and %d." % last])
	assert_same(gun.spawn_data, bow, "still the bow")


func test_the_menu_is_never_saved_and_always_offers_a_choice() -> void:
	var gun := _gun(false) as BulletSpawner2D
	gun.weapon_preset = BulletSpawner2D.WEAPON_SHOTGUN
	assert_eq(gun.weapon_preset, BulletSpawner2D.WEAPON_NONE, "a menu")
	assert_eq(gun.helper_bullets_amount, 8, "that works")
	gun.weapon_preset = BulletSpawner2D.WEAPON_NONE
	assert_eq(gun.helper_bullets_amount, 8, "nothing to choose, nothing changes")
	for p in gun.get_property_list():
		if p.name == "weapon_preset":
			assert_eq(p.usage & PROPERTY_USAGE_STORAGE, 0, "never in a scene")


func test_a_weapon_survives_a_saved_scene(lasers: bool = use_parameters([false, true])) -> void:
	for id in range(1, _names(lasers).size()):
		var gun: PatternSpawner2D = LaserSpawner2D.new() if lasers else BulletSpawner2D.new()
		gun.set("shooting_enabled", false)
		gun.call("apply_weapon_preset", id)
		var scene := PackedScene.new()
		assert_eq(scene.pack(gun), OK, "packed")
		var path := "user://weapon_%s_%d.tscn" % [lasers, id]
		assert_eq(ResourceSaver.save(scene, path), OK, "saved")
		var loaded := ResourceLoader.load(path, "", ResourceLoader.CACHE_MODE_IGNORE_DEEP) as PackedScene
		var again: PatternSpawner2D = loaded.instantiate()
		var keys := _settings(lasers, id).keys()
		assert_eq(_state(again, keys), _state(gun, keys), "%s is what was saved" % _names(lasers)[id])
		gun.free()
		again.free()
		DirAccess.remove_absolute(ProjectSettings.globalize_path(path))


## Every picture a weapon shows: the looks of its bullets and their pieces, its
## beam, its arc, its bursts.
func _colors_of(settings: Dictionary) -> Array[Color]:
	var out: Array[Color] = []
	var volleys: Array = [settings.get("spawn_data")]
	if settings.get("split_data") != null:
		volleys.append(settings.split_data.stages[0].child_data)
	for data: BulletVolleyData2D in volleys:
		if data != null:
			assert_true(data.look.recolor, "its layers take the color")
			assert_null(data.look.gradient)
			out.append(data.look.color)
	var laser: LaserData2D = settings.get("laser_data")
	if laser != null:
		if laser.body_look != null:
			out.append(laser.body_look.color)
		if laser.lightning != null:
			out.append(laser.lightning.color)
		for effect: LaserEffectData2D in laser.effects:
			out.append(effect.burst_color)
	return out


func test_a_color_paints_all_of_a_weapon(lasers: bool = use_parameters([false, true])) -> void:
	var sp: Node2D = LaserSpawner2D.new() if lasers else BulletSpawner2D.new()
	sp.shooting_enabled = false
	add(sp)
	for weapon in range(1, _names(lasers).size()):
		assert_true(sp.apply_weapon_preset(weapon, Color.CYAN), _names(lasers)[weapon])
		var now := {"spawn_data": null if lasers else sp.spawn_data, "split_data": null if lasers else sp.split_data, "laser_data": sp.laser_data if lasers else null}
		var colors := _colors_of(now)
		assert_gt(colors.size(), 0, "%s shows something" % _names(lasers)[weapon])
		for color in colors:
			assert_eq(Color(color, 1.0), Color.CYAN, "%s: %s" % [_names(lasers)[weapon], colors])
	assert_false(sp.apply_weapon_preset(1, Color(NAN, 0, 0)), "no color")
	expect_error_sequence(["%s: color must be finite, keeping the old value." % sp.get_class()])


## A gun that goes through the weapons keeps the targets it was given: the
## straight ones leave them alone, without a word.
func test_a_gun_keeps_its_targets_through_straight_and_aiming_weapons() -> void:
	var target := Node2D.new()
	target.position = Vector2(200, 60)
	target.add_to_group(TARGETS)
	add(target)
	var sp := LaserSpawner2D.new()
	sp.shooting_enabled = false
	sp.laser_target_source = LaserSpawner2D.LASER_TARGET_NODE_GROUP
	sp.laser_target_group = TARGETS
	add(sp)
	for weapon: int in [LaserSpawner2D.WEAPON_LASER_BEAM, LaserSpawner2D.WEAPON_TESLA_COIL, LaserSpawner2D.WEAPON_RAIL_GUN, LaserSpawner2D.WEAPON_PLASMA_SNAKE]:
		sp.apply_weapon_preset(weapon as LaserSpawner2D.Weapon)
		assert_true(sp.shoot_once(), "weapon %d" % weapon)
		await idle(2)
	assert_eq(sp.laser_target_source, LaserSpawner2D.LASER_TARGET_NODE_GROUP, "still the group")
	expect_warning_sequence([])
	sp.laser_data = H.make_laser()
	assert_true(sp.shoot_once(), "data of its own, aimed nowhere")
	expect_warning_sequence(["LaserSpawner2D: laser_target_source is set but laser_data aims along the pattern: set its aim to Track or Lock On to use the targets."])
