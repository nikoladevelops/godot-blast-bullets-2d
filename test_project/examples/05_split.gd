extends "res://examples/common/example.gd"
## Big orbs burst into rings of small ones: the Splitting group of
## Turret/Spawner holds a BulletSplitData2D with two stages. Stage 1 turns a
## big orb into a ring of 8 after 0.9 s; stage 2 splits each of those into a
## fan of 3 when its life ends. Children are ordinary bullets: they hit,
## graze and pool like any other.

var bursts := 0


func _ready() -> void:
	super()
	hud.set_counter("bursts", "Bursts", 0)
	$Turret/Spawner.bullet_split.connect(_on_split)
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _on_split(_at: Vector2, _cause: int, _children: BulletVolley2D, _depth: int) -> void:
	bursts += 1
	hud.set_counter("bursts", "Bursts", bursts)
