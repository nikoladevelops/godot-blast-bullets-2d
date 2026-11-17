extends RefCounted
## Plays the tower defense for the look check: builds towers, sends waves.

func step(_tree: SceneTree, scene: Node, frame: int) -> void:
	if frame == 30:
		scene.begin()
		scene.gold = 2000
	elif frame == 40:
		for entry: Array in [[0, "gatling"], [1, "missile"], [2, "halo"], [3, "tesla"], [4, "mortar"], [5, "gatling"]]:
			scene.build(entry[0], entry[1])
		scene.upgrade(1)
		scene.upgrade(3)
		scene.start_wave()
	elif frame == 420:
		scene.wave = 4
		scene._wave_running = false
		scene.start_wave()
		scene.select(3)
