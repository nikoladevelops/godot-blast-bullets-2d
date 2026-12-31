extends BlastTest
## The game of QUICKSTART.md, "Your first game": built here node by node with
## exactly its steps and values, then played. examples/00_first_game is the
## same game with pictures. A step that changes there changes here.
## own process: long

const SCENE := "res://examples/00_first_game/00_first_game.tscn"
## What the example adds to the steps: how things look.
const LOOKS: Array[String] = ["sprite_frames", "animation", "sprite_scale", "sprite_offset", "sprite_rotation_degrees", "sprite_turns", "unique_name_in_owner", "script"]


## Adds a node the way the editor does: a name, a parent, the scene as owner.
static func _node(root: Node, parent: Node, node: Node, node_name: String) -> Node:
	node.name = node_name
	parent.add_child(node)
	node.owner = root
	return node


static func _gun(root: Node, parent: Node, weapon: BulletSpawner2D.Weapon) -> void:
	var gun: BulletSpawner2D = _node(root, parent, BulletSpawner2D.new(), "Gun")
	gun.weapon_preset = weapon


static func build() -> Node2D:
	# Step 1
	var root := Node2D.new()
	root.name = "FirstGame"
	# Step 2
	_node(root, root, BulletFactory2D.new(), "BulletFactory2D")
	# Steps 3 to 5
	var player: BulletPlayer2D = _node(root, root, BulletPlayer2D.new(), "Player")
	player.position = Vector2(576, 540)
	player.add_to_group("player", true)
	_gun(root, player, BulletSpawner2D.WEAPON_MACHINE_GUN)
	_node(root, player, BulletHealthBar.new(), "HealthBar")
	# Steps 6 to 9
	var wave1: BulletWave2D = _node(root, root, BulletWave2D.new(), "Wave1")
	for i in 3:
		var grunt: BulletActor2D = _node(root, wave1, BulletActor2D.new(), ["Grunt", "Grunt2", "Grunt3"][i])
		grunt.position = [Vector2(300, 150), Vector2(576, 100), Vector2(850, 150)][i]
		grunt.target_group = "player"
		grunt.facing = BulletActor2D.FACING_TARGET
		_gun(root, grunt, BulletSpawner2D.WEAPON_FIREBALL)
		_node(root, grunt, BulletHealthBar.new(), "HealthBar")
	# Steps 10 to 12
	var wave2: BulletWave2D = _node(root, root, BulletWave2D.new(), "Wave2")
	wave2.spawn_place = BulletWave2D.PLACE_OUTSIDE_THE_SCREEN
	wave2.repeat = 5
	wave2.next_repeat = BulletWave2D.NEXT_BY_TIME
	wave2.repeat_delay_sec = 1.0
	var hunter: BulletActor2D = _node(root, wave2, BulletActor2D.new(), "Grunt")
	hunter.position = Vector2(300, 150)
	hunter.target_group = "player"
	hunter.facing = BulletActor2D.FACING_TARGET
	_gun(root, hunter, BulletSpawner2D.WEAPON_FIREBALL)
	_node(root, hunter, BulletHealthBar.new(), "HealthBar")
	var chase: ActorState2D = _node(root, hunter, ActorState2D.new(), "Chase")
	chase.move = ActorState2D.MOVE_CHASE
	# Steps 13 to 16
	var wave3: BulletWave2D = _node(root, root, BulletWave2D.new(), "Wave3")
	var boss: BulletActor2D = _node(root, wave3, BulletActor2D.new(), "Boss")
	boss.position = Vector2(576, 240)
	boss.target_group = "player"
	boss.facing = BulletActor2D.FACING_TARGET
	boss.max_health = 150
	boss.body_radius = 40
	_node(root, boss, BulletHealthBar.new(), "HealthBar")
	var calm: ActorState2D = _node(root, boss, ActorState2D.new(), "Calm")
	calm.move = ActorState2D.MOVE_WANDER
	_gun(root, calm, BulletSpawner2D.WEAPON_NOVA)
	var rage: ActorState2D = _node(root, boss, ActorState2D.new(), "Rage")
	rage.move = ActorState2D.MOVE_KEEP_DISTANCE
	rage.begins_at_once_below_health = 0.5
	_gun(root, rage, BulletSpawner2D.WEAPON_SHURIKENS)
	return root


func before_each() -> void:
	await super()
	# The game brings its own factory.
	factory.queue_free()
	check_factory_after = false
	await idle(1)


