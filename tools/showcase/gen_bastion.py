"""Writes the tower defense's scenes (examples/games/neon_bastion). One-off authoring help."""
from tscn import *

G = "res://examples/games/neon_bastion/"
CREEPS = ENEMY_LAYER


def tower(name, display, about, cost, reach, damage, interval, amount, script="tower.gd", **extra):
    s = Scene()
    heads = arr("Texture2D", [s.tex(f"towers/{name}_{t}") for t in (1, 2, 3)])
    s.node(display, "Node2D", script=s.ext("Script", G + script), display_name=display, about=about, cost=cost, range_px=float(reach),
           damage=R(f"PackedInt32Array({', '.join(map(str, damage))})"), interval=R(f"PackedFloat32Array({', '.join(map(str, interval))})"),
           amount=R(f"PackedInt32Array({', '.join(map(str, amount))})"), heads=heads, **extra)
    s.node("Head", "Sprite2D", scale=V2(0.3, 0.3), texture=s.tex(f"towers/{name}_1"), z_index=2)
    return s


# Gatling: fast aimed bolts.
s = tower("gatling", "Gatling", "Fast aimed fire. Cheap and reliable.", 80, 190, (1, 2, 3), (0.22, 0.16, 0.11), (1, 2, 3))
data = bullets(s, "bolt_cyan", size=44, speed=900.0, life=0.24, radius=6.0, mask=CREEPS, scale_in_sec=0.0, effect_layers=arr("EffectLayerData2D", [s.fx("hit_spark_cyan")]))
s.node("Weapon", "BulletSpawner2D", spawn_data=data, pattern_source=FAN, helper_bullets_amount=1, helper_fan_spread=0.12, helper_fan_direction_angle=0.0,
       spawn_position_offset=V2(22, 0), spawn_position_offset_space=1, shooting_enabled=False, shoot_interval_sec=0.22, **sounds(s, "shot_rapid"))
s.write("examples/games/neon_bastion/towers/gatling.tscn")

# Missile: homing darts that burst into shards on impact (splash damage).
s = tower("missile", "Missile", "Homing missiles that burst into shards: splash damage.", 140, 260, (3, 5, 8), (1.3, 1.1, 0.9), (1, 2, 3))
shard = bullets(s, "shard_amber", size=34, speed=330.0, life=0.22, radius=6.0, mask=CREEPS, scale_in_sec=0.0, fade_out_sec=0.1)
stage1 = s.sub("BulletSplitStage2D", split_on_hit=True, split_on_lifetime_over=True, count=8, direction_mode=1, speed_mode=2, child_data=shard)
split = s.sub("BulletSplitData2D", stages=arr("BulletSplitStage2D", [stage1]))
data = bullets(s, "dart_amber", size=48, speed=240.0, max_speed=620.0, accel=900.0, life=1.6, radius=7.0, mask=CREEPS, scale_in_sec=0.0,
               homing_take_control_of_texture_rotation=True, effect_layers=arr("EffectLayerData2D", [s.fx("explosion_small")]))
s.node("Weapon", "BulletSpawner2D", spawn_data=data, pattern_source=FAN, helper_bullets_amount=1, helper_fan_spread=0.7, helper_fan_direction_angle=0.0,
       shooting_enabled=False, shoot_interval_sec=1.3, homing_enabled=True, homing_mode=1, homing_node_group=SN("creep"), homing_smoothing=9.0,
       homing_take_control_of_texture_rotation=True, homing_max_detection_range=420.0, homing_warn_when_no_target=False, split_enabled=True, split_data=split, **sounds(s, "shot_homing", "explosion"))
s.write("examples/games/neon_bastion/towers/missile.tscn")

# Tesla: a tracking beam that pierces.
s = tower("tesla", "Tesla", "A beam that locks on and pierces through two creeps.", 160, 230, (1, 2, 3), (1.0, 0.85, 0.7), (1, 1, 1), turn_speed_degrees=720.0)
orb, impact = s.frames("laser_orb"), s.frames("laser_impact")
laser = s.sub("LaserData2D", length=230.0, width=10.0, charge_sec=0.0, grow_sec=0.05, active_sec=0.45, fade_sec=0.12, aim=1, turn_rate_degrees=720.0,
              collision_mask=CREEPS, collide_with_bodies=False, collide_with_areas=True, pierce_limit=2, hit_interval_sec=0.12, modulate=C(1.0, 0.75, 2.0),
              body_frames=s.frames("laser_beam"), body_mode=1, body_scroll_speed=500.0,
              muzzle_look=s.sub("LaserSpriteLook2D", frames=orb, scale=V2(0.35, 0.35)),
              pierce_look=s.sub("LaserSpriteLook2D", frames=impact, scale=V2(0.6, 0.6)))
