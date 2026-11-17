"""Writes the stress test scene (test_project/stress). One-off authoring help."""
from tscn import *

s = stage("res://stress/stress_test.gd", "Stress test",
          "How many bullets hold a steady frame rate here? G ramps the load up until it drops. C shows the collision shapes.", root_name="StressTest")
for i, n in enumerate(s.nodes):
    if n[0] == "BulletFactory2D":
        n[5].update(despawn_bounds_enabled=True, despawn_bounds_rect=R("Rect2(-200, -200, 1600, 1100)"), despawn_bounds_preview=False)
s.node("Spawners", "Node2D", position=V2(576, 300))
s.node("Targets", "Node2D")
for i, at in enumerate([(200, 150), (952, 150), (200, 470), (952, 470)]):
    s.node(f"Target{i + 1}", "Area2D", "Targets", position=V2(*at), collision_layer=ENEMY_LAYER, collision_mask=0, groups=["enemy"])
    s.node("Shape", "CollisionShape2D", f"Targets/Target{i + 1}", shape=s.sub("CircleShape2D", radius=30.0))
    s.node("Look", "Sprite2D", f"Targets/Target{i + 1}", scale=V2(0.3, 0.3), texture=s.tex("enemy_turret/turret_base"))
finish(s, "stress/stress_test.tscn")
print("wrote stress_test")
