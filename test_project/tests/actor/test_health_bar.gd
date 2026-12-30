extends BlastTest
## BulletHealthBar: whose health it shows, when it draws, upright in place.


func _foe(health := 10.0) -> BulletActor2D:
	var foe := BulletActor2D.new()
	foe.max_health = health
	foe.on_death = BulletHurtbox2D.DEATH_NOTHING
	return foe


func _shown(bar: BulletHealthBar) -> Array:
	var state := bar.debug_get_state()
	return [snappedf(state["health"], 0.001), snappedf(state["trail"], 0.001)]


func test_it_finds_its_hurtbox() -> void:
	var foe := _foe()
	var below := BulletHealthBar.new()
	var deeper := Node2D.new()
	var deep := BulletHealthBar.new()
	deeper.add_child(deep)
	foe.add_child(below)
	foe.add_child(deeper)
	add(foe)
	var body := CharacterBody2D.new()
	var side := BulletHealthBar.new()
	var hurtbox := BulletHurtbox2D.new()
	body.add_child(side)
	body.add_child(hurtbox)
	add(body)
	var by_path := BulletHealthBar.new()
	by_path.hurtbox_path = NodePath("../" + str(body.name))
	add(by_path)
	var nobody := BulletHealthBar.new()
	add(nobody)
	var by_code := BulletHealthBar.new()
	by_code.watch(foe)
	add(by_code)
	assert_eq([below.get_hurtbox(), deep.get_hurtbox(), side.get_hurtbox(), by_path.get_hurtbox(), by_code.get_hurtbox()], [foe, foe, hurtbox, hurtbox, foe])
	assert_eq([below.get_setup_warnings().size(), by_path.get_setup_warnings().size()], [0, 0])
	await idle(1)


func test_a_node_without_a_hurtbox_is_refused() -> void:
	var foe := _foe()
	add(foe)
	var bar := BulletHealthBar.new()
	add(bar)
	bar.watch(foe)
	var other := Node2D.new()
	other.name = "Crate"
	add(other)
	bar.watch(other)
	expect_error("BulletHealthBar.watch: \"Crate\" is no BulletHurtbox2D and has none right below it, nothing changed.")
	bar.watch(5)
	expect_error("BulletHealthBar.watch: node must be a Node or null (a freed object is neither), nothing changed.")
	assert_eq(bar.get_hurtbox(), foe)
	bar.watch(null)
	assert_null(bar.get_hurtbox())
	bar.border_width = -1.0
	expect_error("BulletHealthBar: border_width must be a finite number >= 0, keeping the old value.")


func test_health_and_the_lost_part() -> void:
	var foe := _foe()
	var bar := BulletHealthBar.new()
	bar.trail_sec = 0.2
	foe.add_child(bar)
	add(foe)
	await idle(2)
	assert_eq(_shown(bar), [1.0, 1.0])
	assert_false(bar.debug_get_state()["running"])
	foe.take_damage(4.0)
	assert_eq(_shown(bar), [0.6, 1.0])
	await idle(5)
	assert_eq(_shown(bar), [0.6, 1.0], "it stands for half of the time")
	await idle(4)
	assert_between(_shown(bar)[1], 0.7, 0.95)
	await idle(6)
	assert_eq(_shown(bar), [0.6, 0.6])
	foe.heal(2.0)
	assert_eq(_shown(bar), [0.8, 0.8])
	foe.max_health = 16.0
	assert_eq(_shown(bar), [0.5, 0.8], "a new max_health raises no signal, the bar knows it")
	foe.kill()
	assert_eq(_shown(bar), [0.0, 0.8])
	foe.revive()
	assert_eq(_shown(bar), [1.0, 1.0])


func test_it_draws_only_when_something_changed() -> void:
	var foe := _foe()
	var bar := BulletHealthBar.new()
	bar.trail_sec = 0.1
	foe.add_child(bar)
	add(foe)
	await idle(3)
	var draws: int = bar.debug_get_state()["draws"]
	assert_gt(draws, 0)
	for i in 10:
		foe.position += Vector2(3, 0)
		foe.rotation += 0.2
		await idle(1)
	assert_eq(bar.debug_get_state()["draws"], draws, "moving and turning is a transform, no redraw")
	foe.take_damage(1.0)
	await idle(12)
	var after: int = bar.debug_get_state()["draws"]
	assert_between(after - draws, 2, 9)
	assert_false(bar.debug_get_state()["running"])
	await idle(10)
	assert_eq(bar.debug_get_state()["draws"], after)


