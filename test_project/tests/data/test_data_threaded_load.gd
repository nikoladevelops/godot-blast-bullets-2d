extends BlastTest
## Threaded loading (a loading screen's ResourceLoader.load_threaded_request):
## Godot builds plugin Resources and runs their setters on WORKER threads. A
## setter may only touch the object being loaded: never mutate a shared
## sub-resource (BulletCurvesData2D baked its Curves: parallel loads sharing
## one curve crashed with "CowData was modified during destruction") and
## never bump a process-wide counter without an atomic.

const DIR := "user://blast_threaded_load_test"


func before_each() -> void:
	await super()
	_clean()
	DirAccess.make_dir_recursive_absolute(ProjectSettings.globalize_path(DIR))


func after_each() -> void:
	_clean()
	await super()


func _clean() -> void:
	var d := DirAccess.open(DIR)
	if d == null:
		return
	for f in d.get_files():
		d.remove(f)
	DirAccess.remove_absolute(ProjectSettings.globalize_path(DIR))


## Loads every path on the loader threads at once; returns the loaded objects.
func _load_threaded(paths: Array) -> Array:
	for p in paths:
		assert_eq(ResourceLoader.load_threaded_request(p, "", false, ResourceLoader.CACHE_MODE_REUSE), OK, "queued " + p)
	for guard in 600:
		var busy := false
		for p in paths:
			if ResourceLoader.load_threaded_get_status(p) == ResourceLoader.THREAD_LOAD_IN_PROGRESS:
				busy = true
		if not busy:
			break
		await idle(1)
	var out := []
	for p in paths:
		out.append(ResourceLoader.load_threaded_get(p))
	return out


func test_curve_data_sharing_one_curve_loads_on_threads() -> void:
	var curve := Curve.new()
	curve.bake_resolution = 1000
	for i in 256:
		curve.add_point(Vector2(float(i) / 255.0, sin(float(i) * 0.21)))
	assert_eq(ResourceSaver.save(curve, DIR + "/curve.tres"), OK, "saved the curve")
	var shared: Curve = load(DIR + "/curve.tres")
	for round in 3:
		var paths := []
		for i in 48:
			var data := BulletCurvesData2D.new()
			data.movement_speed_curve = shared
			data.rotation_speed_curve = shared
			data.x_direction_curve = shared
			data.y_direction_curve = shared
			data.gravity_strength_curve = shared
			var p := DIR + "/curves_%d_%d.tres" % [round, i]
			assert_eq(ResourceSaver.save(data, p), OK, "saved " + p)
			paths.append(p)
		var loaded := await _load_threaded(paths) # fresh files: every setter runs on a loader thread
		for data: BulletCurvesData2D in loaded:
			assert_not_null(data, "loaded")
			if data != null:
				assert_eq(data.movement_speed_curve, shared, "every load shares the one curve")
		assert_almost_eq(shared.sample_baked(0.5), sin(127.5 * 0.21), 0.05, "the shared curve samples right")


func test_every_plugin_resource_loads_on_threads_in_parallel() -> void:
	var classes := []
	for c in ClassDB.get_class_list():
		if ClassDB.class_get_api_type(c) == ClassDB.API_EXTENSION and ClassDB.is_parent_class(c, "Resource") and ClassDB.can_instantiate(c):
			classes.append(c)
	assert_gt(classes.size(), 10, "the plugin's resource classes")
	var paths := []
	for c: String in classes:
		for k in 6:
			var r: Resource = ClassDB.instantiate(c)
			var p := DIR + "/%s_%d.tres" % [c, k]
			assert_eq(ResourceSaver.save(r, p), OK, "saved " + p)
			paths.append(p)
	var loaded := await _load_threaded(paths)
	var wrong := []
	for i in paths.size():
		if loaded[i] == null or loaded[i].get_class() != str(paths[i]).get_file().get_slice("_", 0).trim_suffix(".tres"):
			wrong.append(paths[i])
	assert_eq(wrong, [], "every resource loads on the loader threads")
