extends RefCounted
## Scene abuse a real game does: restart from inside a hit handler, change
## scene in the middle of a boss fight (bullets, lasers, emitters, gems and
## sounds live), pause and leave, come back. Run under shot.gd from Starfall.

const SOVEREIGN := preload("res://examples/games/starfall/bosses/sovereign.tscn")

var _stage := 0
var _hooked: Object


func step(tree: SceneTree, scene: Node, frame: int) -> void:
	var name := String(scene.scene_file_path.get_file())
	if name == "starfall.tscn":
		if not scene.playing and not scene.over:
			scene.begin()
			Input.action_press(&"player_shoot")
			if _stage >= 1: # second and later visits: straight to the laser boss
				scene.level.stop()
				scene.spawn_enemy(SOVEREIGN, Vector2(576, -170), Vector2(576, 150), 0.0)
		if _stage == 0 and _hooked != scene:
			_hooked = scene
			# Restart from INSIDE the plugin's hit signal, the moment the player is hit.
			scene.factory.area_entered.connect(func(target: Object, _v: BulletVolley2D, _i: int) -> void:
				if target == scene.player and _stage == 0:
					_stage = 1
					print("ABUSE reload inside a hit handler at frame ", frame)
					tree.reload_current_scene())
			scene.player.global_position = Vector2(576, 260)
		if _stage == 1 and is_instance_valid(scene.boss) and scene.boss.phase != null and scene.factory.get_active_laser_count() > 0:
			_stage = 2
			scene.bomb() # gems in flight too
			print("ABUSE change scene mid boss fight, lasers ", scene.factory.get_active_laser_count(), " bullets ", scene.factory.get_active_bullet_count())
			tree.change_scene_to_file("res://examples/games/neon_bastion/neon_bastion.tscn")
		if _stage == 4 and is_instance_valid(scene.boss) and scene.boss.phase != null:
			_stage = 5
			scene.pause_menu.set_paused(true)
			print("ABUSE leave while paused")
			scene.pause_menu.leave()
	elif name == "neon_bastion.tscn":
		if not scene.playing and not scene.over:
			scene.begin()
			scene.gold = 5000
			for pad in 10:
				scene.build(pad, ["gatling", "missile", "tesla", "mortar", "halo"][pad % 5])
			scene.start_wave()
			scene.set_meta(&"since", frame)
		elif _stage == 2 and frame - int(scene.get_meta(&"since", frame)) > 240:
			_stage = 3
			for pad in 10: # sell everything while it all fires
				scene.sell(pad)
			print("ABUSE change scene with towers just sold")
			tree.change_scene_to_file("res://examples/games/void_runner/void_runner.tscn")
	elif name == "void_runner.tscn":
		if not scene.playing and not scene.over:
			scene.begin()
			for i in 4:
				scene.power_up()
			scene.set_meta(&"since", frame)
		elif _stage == 3 and frame - int(scene.get_meta(&"since", frame)) > 300:
			_stage = 4
			print("ABUSE reload twice in one frame, then on to starfall")
			tree.reload_current_scene()
			tree.change_scene_to_file("res://examples/games/starfall/starfall.tscn")
	elif name == "main.tscn" and _stage == 5:
		_stage = 6
		print("ABUSE done: back on the launcher at frame ", frame)
		Input.action_release(&"player_shoot")
		tree.create_timer(0.5).timeout.connect(tree.quit)