func test_hidden_when_full_and_empty_without_anybody() -> void:
	var foe := _foe()
	add_child(foe)
	var bar := BulletHealthBar.new()
	bar.hide_when_full = true
	bar.trail_sec = 0.0
	add(bar)
	await idle(2)
	assert_false(bar.debug_get_state()["drawn"], "nobody yet: no empty bar in the HUD")
	bar.watch(foe)
	await idle(2)
	assert_false(bar.debug_get_state()["drawn"])
	foe.take_damage(1.0)
	await idle(2)
	assert_true(bar.debug_get_state()["drawn"])
	foe.heal(1.0)
	await idle(2)
	assert_false(bar.debug_get_state()["drawn"])
	foe.free()
	await idle(3)
	assert_null(bar.get_hurtbox())
	assert_eq(_shown(bar), [0.0, 0.0])
	assert_true(bar.debug_get_state()["drawn"], "an empty bar")


func test_a_boss_that_comes_later_and_comes_again() -> void:
	var wave := BulletWave2D.new()
	wave.name = "BossWave"
	wave.starts = BulletWave2D.STARTS_BY_START
	wave.repeat = 2
	wave.repeat_delay_sec = 0.1
	var boss := BulletActor2D.new()
	boss.name = "Boss"
	wave.add_child(boss)
	var level := Node2D.new()
	level.add_child(wave)
	var hud := CanvasLayer.new()
	level.add_child(hud)
	var bar := BulletHealthBar.new()
	bar.hurtbox_path = NodePath("../../BossWave/Boss")
	hud.add_child(bar)
	add(level)
	await idle(3)
	assert_null(bar.get_hurtbox())
	assert_true(bar.debug_get_state()["running"], "it looks for the node its path names")
	wave.start()
	await idle(3)
	assert_eq(bar.get_hurtbox(), boss)
	assert_false(bar.debug_get_state()["running"])
	boss.kill()
	await idle(3)
	assert_eq(_shown(bar)[0], 0.0)
	await idle(8)
	assert_not_null(bar.get_hurtbox(), "the copy has the same name")
	assert_eq(_shown(bar), [1.0, 1.0])


func test_upright_and_in_place() -> void:
	var foe := _foe()
	foe.body_radius = 20.0
	var auto := BulletHealthBar.new()
	auto.size = Vector2(48, 6)
	foe.add_child(auto)
	var placed := BulletHealthBar.new()
	placed.position = Vector2(-30, -50)
	placed.size = Vector2(60, 8)
	foe.add_child(placed)
	add(foe)
	for look in [[0.0, Vector2.ONE], [2.0, Vector2.ONE], [PI, Vector2(1, -1)], [0.7, Vector2(2, 2)]]:
		foe.position = Vector2(300, 200)
		foe.rotation = look[0]
		foe.scale = look[1]
		await idle(2)
		var grown: float = absf(look[1].x)
		var at: Transform2D = placed.get_global_transform() * placed.debug_get_state()["place"]
		assert_almost_eq(at * Vector2.ZERO, foe.position + Vector2(-30, -50) * grown, Vector2(0.01, 0.01), str(look))
		assert_almost_eq(at * Vector2(60, 8), foe.position + Vector2(30, -42) * grown, Vector2(0.01, 0.01), str(look))
		at = auto.get_global_transform() * auto.debug_get_state()["place"]
		assert_almost_eq(at * Vector2.ZERO, foe.position + Vector2(-24, -34) * grown, Vector2(0.01, 0.01), "left at (0, 0): centered above the body %s" % str(look))
	var image := Image.create(40, 100, false, Image.FORMAT_RGBA8)
	var frames := SpriteFrames.new()
	frames.add_frame(&"default", ImageTexture.create_from_image(image))
	foe.sprite_frames = frames
	foe.sprite_scale = Vector2(0.8, 0.8)
	foe.scale = Vector2.ONE
	await idle(2)
	assert_almost_eq((auto.get_global_transform() * auto.debug_get_state()["place"] * Vector2.ZERO).y, foe.position.y - 54.0, 0.01, "above its picture")
	placed.stays_upright = false
	assert_eq(placed.debug_get_state()["place"], Transform2D())
	var hud_bar := BulletHealthBar.new()
	hud_bar.watch(foe)
	add(hud_bar)
	assert_eq(hud_bar.debug_get_state()["place"], Transform2D(), "in a HUD it stays where it was put")