s.node("Weapon", "LaserSpawner2D", laser_data=laser, pattern_source=FAN, helper_bullets_amount=1, helper_fan_direction_angle=0.0,
       spawn_position_offset=V2(20, 0), spawn_position_offset_space=1, shooting_enabled=False, shoot_interval_sec=1.0,
       laser_target_source=1, laser_target_group=SN("creep"), laser_retarget_interval_sec=0.1, sound_enabled=True,
       sound_effects=arr("LaserSoundData2D", [s.snd("laser_fire", True)]))
s.write("examples/games/neon_bastion/towers/tesla.tscn")

# Mortar: a slow shell that bursts into a ring where it lands.
s = tower("mortar", "Mortar", "Slow shells that burst into a ring of needles. Strong against crowds.", 120, 250, (2, 3, 5), (1.6, 1.4, 1.15), (1, 1, 1), turn_speed_degrees=260.0)
needle = bullets(s, "needle_green", size=38, speed=360.0, life=0.3, radius=5.0, mask=CREEPS, scale_in_sec=0.0, fade_out_sec=0.12)
stage1 = s.sub("BulletSplitStage2D", split_on_hit=True, split_on_lifetime_over=True, count=12, direction_mode=1, speed_mode=2, child_data=needle)
split = s.sub("BulletSplitData2D", stages=arr("BulletSplitStage2D", [stage1]))
data = bullets(s, "big_green", size=56, speed=300.0, life=0.7, radius=10.0, mask=CREEPS, effect_layers=arr("EffectLayerData2D", [s.fx("explosion_small")]))
s.node("Weapon", "BulletSpawner2D", spawn_data=data, pattern_source=FAN, helper_bullets_amount=1, helper_fan_direction_angle=0.0,
       spawn_position_offset=V2(22, 0), spawn_position_offset_space=1, shooting_enabled=False, shoot_interval_sec=1.6, split_enabled=True, split_data=split,
       **sounds(s, "shot_spread", "explosion"))
s.write("examples/games/neon_bastion/towers/mortar.tscn")

# Halo: orbs that orbit the tower and never die.
s = tower("swarm", "Halo", "A ring of orbs circling the tower. Everything that walks through it is hit.", 150, 110, (1, 2, 3), (1.0, 1.0, 1.0), (4, 6, 8),
          script="halo.gd", aims=False)
data = bullets(s, "orb_magenta", size=36, speed=260.0, life=1.0, radius=8.0, mask=CREEPS, is_life_time_infinite=True, bullet_max_collision_count=0,
               effect_layers=arr("EffectLayerData2D", [s.fx("hit_spark_magenta")]))
s.node("Weapon", "BulletSpawner2D", spawn_data=data, pattern_source=RING, helper_bullets_amount=4, helper_ring_radius=90.0, shooting_enabled=False,
       shoot_interval_sec=1.0, homing_enabled=True, homing_target_source=3, orbiting_enabled=True, orbiting_radius=92.0, orbiting_direction=1)
s.write("examples/games/neon_bastion/towers/halo.tscn")

# The board.
s = Scene()
s.node("NeonBastion", "Node2D", script=s.ext("Script", G + "neon_bastion.gd"), title="Neon Bastion",
       how_to_play="Creeps follow the road to your core. Click a pad to build a tower,\nclick a tower to upgrade or sell it. Ten waves; the last one brings a titan.",
       music=s.ext("AudioStream", "res://shared/sound/music/bastion.ogg"), save_name="neon_bastion")
s.node("SpaceBackground", instance=s.ext("PackedScene", "res://shared/background/space_background.tscn"))
s.node("WorldEnvironment", instance=s.ext("PackedScene", "res://examples/common/world_environment.tscn"))
s.node("ShakeCamera", instance=s.ext("PackedScene", "res://examples/common/shake_camera.tscn"))
s.node("Floor", "TextureRect", offset_left=-200.0, offset_top=-200.0, offset_right=1500.0, offset_bottom=900.0, texture=s.tex("background/grid"),
       stretch_mode=1, modulate=C(1.5, 1.5, 1.7, 1), mouse_filter=2)
s.node("Board", "Node2D")
pts = [(-60, 180), (300, 180), (300, 390), (620, 390), (620, 170), (900, 170), (900, 490), (1260, 490)]
flat = ", ".join(f"0, 0, 0, 0, {x}, {y}" for x, y in pts)
curve = s.sub("Curve2D", _data=R('{\n"points": PackedVector2Array(%s)\n}' % flat), point_count=len(pts))
s.node("Path", "Path2D", curve=curve)
s.node("Pads", "Node2D")
for i, at in enumerate([(180, 290), (420, 280), (460, 480), (740, 290), (760, 80), (1010, 330), (780, 580), (480, 90), (200, 80), (1040, 590)]):
    s.node(f"Pad{i + 1}", "Marker2D", "Pads", position=V2(*at))
s.node("Towers", "Node2D")
s.node("BulletFactory2D", "BulletFactory2D")
s.node("LiveInspector", instance=s.ext("PackedScene", "res://shared/live_inspector/live_inspector.tscn"))
s.write("examples/games/neon_bastion/neon_bastion.tscn")
print("wrote neon_bastion")
