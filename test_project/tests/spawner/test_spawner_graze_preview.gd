extends BlastTest
## Graze ring preview (runtime path: graze_preview_during_runtime; the
## editor path runs the same refresh): every ring of every enabled zone is
## drawn around every resolved target (the runtime's own filter, the spawner
## excluded) in the zone's color with outer rings fainter; it is the only
## runtime ring preview (zones carry no switch, the factory never draws
## rings nor wakes its _process for graze); targets moving
## redraw the rings without a pattern rebuild and a still scene never
## redraws; freed targets drop out; zone edits redraw at once; the toggles
## hide the layer; the layer is top-level, internal, owner-less and tagged,
## so it is never saved, never a pattern marker, never a homing candidate;
## a stray layer is dropped at _ready unless the runtime preview is on; a
## reparented spawner keeps a working preview.



func _preview_spawner(zones: Array) -> BulletSpawner2D:
	var sp := make_spawner(H.make_volley_data(1, 0.0, 60.0), BulletSpawner2D.PATTERN_FROM_SELF, 1)
	sp.graze_zones = zones
	sp.graze_enabled = true
	sp.graze_node_group = &"graze_targets"
	sp.graze_preview_during_runtime = true
	return sp


func _circles(sp: BulletSpawner2D) -> Array:
	var out: Array = []
	for c in sp.debug_get_graze_preview_circles():
		out.append([c["center"], c["radius"], c["zone_index"], c["ring_index"]])
	return out


func test_every_ring_of_every_zone_around_every_target() -> void:
	make_graze_target(Vector2(100, 0))
	make_graze_target(Vector2(200, 0))
	var a := H.make_graze_zone([10.0, 30.0])
	a.preview_color = Color(1, 0, 0, 1)
	var b := H.make_graze_zone([5.0])
	var off := H.make_graze_zone([50.0])
	off.enabled = false
	var sp := _preview_spawner([a, null, b, off])
	await idle(2)
	assert_eq(_circles(sp), [
		[Vector2(100, 0), 10.0, 0, 0], [Vector2(200, 0), 10.0, 0, 0],
		[Vector2(100, 0), 30.0, 0, 1], [Vector2(200, 0), 30.0, 0, 1],
		[Vector2(100, 0), 5.0, 2, 0], [Vector2(200, 0), 5.0, 2, 0],
	], "zone by zone, ring by ring, target by target (every zone rings the same targets); disabled zones and empty slots draw nothing")
	var colors: Array = []
	for c in sp.debug_get_graze_preview_circles():
		colors.append(c["color"])
	assert_true((colors[0] as Color).is_equal_approx(Color(1, 0, 0, 1)), "the innermost ring in the zone's color")
	assert_true((colors[2] as Color).is_equal_approx(Color(1, 0, 0, 0.7)), "each larger ring fainter")
	var stats: Dictionary = sp.debug_get_graze_preview_stats()
	assert_true(stats["active"] and stats["visible"], "active and visible")
	assert_eq(stats["circles"], 6, "six circles")


func test_the_spawner_preview_is_the_only_runtime_preview() -> void:
	make_graze_target(Vector2(100, 0))
	var z := H.make_graze_zone([30.0])
	var sp := _preview_spawner([z])
	assert_true(sp.shoot_once(), "fires: a volley armed with the zone is in flight")
	await idle(3)
	assert_eq(_circles(sp), [[Vector2(100, 0), 30.0, 0, 0]], "the spawner draws its zone")
	assert_false("preview_during_runtime" in z, "a zone carries no runtime preview switch")
	assert_false(factory.has_method("debug_get_graze_runtime_preview"), "no factory-drawn ring preview")
	assert_null(factory.get_node_or_null("~BlastBulletsGrazeRuntimePreview"), "the factory never builds a ring layer")
	assert_false(factory.is_processing(), "graze never wakes the factory's _process (interpolation is off here)")


func test_preview_targets_are_the_runtime_targets() -> void:
	var a := make_graze_target(Vector2(100, 0))
	var b := make_graze_target(Vector2(200, 0))
	var dying := make_graze_target(Vector2(300, 0))
	dying.queue_free()
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	sp.add_to_group(&"graze_targets") # never its own target
	await idle(2)
	var ids: Array = []
	for c in sp.debug_get_graze_preview_circles():
		ids.append(c["target_id"])
	var runtime: Array = []
	for t in sp.resolve_graze_targets():
		runtime.append((t as Node).get_instance_id())
	assert_eq(ids, [a.get_instance_id(), b.get_instance_id()], "live targets only, the spawner excluded")
	assert_eq(ids, runtime, "exactly what the runtime tests")