## Godot tells a node about a new global transform only once until somebody
## reads it: nothing here reads the bar's.
func test_it_stays_upright_turn_after_turn() -> void:
	var foe := _foe()
	var bar := BulletHealthBar.new()
	bar.position = Vector2(-30, -50)
	foe.add_child(bar)
	add(foe)
	for turn in 5:
		foe.rotation = 0.4 + turn
		await idle(2)
		var at: Transform2D = foe.global_transform * bar.get_transform() * bar.debug_get_state()["place"]
		assert_almost_eq(at.get_rotation(), 0.0, 0.001, "turn %d" % turn)
		assert_almost_eq(at.origin, Vector2(-30, -50), Vector2(0.01, 0.01), "turn %d" % turn)


func test_phase_marks() -> void:
	var boss := _foe()
	for at in [0.0, 0.5, 0.25, 1.0]:
		var state := ActorState2D.new()
		state.begins_at_once_below_health = at
		boss.add_child(state)
	var bar := BulletHealthBar.new()
	boss.add_child(bar)
	add(boss)
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array([0.5, 0.25]))
	bar.phase_marks = false
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array())


func test_whoever_goes_first() -> void:
	for order in 4:
		var foe := _foe()
		add_child(foe)
		var bar := BulletHealthBar.new()
		add_child(bar)
		bar.watch(foe)
		match order:
			0:
				foe.free()
				bar.free()
			1:
				bar.free()
				foe.take_damage(1.0)
				foe.free()
			2:
				foe.damaged.connect(func(_a, _b): bar.queue_free(), CONNECT_ONE_SHOT)
				foe.take_damage(1.0)
				await idle(2)
				foe.take_damage(1.0)
				foe.free()
			3:
				remove_child(foe)
				foe.take_damage(5.0)
				assert_eq(_shown(bar), [0.5, 1.0], "watch() stays with it out of the tree")
				remove_child(bar)
				foe.free()
				bar.free()
	await idle(1)


func test_trail_never_rises_on_heal_or_longer_trail_sec() -> void:
	var foe := _foe(10.0)
	var bar := BulletHealthBar.new()
	bar.trail_sec = 0.2
	foe.add_child(bar)
	add(foe)
	await idle(2)
	foe.take_damage(8.0)
	await idle(9)
	var prev_trail: float = bar.debug_get_state()["trail"]
	assert_between(prev_trail, 0.55, 0.95, "mid-shrink before heal")
	foe.heal(3.0)
	for i in 10:
		await idle(1)
		var cur_trail: float = bar.debug_get_state()["trail"]
		assert_lte(cur_trail, prev_trail + 0.0001, "heal mid-shrink never moves trail upward (tick %d)" % i)
		prev_trail = cur_trail
	assert_eq(_shown(bar), [0.5, 0.5])
	foe.take_damage(4.0)
	await idle(9)
	prev_trail = bar.debug_get_state()["trail"]
	assert_between(prev_trail, 0.2, 0.48, "mid-shrink before lengthening trail_sec")
	bar.trail_sec = 1.0
	for i in 30:
		await idle(1)
		var cur_trail: float = bar.debug_get_state()["trail"]
		assert_lte(cur_trail, prev_trail + 0.0001, "longer trail_sec never moves trail upward (tick %d)" % i)
		prev_trail = cur_trail


func test_reparent_to_empty_node_clears_stale_health() -> void:
	var foe := _foe(10.0)
	var bar := BulletHealthBar.new()
	foe.add_child(bar)
	add(foe)
	var empty := Node2D.new()
	add(empty)
	await idle(2)
	assert_eq(_shown(bar), [1.0, 1.0])
	bar.reparent(empty)
	await idle(2)
	assert_null(bar.get_hurtbox())
	assert_eq(_shown(bar), [0.0, 0.0])
	assert_false(bar.debug_get_state()["running"])


func test_skips_queued_for_deletion_hurtbox() -> void:
	var body := Node2D.new()
	var old_hb := BulletHurtbox2D.new()
	var new_hb := BulletHurtbox2D.new()
	body.add_child(old_hb)
	body.add_child(new_hb)
	add(body)
	old_hb.queue_free()
	var bar := BulletHealthBar.new()
	add(bar)
	bar.watch(body)
	assert_same(bar.get_hurtbox(), new_hb, "watch() skips dying child for live sibling")
	var outer := _foe(10.0)
	var inner := _foe(10.0)
	outer.add_child(inner)
	add(outer)
	inner.queue_free()
	var nested_bar := BulletHealthBar.new()
	inner.add_child(nested_bar)
	assert_same(nested_bar.get_hurtbox(), outer, "auto-find skips dying ancestor for live outer")
	await idle(2)


