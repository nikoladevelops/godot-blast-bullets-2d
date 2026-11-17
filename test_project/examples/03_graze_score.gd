extends "res://examples/common/example.gd"
## Near misses score points. The Graze group of Turret/Spawner holds a
## GrazeZone2D with two rings around the node group "player": brushing the
## outer ring is worth 5, the inner one 25. Grazing is math in the bullets'
## tick, not physics: no extra areas, layers or masks.

var score := 0


func _ready() -> void:
	super()
	hud.set_counter("score", "Graze score", 0)
	factory.bullet_grazed.connect(_on_grazed)
	factory.area_entered.connect(func(target: Object, _volley: BulletVolley2D, _index: int) -> void:
		if target == player:
			player.hit())


func _on_grazed(_target: Node2D, volley: BulletVolley2D, bullet_index: int, _zone: GrazeZone2D, ring_index: int) -> void:
	score += 25 if ring_index == 1 else 5
	hud.set_counter("score", "Graze score", score)
	if ring_index == 1: # the close call: a glint where the bullet is
		FX.glint(factory, volley.get_bullet_transform(bullet_index).origin)
