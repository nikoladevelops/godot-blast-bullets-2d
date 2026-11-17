"""Writes the two shooters' scenes (examples/games/starfall, void_runner). One-off authoring help."""
from tscn import *

for name, root, title, how, track, extra in (
        ("starfall", "Starfall", "Starfall",
         "Three stages, three bosses. Brush past bullets to graze them for score.\nB is a bomb: every bullet turns into gems. Shift slows you and shows your hitbox.",
         "starfall", {}),
        ("void_runner", "VoidRunner", "Void Runner",
         "Formations sweep in along their paths. Shoot the amber carriers:\nthey drop power-ups that upgrade your guns. A warden waits halfway, a sovereign at the end.",
         "runner", {})):
    s = stage(f"res://examples/games/{name}/{name}.gd", title, player_at=(576, 560), root_name=root, how_to_play=how,
              music=None, save_name=name)
    s.nodes[0][5]["music"] = s.ext("AudioStream", f"res://shared/sound/music/{track}.ogg")
    s.nodes[0][5].update(extra)
    s.node("Enemies", "Node2D")
    finish(s, f"examples/games/{name}/{name}.tscn")
print("wrote the shooters")