func test_resetting_same_hurtbox_path_overrides_watch() -> void:
	var root := Node2D.new()
	var a := _foe(10.0)
	a.name = "A"
	var b := _foe(10.0)
	b.name = "B"
	var bar := BulletHealthBar.new()
	bar.hurtbox_path = NodePath("../A")
	root.add_child(a)
	root.add_child(b)
	root.add_child(bar)
	add(root)
	await idle(1)
	assert_same(bar.get_hurtbox(), a)
	bar.watch(b)
	assert_same(bar.get_hurtbox(), b)
	bar.hurtbox_path = NodePath("../A")
	assert_same(bar.get_hurtbox(), a, "setting hurtbox_path again overrides watch() even when path is unchanged")


func test_auto_placed_bar_follows_picture_and_sprite_scale() -> void:
	var foe := _foe()
	foe.position = Vector2(200, 200)
	foe.body_radius = 20.0
	var bar := BulletHealthBar.new()
	bar.size = Vector2(48, 6)
	foe.add_child(bar)
	add(foe)
	await idle(2)
	var bar_top := func() -> float:
		return (bar.get_global_transform() * bar.debug_get_state()["place"] * Vector2.ZERO).y
	assert_almost_eq(bar_top.call(), 200.0 - 34.0, 0.01, "starts above body_radius")
	var frames := SpriteFrames.new()
	frames.add_frame(&"default", ImageTexture.create_from_image(Image.create(40, 100, false, Image.FORMAT_RGBA8)))
	frames.add_animation(&"tall")
	frames.add_frame(&"tall", ImageTexture.create_from_image(Image.create(40, 200, false, Image.FORMAT_RGBA8)))
	foe.sprite_frames = frames
	await idle(2)
	assert_almost_eq(bar_top.call(), 200.0 - 64.0, 0.01, "moves up when sprite_frames is assigned")
	foe.sprite_scale = Vector2(0.8, 0.8)
	await idle(2)
	assert_almost_eq(bar_top.call(), 200.0 - 54.0, 0.01, "follows sprite_scale without node transform change")
	foe.animation = &"tall"
	await idle(2)
	assert_almost_eq(bar_top.call(), 200.0 - 94.0, 0.01, "follows animation change")
	foe.sprite_frames = null
	await idle(2)
	assert_almost_eq(bar_top.call(), 200.0 - 34.0, 0.01, "returns to body_radius when sprite_frames is cleared")


func test_phase_marks_redraw_on_state_threshold_and_list_changes() -> void:
	var boss := _foe()
	var s1 := ActorState2D.new()
	s1.begins_at_once_below_health = 0.5
	boss.add_child(s1)
	var bar := BulletHealthBar.new()
	boss.add_child(bar)
	add(boss)
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array([0.5]))
	s1.begins_at_once_below_health = 0.3
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array([0.3]), "threshold edit redraws marks")
	var s2 := ActorState2D.new()
	s2.begins_at_once_below_health = 0.7
	boss.add_child(s2)
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array([0.3, 0.7]), "added state redraws marks")
	boss.move_child(s2, 0)
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array([0.7, 0.3]), "reordered states redraw marks")
	boss.remove_child(s2)
	s2.free()
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array([0.3]), "removed state redraws marks")
	s1.queue_free()
	await idle(2)
	assert_eq(bar.debug_get_state()["marks"], PackedFloat32Array(), "freed state redraws marks")


func test_watch_null_hides_until_next_target() -> void:
	var a := _foe(10.0)
	var b := _foe(10.0)
	var hud := Control.new()
	var bar := BulletHealthBar.new()
	hud.add_child(bar)
	add(a)
	add(b)
	add(hud)
	await idle(2)
	assert_false(bar.debug_get_state()["drawn"], "hidden before any target")
	bar.watch(a)
	await idle(2)
	assert_same(bar.get_hurtbox(), a)
	assert_true(bar.debug_get_state()["drawn"], "drawn while watching a")
	bar.watch(null)
	await idle(2)
	assert_null(bar.get_hurtbox())
	assert_false(bar.debug_get_state()["drawn"], "watch(null) draws nothing")
	assert_false(bar.debug_get_state()["running"])
	a.take_damage(5.0)
	await idle(2)
	assert_false(bar.debug_get_state()["drawn"], "old target hits do not wake bar")
	bar.watch(b)
	await idle(2)
	assert_same(bar.get_hurtbox(), b)
	assert_true(bar.debug_get_state()["drawn"], "drawn again for next target")
	b.free()
	await idle(2)
	assert_true(bar.debug_get_state()["drawn"], "freed target still leaves empty bar")
	bar.watch(null)
	await idle(2)
	assert_false(bar.debug_get_state()["drawn"], "watch(null) after freed target hides bar")
	bar.watch(a)
	await idle(2)
	assert_true(bar.debug_get_state()["drawn"])
	assert_almost_eq(bar.debug_get_state()["health"], 0.5, 0.001)
