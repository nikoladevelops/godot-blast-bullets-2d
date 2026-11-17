"""Bullet sprites (shared/art/bullets/<shape>_<color>.png), drawn for reading at
a glance in a crowded screen: a white-hot core, a saturated rim in the family
color and a soft glow. Every sprite points right (+x, Godot's forward) and its
hitbox-relevant body fills about half the canvas (the rest is glow).

Shapes: orb, big (128 px), ring, rice, shard, needle, star, bolt, dart.
Also the test lab's two animated comets (128 px): player_bullets/rocket_NN.png and enemy_bullets/plasma_rocket_NN.png.
Colors: palette.NEON ("white" is the tintable family for per-bullet colors).

    python3 test_project/shared/art_src/make_bullets.py   (ART_OUT=<dir> previews elsewhere)
"""
import numpy as np

import kit
from kit import Canvas, cover, smooth
from palette import NEON


def lit(c, d, rim, hot, body_r, glow=1.0, core=0.45):
    """The shared look from a signed distance d (inside negative, body_r = the
    shape's inner radius: how deep its center is)."""
    c.add(rim, 0.55 * glow * np.exp(-np.maximum(d, 0.0) / (body_r * 0.55)) * (d > -1.0))  # outer glow
    c.over(rim, cover(d))  # the rim color fills the shape
    depth = np.clip(-d / body_r, 0.0, 1.0)  # 0 at the edge, 1 in the middle
    c.over(hot, smooth(0.18, 0.55, depth))  # hot inner band
    c.over((1.0, 1.0, 1.0), smooth(core, core + 0.3, depth))  # white core
    c.over(tuple(v * 0.35 for v in rim), cover(np.abs(d) - 0.45) * 0.55)  # a thin darker edge: separates overlapping bullets


def orb(rim, hot, size=64, r=13.0):
    c = Canvas(size)
    lit(c, kit.sd_circle(c.x, c.y, r), rim, hot, r)
    return c.image()


def ring(rim, hot):
    c = Canvas(64)
    d = np.abs(kit.sd_circle(c.x, c.y, 12.0)) - 3.6
    c.add(rim, 0.5 * np.exp(-np.maximum(d, 0.0) / 6.0))
    c.over(rim, cover(d))
    c.over(hot, cover(d + 1.5))
    c.over((1, 1, 1), cover(d + 2.6))
    return c.image()


def rice(rim, hot):
    c = Canvas(64)
    lit(c, kit.sd_ellipse(c.x, c.y, 17.0, 8.5), rim, hot, 8.5)
    return c.image()


def shard(rim, hot):
    """A kunai: a long rhombus with its weight behind the tip."""
    c = Canvas(64)
    pts = [(22, 0), (3, 9.5), (-20, 0), (3, -9.5)]
    lit(c, kit.sd_polygon(c.x, c.y, pts) - 0.8, rim, hot, 7.5, core=0.5)
    return c.image()


def needle(rim, hot):
    c = Canvas(64)
    d = kit.sd_segment(c.x, c.y, -17, 0, 17, 0, 1.0) - 3.2 * (1.0 - np.abs(c.x) / 26.0)
    lit(c, d, rim, hot, 3.6, core=0.4)
    return c.image()


def star(rim, hot):
    c = Canvas(64)
    lit(c, kit.sd_star(c.x, c.y, 18.0, 8.5, 5, np.pi / 2) - 1.5, rim, hot, 8.0, core=0.5)
    return c.image()


def bolt(rim, hot):
    """The player's shot: a short comet, bright head on the right, tail fading left."""
    c = Canvas(64)
    w = 5.2 * smooth(-26.0, 14.0, c.x)  # the tail narrows to nothing
    d = kit.sd_segment(c.x, c.y, -22, 0, 15, 0, 0.0) - w
    fade = smooth(-24.0, 6.0, c.x)
    c.add(rim, 0.6 * np.exp(-np.maximum(d, 0.0) / 4.5) * fade)
    c.over(rim, cover(d) * fade)
    c.over(hot, cover(d + 1.6) * fade)
    c.over((1, 1, 1), cover(d + 3.0) * smooth(-12.0, 8.0, c.x))
    return c.image()


def dart(rim, hot):
    """An arrowhead (chevron) for aimed fans."""
    c = Canvas(64)
    pts = [(20, 0), (-14, 12), (-6, 0), (-14, -12)]
    lit(c, kit.sd_polygon(c.x, c.y, pts) - 1.0, rim, hot, 5.5, core=0.5)
    return c.image()


def comet(rim, hot, t):
    """One frame (t in 0..1, a seamless loop) of an animated plasma comet: the
    head pulses and the tail flickers. The test lab's animated bullets."""
    c = Canvas(128)
    wob = np.sin(2 * np.pi * t)
    tail = 46.0 + 8.0 * wob
    ripple = 2.2 * np.sin(c.x * 0.22 + 2 * np.pi * t * 2) * smooth(30.0, -40.0, c.x)  # the tail waves, the head does not
    y = c.y - ripple
    w = (11.0 + 1.2 * wob) * smooth(-tail, 26.0, c.x) ** 1.4
    d = np.hypot(np.minimum(c.x + tail, 0.0) + np.maximum(c.x - 30.0, 0.0), y) - w
    fade = smooth(-tail - 4.0, 0.0, c.x)
    c.add(rim, 0.6 * np.exp(-np.maximum(d, 0.0) / 9.0) * fade)
    c.over(rim, cover(d) * fade)
    c.over(hot, cover(d + 3.4) * fade)
    c.over((1, 1, 1), cover(d + 6.2) * smooth(-18.0, 16.0, c.x))
    head = np.hypot(c.x - 28.0, c.y)
    c.add((1, 1, 1), 0.5 * np.exp(-head / (5.0 + 1.5 * wob)))
    return c.image()


SHAPES = {
    "orb": orb, "big": lambda rim, hot: orb(rim, hot, 128, 30.0), "ring": ring, "rice": rice,
    "shard": shard, "needle": needle, "star": star, "bolt": bolt, "dart": dart,
}


def main():
    paths = []
    for shape, draw in SHAPES.items():
        for color, (rim, hot) in NEON.items():
            paths.append(kit.save(draw(rim, hot), "bullets", f"{shape}_{color}.png"))
    # The animated pair of the test lab (the file names are the ones its scenes use).
    for folder, stem, count, color in (("player_bullets", "rocket", 10, "cyan"), ("enemy_bullets", "plasma_rocket", 8, "magenta")):
        for k in range(count):
            paths.append(kit.save(comet(*NEON[color], k / count), folder, f"{stem}_{k + 1:02d}.png"))
    print("drew", len(paths), "bullets")
    return paths


if __name__ == "__main__":
    import os
    out = main()
    if os.environ.get("ART_OUT"):
        kit.preview(out, os.path.join(os.environ["ART_OUT"], "bullets_preview.png"), cols=len(NEON))
