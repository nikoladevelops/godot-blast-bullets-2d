"""A tiny .tscn writer: authoring help for the example and game scenes (the
scenes it wrote are plain .tscn files, edited in the editor afterwards).
tools/showcase/check_scenes.gd verifies every property name it wrote."""
import os

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "test_project"))


class R(str):
    """Raw Godot text (Vector2(...), SubResource(...), &"name")."""


def V2(x, y):
    return R(f"Vector2({x}, {y})")


def C(r, g, b, a=1):
    return R(f"Color({r}, {g}, {b}, {a})")


def SN(s):
    return R(f'&"{s}"')


def NP(s):
    return R(f'NodePath("{s}")')


def val(v):
    if isinstance(v, R):
        return str(v)
    if v is None:
        return "null"
    if isinstance(v, bool):
        return "true" if v else "false"
    if isinstance(v, (int, float)):
        return repr(v)
    if isinstance(v, str):
        return '"' + v.replace("\\", "\\\\").replace('"', '\\"') + '"'
    if isinstance(v, (list, tuple)):
        return "[" + ", ".join(val(x) for x in v) + "]"
    raise TypeError(v)


def arr(type_name, items):
    return R(f"Array[{type_name}]([{', '.join(str(i) for i in items)}])")


class Scene:
    def __init__(self):
        self.exts, self.subs, self.nodes = {}, [], []
        self._n = 0

    def ext(self, type_name, path):
        if path not in self.exts:
            self.exts[path] = (type_name, f"e{len(self.exts) + 1}")
        return R(f'ExtResource("{self.exts[path][1]}")')

    def frames(self, name):
        return self.ext("SpriteFrames", f"res://shared/kit/frames/{name}.tres")

    def tex(self, path):
        return self.ext("Texture2D", f"res://shared/art/{path}.png")

    def fx(self, name):
        return self.ext("EffectLayerData2D", f"res://shared/kit/effects/{name}.tres")

    def snd(self, name, laser=False):
        return self.ext("LaserSoundData2D" if laser else "BulletSoundData2D", f"res://shared/kit/sounds/{name}.tres")

    def sub(self, type_name, **props):
        self._n += 1
        sid = f"{type_name}_{self._n}"
        self.subs.append((type_name, sid, props))
        return R(f'SubResource("{sid}")')

    def node(self, name, type_name=None, parent=".", instance=None, groups=None, **props):
        self.nodes.append((name, type_name, parent, instance, groups, props))
        return name if parent == "." else f"{parent}/{name}"

    def text(self):
        out = ["[gd_scene format=3]", ""]
        for path, (type_name, eid) in self.exts.items():
            out.append(f'[ext_resource type="{type_name}" path="{path}" id="{eid}"]')
        out.append("")
        for type_name, sid, props in self.subs:
            out.append(f'[sub_resource type="{type_name}" id="{sid}"]')
            out += [f"{k} = {val(v)}" for k, v in props.items()]
            out.append("")
        first = True
        for name, type_name, parent, instance, groups, props in self.nodes:
            head = f'[node name="{name}"'
            if type_name:
                head += f' type="{type_name}"'
            if not first:
                head += f' parent="{parent}"'
            if instance is not None:
                head += f" instance={instance}"
            if groups:
                head += " groups=[" + ", ".join(f'"{g}"' for g in groups) + "]"
            out.append(head + "]")
            out += [f"{k} = {val(v)}" for k, v in props.items()]
            out.append("")
            first = False
        return "\n".join(out)

    def write(self, rel):
        path = os.path.join(ROOT, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, "w").write(self.text())


# pattern source ids (PatternSpawner2D.PatternSource)
CHILDREN, SELF, GRID, RING, FAN, SPIRAL, LINE, AIMED, FLOWER, ELLIPSE, RAIN, SCATTER, STAR_POLYGON, MULTISPIRAL, CROSS, STAR, HEART, WAVE, \
    WATERFALL, LATTICE, ROSE, COUNTER_SPIRAL, CORRIDOR, LISSAJOUS, CUSTOM, CIRCLE, RECTANGLE, SQUARE, POLYGON, PATH2D, TRIANGLE, TRAPEZOID, DIAMOND = range(33)
PLAYER_LAYER, ENEMY_LAYER = 2, 4
DOWN = 1.5707964


def stage(script, title, tip="", player_at=(576, 540), player=True, root_name="Example", **root_props):
    """The nodes every example or game starts with: background, glow, camera, factory, player."""
    s = Scene()
    props = dict(script=s.ext("Script", script), title=title)
    if tip:
        props["tip"] = tip
    props.update(root_props)
    s.node(root_name, "Node2D", **props)
    s.node("SpaceBackground", instance=s.ext("PackedScene", "res://shared/background/space_background.tscn"))
    s.node("WorldEnvironment", instance=s.ext("PackedScene", "res://examples/common/world_environment.tscn"))
    s.node("ShakeCamera", instance=s.ext("PackedScene", "res://examples/common/shake_camera.tscn"))
    s.node("BulletFactory2D", "BulletFactory2D")
    if player:
        s.node("Player", instance=s.ext("PackedScene", "res://examples/common/player.tscn"), position=V2(*player_at))
    return s


def finish(s, rel):
    s.node("LiveInspector", instance=s.ext("PackedScene", "res://shared/live_inspector/live_inspector.tscn"))
    s.write(rel)


def bullets(s, sprite, size=40, speed=170.0, life=6.0, radius=6.0, mask=PLAYER_LAYER, accel=0.0, max_speed=None, **extra):
    """A BulletVolleyData2D, inline (every value shows in the inspector)."""
    sp = dict(speed=float(speed), max_speed=float(max_speed if max_speed is not None else speed))
    if accel:
        sp["acceleration"] = float(accel)
    props = dict(sprite_frames=s.frames("bullet_" + sprite), texture_size=V2(size, size), max_life_time=float(life), scale_in_sec=0.15,
                 shared_bullet_speed_data=s.sub("BulletSpeedData2D", **sp), collision_layer=0, collision_mask=mask,
                 collision_shape=s.sub("CircleShape2D", radius=float(radius)))
    props.update(extra)
    return s.sub("BulletVolleyData2D", **props)


def sounds(s, *names):
    return dict(sound_enabled=True, sound_effects=arr("BulletSoundData2D", [s.snd(n) for n in names]))
