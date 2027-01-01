extends SceneTree
# The same fight at every refresh rate? Run with --fixed-fps <rate>.
# args: <out.json> <ticks per second> <time scale> <ticks to run> <interpolation 0/1> scenes...
# Per physics tick: how many bullets and beams, and the sum of their places.
var factories := {}
var volleys := {}
var rows := []
var on := false
var tick := 0
var pictures := 0
func _initialize():
	node_added.connect(func(n):
		if n is BulletFactory2D: factories[n.get_instance_id()] = n
		if n is BulletVolley2D: volleys[n.get_instance_id()] = n)
	node_removed.connect(func(n):
		factories.erase(n.get_instance_id())
		volleys.erase(n.get_instance_id()))
	physics_frame.connect(sample)
	go.call_deferred()
func sample():
	if not on: return
	tick += 1
	var count := 0
	var sum := Vector2()
	for f in factories.values():
		count += f.get_active_bullet_count()
		count += 100000 * f.get_active_laser_count()
	for v in volleys.values():
		for i in v.get_active_bullet_indexes(): sum += v.get_bullet_transform(i).origin
	rows.append([count, snappedf(sum.x, 0.1), snappedf(sum.y, 0.1)])
func go():
	var a := OS.get_cmdline_user_args()
	Engine.physics_ticks_per_second = int(a[1])
	Engine.max_physics_steps_per_frame = 32
	var out := {}
	for path in a.slice(5):
		seed(1)
		rows = []; tick = 0; pictures = 0
		physics_interpolation = a[4] == "1"
		Engine.time_scale = float(a[2])
		change_scene_to_file(path)
		await scene_changed
		if a[4] == "0":
			physics_interpolation = false
		if current_scene.has_method(&"begin"): current_scene.begin() # a game waits on its title card
		if current_scene.has_method(&"build"): # the tower defense: without towers nothing flies
			current_scene.gold = 2000
			for pad in 5: current_scene.build(pad, ["gatling", "missile", "halo", "tesla", "mortar"][pad])
			current_scene.start_wave()
		on = true
		var t0 := Time.get_ticks_usec()
		var late := 0
		while tick < int(a[3]):
			pictures += 1
			if pictures > 20: for f in factories.values(): late += int(f.is_physics_interpolation_active() != (a[4] == "1"))
			await process_frame
		on = false
		if late > 0: print("WRONG INTERPOLATION ", path, " ", late)
		out[path.get_file()] = {"rows": rows, "pictures": pictures, "usec": Time.get_ticks_usec() - t0}
		paused = false
		unload_current_scene()
		for i in 3: await process_frame
	FileAccess.open(a[0], FileAccess.WRITE).store_string(JSON.stringify(out))
	print("FINISHED")
	quit()