## Plays until `over` or `seconds` have passed: aims at the nearest enemy and
## holds the trigger, steps aside from side to side.
func _play(game: Node2D, seconds: float, over: Callable) -> bool:
	var player: BulletPlayer2D = game.get_node("Player")
	Input.action_press(&"ui_accept")
	for frame in int(seconds * 60.0):
		var best: Node2D = null
		for wave in ["Wave1", "Wave2", "Wave3"]:
			for foe in game.get_node(wave).get_children():
				if foe is BulletActor2D and not foe.is_dead() and (best == null or player.position.distance_to(foe.position) < player.position.distance_to(best.position)):
					best = foe
		if best != null:
			mouse_to(best.global_position)
		var right := (frame / 50) % 2 == 0
		Input.action_press(&"ui_right" if right else &"ui_left")
		Input.action_release(&"ui_left" if right else &"ui_right")
		await idle(1)
		if over.call():
			break
	for action in [&"ui_accept", &"ui_left", &"ui_right"]:
		Input.action_release(action)
	return over.call()


func _games() -> Array:
	return ["steps", "example"]


func test_it_can_be_won(which: String = use_parameters(_games())) -> void:
	var game: Node2D = build() if which == "steps" else load(SCENE).instantiate()
	var player: BulletPlayer2D = game.get_node("Player")
	var log: Array[String] = []
	var states: Array[String] = []
	for wave in ["Wave1", "Wave2", "Wave3"]:
		var node: BulletWave2D = game.get_node(wave)
		node.wave_started.connect(func(n: int) -> void: log.append("%s %d" % [wave, n]))
		node.finished.connect(func() -> void: log.append("%s done" % wave))
	var boss: BulletActor2D = game.get_node("Wave3/Boss")
	boss.state_changed.connect(func(_from: StringName, to: StringName) -> void: states.append(str(to)))
	add_child(game)
	factory = game.get_node("BulletFactory2D")
	for node in game.find_children("*", "", true, false):
		if node.has_method("get_setup_warnings"):
			assert_eq(node.get_setup_warnings(), PackedStringArray(), "%s has nothing to complain about" % node.name)
	player.lives = 99 # a clumsy player who does not give up
	var won := await _play(game, 60.0, func() -> bool: return "Wave3 done" in log)
	assert_true(won, "the boss dies: %s" % [log])
	assert_eq(log, ["Wave1 1", "Wave1 done", "Wave2 1", "Wave2 2", "Wave2 3", "Wave2 4", "Wave2 5", "Wave2 done", "Wave3 1", "Wave3 done"] as Array[String])
	assert_eq(states.slice(0, 2), ["Calm", "Rage"] as Array[String], "a boss with two phases")
	game.free()
	await idle(1)


func test_the_player_can_lose(which: String = use_parameters(_games())) -> void:
	var game: Node2D = build() if which == "steps" else load(SCENE).instantiate()
	var player: BulletPlayer2D = game.get_node("Player")
	var events: Array = []
	player.life_lost.connect(func(left: int) -> void: events.append(left))
	player.game_over.connect(func() -> void: events.append("over"))
	add_child(game)
	for frame in 60 * 60:
		await idle(1)
		if "over" in events:
			break
	assert_eq(events, [2, 1, 0, "over"], "three lives, then it is over")
	game.free() # with the waves that never came
	await idle(1)


func test_the_example_is_the_same_game() -> void:
	var steps: Node2D = build()
	var example: Node2D = load(SCENE).instantiate()
	var problems: Array[String] = []
	for node: Node in [steps] + steps.find_children("*", "", true, false):
		var path := steps.get_path_to(node)
		var twin := example.get_node_or_null(path)
		if twin == null or twin.get_class() != node.get_class():
			problems.append("%s is missing" % path)
			continue
		if twin.get_groups() != node.get_groups():
			problems.append("%s: groups" % path)
		for property in node.get_property_list():
			if not property.usage & PROPERTY_USAGE_STORAGE or property.name in LOOKS:
				continue
			var value: Variant = node.get(property.name)
			var other: Variant = twin.get(property.name)
			if value is Object or other is Object or value is Array:
				continue
			if value != other:
				problems.append("%s.%s: %s, in the example %s" % [path, property.name, value, other])
	assert_eq(problems, [] as Array[String])
	assert_null(example.get_script(), "no script")
	steps.free()
	example.free()