func test_moving_targets_redraw_without_a_pattern_rebuild() -> void:
	var t := make_graze_target(Vector2(100, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	sp.show_pattern_preview = true
	sp.show_preview_during_runtime = true
	await idle(3)
	var rebuilds: int = sp.debug_get_preview_stats()["rebuilds"]
	var draws: int = sp.debug_get_graze_preview_stats()["draws"]
	await idle(5)
	assert_eq(sp.debug_get_graze_preview_stats()["draws"], draws, "a still scene never redraws the rings")
	for i in 5:
		t.position = Vector2(100 + 10 * (i + 1), 0)
		await idle(1)
	assert_eq(_circles(sp), [[Vector2(150, 0), 10.0, 0, 0]], "the rings follow the target")
	assert_eq(sp.debug_get_graze_preview_stats()["draws"], draws + 5, "one redraw per move")
	assert_eq(sp.debug_get_preview_stats()["rebuilds"], rebuilds, "the pattern preview never rebuilt")


func test_a_freed_target_drops_its_rings() -> void:
	var a := make_graze_target(Vector2(100, 0))
	make_graze_target(Vector2(200, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	await idle(2)
	assert_eq(_circles(sp).size(), 2, "two targets")
	a.free()
	await idle(2)
	assert_eq(_circles(sp), [[Vector2(200, 0), 10.0, 0, 0]], "only the live target keeps rings")


func test_zone_edits_redraw_at_once() -> void:
	make_graze_target(Vector2(100, 0))
	var z := H.make_graze_zone([10.0])
	var sp := _preview_spawner([z])
	await idle(2)
	z.ring_count = 2
	z.ring_2_radius = 33.0
	assert_eq(_circles(sp), [[Vector2(100, 0), 10.0, 0, 0], [Vector2(100, 0), 33.0, 0, 1]], "no frame needed: the zone's changed signal redraws")
	var draws: int = sp.debug_get_graze_preview_stats()["draws"]
	sp.graze_preview_line_width = 4.0
	await idle(1)
	assert_eq(int(sp.debug_get_graze_preview_stats()["draws"]), draws + 1, "a new line width redraws once")


func test_toggles_hide_the_layer() -> void:
	make_graze_target(Vector2(100, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	await idle(2)
	assert_eq(_circles(sp).size(), 1, "shown")
	for toggle in ["graze_show_preview", "graze_preview_during_runtime", "graze_enabled"]:
		sp.set(toggle, false)
		assert_eq(_circles(sp), [], toggle + " off hides the rings")
		assert_false(sp.debug_get_graze_preview_stats()["visible"], toggle + " off hides the layer")
		sp.set(toggle, true)
		await idle(1)
		assert_eq(_circles(sp).size(), 1, toggle + " on shows them again")


## The rings are a RenderingServer canvas item on the spawner's canvas, not
## a node: nothing in the tree (no tree signal, no script free(), never
## saved), drawn in canvas coordinates whatever the spawner's pose.
func test_the_rings_are_a_canvas_item_not_a_node() -> void:
	make_graze_target(Vector2(100, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	sp.position = Vector2(500, 400)
	sp.rotation = 1.0
	var added: Array = []
	var on_added := func(n: Node) -> void: added.append(n)
	get_tree().node_added.connect(on_added)
	await idle(2)
	get_tree().node_added.disconnect(on_added)
	assert_true(sp.debug_get_graze_preview_stats()["visible"], "the rings show")
	assert_eq(sp.get_child_count(true), 0, "no child of any kind, internal included")
	assert_eq(added, [], "no node entered the tree for them")
	assert_eq(_circles(sp)[0][0], Vector2(100, 0), "centered on the target's global position (canvas coordinates)")
	var ps := PackedScene.new()
	assert_eq(ps.pack(sp), OK, "packs")
	var copy := ps.instantiate()
	assert_eq(copy.get_child_count(true), 0, "a packed spawner carries no preview")
	copy.free()


func test_the_layer_is_never_a_pattern_marker_nor_a_homing_target() -> void:
	make_graze_target(Vector2(100, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	for p in [Vector2(10, 0), Vector2(20, 0)]:
		var m := Node2D.new()
		m.position = p
		sp.add_child(m)
	sp.pattern_source = BulletSpawner2D.PATTERN_FROM_CHILDREN
	await idle(2)
	assert_true(sp.debug_get_graze_preview_stats()["visible"], "the rings show")
	assert_eq(sp.collect_spawn_transforms().size(), 2, "two markers, the layer is not one")
	sp.homing_target_source = BulletSpawner2D.HOMING_SOURCE_NODE_NAME
	sp.homing_node_name = "GrazePreview"
	assert_eq(sp.resolve_homing_targets(true), [], "a name scan never picks the layer")


func test_a_reparented_spawner_keeps_a_working_preview() -> void:
	var t := make_graze_target(Vector2(100, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	await idle(2)
	var holder := Node2D.new()
	add(holder)
	sp.reparent(holder)
	t.position = Vector2(120, 0)
	await idle(2)
	assert_eq(_circles(sp), [[Vector2(120, 0), 10.0, 0, 0]], "still drawing, still following")


## The rings live on the canvas, not under the spawner: what a child would
## inherit is copied over. A hidden spawner shows no rings (a new canvas
## item starts visible: it once showed them), and showing it brings them.
func test_a_hidden_spawner_shows_no_rings() -> void:
	make_graze_target(Vector2(100, 0))
	var sp := _preview_spawner([H.make_graze_zone([10.0])])
	sp.visible = false
	await idle(2)
	assert_false(sp.debug_get_graze_preview_stats()["visible"], "hidden spawner: no rings")
	sp.visible = true
	await idle(2)
	assert_true(sp.debug_get_graze_preview_stats()["visible"], "shown again: the rings show")


## A ring whose points leave float32 (a finite far target plus a finite huge
## radius) is never handed to the canvas: non-finite points crash the editor's
## rendering server (the pattern preview drops them for that reason) and the
## engine warned every frame. The ring is still listed; it draws nothing.
func test_a_ring_whose_points_overflow_draws_nothing() -> void:
	var far := make_graze_target(Vector2(3.0e38, 0.0))
	var zone := H.make_graze_zone([40.0])
	var sp := _preview_spawner([zone])
	await idle(2)
	assert_eq(sp.debug_get_graze_preview_stats()["rings_drawn"], 1, "a far target with a normal radius draws")
	zone.ring_1_radius = 3.0e38 # finite, accepted: the points overflow
	await idle(2)
	assert_eq(sp.debug_get_graze_preview_stats()["circles"], 1, "the ring is listed")
	assert_eq(sp.debug_get_graze_preview_stats()["rings_drawn"], 0, "but never drawn")
	far.position = Vector2(100, 0)
	await idle(2)
	assert_eq(sp.debug_get_graze_preview_stats()["rings_drawn"], 1, "drawn again once its points are finite")
