"""Ground units and items (VectorCraft, 64 units -> 256 px unless noted):

  enemy_turret/turret_base.png, turret_gun.png   the examples' turret (gun points right)
  towers/pad.png, pad_selected.png               a build pad
  towers/<type>_<tier>.png                       tower heads, tiers 1-3, pointing right:
                                                 gatling, missile, tesla, mortar, swarm
  creeps/<type>_NN.png                           4-frame walk loops, pointing right:
                                                 scout, brute, mite, guard; creeps/titan_NN.png (512 px)
  pickups/gem.png, coin.png, power.png, bomb.png, heart.png

    python3 test_project/shared/art_src/make_units.py [groups]   (ART_OUT=<dir> previews elsewhere)
"""
import math
import os
import shutil
import sys
import tempfile

import kit
from palette import HULL, HULL_DARK, HULL_LIGHT, NAVY, NEON
from svgkit import Svg, both, cockpit, hexc, mix, plating, poly, render, sym

C = 32.0


def wave(t, k=1, phase=0.0):
    return math.sin(2 * math.pi * (k * t + phase))


def ngon(n, r, turn=0.0, cx=C, cy=C):
    return poly([(cx + r * math.cos(turn + k * 2 * math.pi / n), cy + r * math.sin(turn + k * 2 * math.pi / n)) for k in range(n)])


def tinted(color):
    return mix(NAVY, color, 0.10), mix(HULL_DARK, color, 0.20), mix(HULL, color, 0.28)


def barrel(s, x, y0, y1, w, tones, color, lamp=True):
    """A gun barrel along the axis (nose up before the turn): from y1 (base) up to y0 (muzzle)."""
    dark, mid, light = tones
    plating(s, poly([(x - w, y0), (x + w, y0), (x + w * 1.15, y1), (x - w * 1.15, y1)]), light=light, mid=mid, dark=dark)
    s.path(poly([(x - w * 1.25, y0), (x + w * 1.25, y0), (x + w * 1.25, y0 + 2.2), (x - w * 1.25, y0 + 2.2)]), fill=hexc(NAVY))
    if lamp:
        s.path(poly([(x - w * 0.8, y0 + 0.7), (x + w * 0.8, y0 + 0.7)], False), stroke=hexc(color), width=0.9)


# ---------------------------------------------------------------- the examples' turret
def turret_base():
    red = NEON["red"][0]
    dark, mid, light = tinted(red)
    s = Svg(64)
    plating(s, ngon(8, 25, math.pi / 8), light=mid, mid=dark, dark=NAVY)
    s.path(ngon(8, 20.5, math.pi / 8), fill=s.lin([(0, light, 1), (1, mid, 1)], 0.2, 0, 0.8, 1), opacity=0.85)
    for k in range(8):
        a = k * math.pi / 4 + math.pi / 8
        s.path(poly([(C + 12 * math.cos(a), C + 12 * math.sin(a)), (C + 20 * math.cos(a), C + 20 * math.sin(a))], False), stroke=hexc(NAVY), width=0.6, opacity=0.8)
        s.lamp(C + 22.3 * math.cos(a), C + 22.3 * math.sin(a), 0.8, red, 0.8)
    s.neon(ngon(8, 25.2, math.pi / 8), red, 0.8, glow=1.8, strength=0.7)
    s.circle(C, C, 12.5, hexc(NAVY))
    return s.text("up")


def turret_gun():
    red, hot = NEON["red"]
    tones = tinted(red)
    s = Svg(64)
    for dx in (-3.6, 3.6):
        barrel(s, C + dx, 6, 30, 2.0, tones, red)
    plating(s, ngon(6, 11.5, 0), light=tones[2], mid=tones[1], dark=tones[0])
    s.circle(C, C, 8.5, hexc(red), 0.5, s.blur(2.5))
    s.circle(C, C, 5.2, s.rad([(0, (1, 1, 1), 1), (0.4, hot, 1), (1, red, 1)]))
    return s.text("right")


# ---------------------------------------------------------------- towers
def pad(selected):
    cyan = NEON["cyan"][0]
    s = Svg(64)
    plating(s, ngon(8, 28, math.pi / 8), light=HULL, mid=HULL_DARK, dark=NAVY)
    s.path(ngon(8, 23.5, math.pi / 8), fill=s.lin([(0, HULL_LIGHT, 1), (1, HULL, 1)], 0.2, 0, 0.8, 1), opacity=0.55)
    for k in range(4):
        a = k * math.pi / 2 + math.pi / 4
        s.path(poly([(C + 15 * math.cos(a), C + 15 * math.sin(a)), (C + 24.5 * math.cos(a), C + 24.5 * math.sin(a))], False), stroke=hexc(NAVY), width=1.6)
    s.circle(C, C, 15.5, hexc(NAVY))
    ring = ngon(48, 15.5)
    if selected:
        s.neon(ngon(8, 28.4, math.pi / 8), NEON["green"][0], 1.1, glow=2.4)
        s.neon(ring, NEON["green"][0], 0.8, glow=1.6)
    else:
        s.path(ngon(8, 28.2, math.pi / 8), stroke=hexc(cyan), width=0.7, opacity=0.55)
        s.path(ring, stroke=hexc(cyan), width=0.6, opacity=0.5)
    return s.text("up")


def pips(s, tier, color):
    """Rank lights at the back of a tower head."""
    for k in range(tier):
        s.lamp(C + (k - (tier - 1) / 2.0) * 4.2, 49.5, 1.0, color)


def tower_gatling(tier):
    cyan, hot = NEON["cyan"]
    tones = tinted(cyan)
    s = Svg(64)
    offsets = {1: (0.0,), 2: (-3.4, 3.4), 3: (-5.6, 0.0, 5.6)}[tier]
    for dx in offsets:
        barrel(s, C + dx, 5 if dx == 0 and tier == 3 else 8, 30, 1.9, tones, cyan)
    plating(s, sym(C, [(0, 22), (8 + tier, 25), (10 + tier, 40), (7, 47), (0, 48)]), light=tones[2], mid=tones[1], dark=tones[0])
    for d in both(C, [(8 + tier, 25.4), (10 + tier, 39.6)]):
        s.neon(d, cyan, 0.8, glow=1.6)
    cockpit(s, C, 34, 3.2, 4.4, cyan)
    pips(s, tier, cyan)
    return s.text("right")


def tower_missile(tier):
    amb, hot = NEON["amber"]
    tones = tinted(amb)
    s = Svg(64)
    for side in (-1, 1):  # launch pods
        plating(s, poly([(C + side * 5, 12), (C + side * (12 + tier), 12), (C + side * (13 + tier), 40), (C + side * 5, 40)]), light=tones[2], mid=tones[1], dark=tones[0])
        for k in range(tier):
            x = C + side * (7.2 + k * 2.6)
            s.circle(x, 13.2, 1.5, hexc(NAVY))
            s.lamp(x, 13.2, 0.8, amb)
        s.neon(poly([(C + side * (13 + tier) , 14), (C + side * (13.8 + tier), 39)], False), amb, 0.8, glow=1.6)
    plating(s, sym(C, [(0, 18), (5.5, 21), (6.5, 44), (0, 48)]), light=mix(tones[2], (1, 1, 1), 0.2), mid=tones[2], dark=tones[0])
    cockpit(s, C, 31, 2.8, 5.0, amb)
    pips(s, tier, amb)
    return s.text("right")


def tower_tesla(tier):
    vio, hot = NEON["violet"]
    tones = tinted(vio)
    s = Svg(64)
    for side in (-1, 1):  # prongs that hold the arc
        plating(s, poly([(C + side * 9, 38), (C + side * 12, 14), (C + side * 8.5, 5), (C + side * 5.2, 8), (C + side * 6.5, 16), (C + side * 4.5, 38)]), light=tones[2], mid=tones[1], dark=tones[0])
        s.neon(poly([(C + side * 8.2, 6.5), (C + side * 11.2, 14.4), (C + side * 8.8, 36)], False), vio, 0.8, glow=1.6)
    plating(s, ngon(6, 11 + tier * 0.6, math.pi / 6, C, 38), light=tones[2], mid=tones[1], dark=tones[0])
    r = 3.0 + tier * 1.1
    s.circle(C, 15, r * 1.7, hexc(vio), 0.55, s.blur(r * 0.55))
    s.circle(C, 15, r, s.rad([(0, (1, 1, 1), 1), (0.45, hot, 1), (1, vio, 1)]))
    for k in range(tier):  # coil rings
        y = 31 + k * 4.5
        s.path(poly([(C - 6.5, y), (C + 6.5, y)], False), stroke=hexc(vio), width=1.1, opacity=0.9)
    s.circle(C, 38, 3.2, s.rad([(0, (1, 1, 1), 1), (1, vio, 1)]))
    pips(s, tier, vio)
    return s.text("right")


def tower_mortar(tier):
    grn, hot = NEON["green"]
    tones = tinted(grn)
    s = Svg(64)
    w = 5.0 + tier * 1.2
    barrel(s, C, 11, 34, w, tones, grn, lamp=False)
    s.ellipse(C, 12.4, w * 0.95, 2.0, hexc(NAVY))
    s.ellipse(C, 12.4, w * 0.6, 1.2, hexc(grn), 0.9)
    for k in range(tier):
        y = 18 + k * 5
        s.path(poly([(C - w * 1.05, y), (C + w * 1.05, y)], False), stroke=hexc(grn), width=1.0, opacity=0.9)
    plating(s, sym(C, [(0, 28), (11, 30), (13, 42), (8, 49), (0, 50)]), light=tones[2], mid=tones[1], dark=tones[0])
    for d in both(C, [(11.2, 30.4), (13.2, 41.6), (8.2, 48.6)]):
        s.neon(d, grn, 0.8, glow=1.6)
    s.lamp(C, 39, 2.2, grn)
    pips(s, tier, grn)
    return s.text("right")


def tower_swarm(tier):
    mag, hot = NEON["magenta"]
    tones = tinted(mag)
    s = Svg(64)
    plating(s, ngon(6, 15.5 + tier, 0, C, 30), light=tones[2], mid=tones[1], dark=tones[0])
    s.neon(ngon(6, 15.8 + tier, 0, C, 30), mag, 0.8, glow=1.8, strength=0.8)
    cells = [(0, 0)] + [(8.2 * math.cos(k * math.pi / 3 + math.pi / 6), 8.2 * math.sin(k * math.pi / 3 + math.pi / 6)) for k in range(6)]
    lit_cells = {1: (0, 2, 5), 2: (0, 1, 2, 4, 5), 3: range(7)}[tier]
    for i, (dx, dy) in enumerate(cells):
        s.path(ngon(6, 3.7, 0, C + dx, 30 + dy), fill=hexc(NAVY))
        if i in lit_cells:
            s.circle(C + dx, 30 + dy, 4.2, hexc(mag), 0.5, s.blur(1.6))
            s.path(ngon(6, 2.6, 0, C + dx, 30 + dy), fill=s.rad([(0, (1, 1, 1), 1), (0.5, hot, 1), (1, mag, 1)]))
    pips(s, tier, mag)
    return s.text("right")


TOWERS = {"gatling": tower_gatling, "missile": tower_missile, "tesla": tower_tesla, "mortar": tower_mortar, "swarm": tower_swarm}


# ---------------------------------------------------------------- creeps (walk right)
def creep_scout(t):
    amb, hot = NEON["amber"]
    tones = tinted(amb)
    s = Svg(64)
    s.flame(C, 46, 7 * (1 + 0.2 * wave(t, 1)), 2.0, amb, lick=0.5 * wave(t, 1, 0.25))
    plating(s, sym(C, [(0, 12), (5, 24), (14, 40), (11, 46), (4, 42), (0, 47)]), light=tones[2], mid=tones[1], dark=tones[0])
    for d in both(C, [(5.2, 24), (14.2, 40)]):
        s.neon(d, amb, 0.8, glow=1.6)
    cockpit(s, C, 27, 2.4, 4.6, amb)
    return s.text("right")


def creep_brute(t):
    red, hot = NEON["red"]
    tones = tinted(red)
    s = Svg(64)
    tread = 1.2 * wave(t, 1)
    for side in (-1, 1):  # tracks
        s.path(poly([(C + side * 14, 12), (C + side * 21, 12), (C + side * 21, 52), (C + side * 14, 52)]), fill=hexc(tones[0]), stroke=hexc(tones[1]), width=1.2)
        for k in range(6):
            y = 15 + k * 6.2 + tread
            s.path(poly([(C + side * 15.4, y), (C + side * 19.8, y)], False), stroke=hexc(tones[2]), width=1.1)
    plating(s, sym(C, [(0, 10), (10, 13), (15, 22), (15, 46), (9, 54), (0, 55)]), light=tones[2], mid=tones[1], dark=tones[0])
    s.path(sym(C, [(0, 17), (7, 19), (10, 25), (10, 43), (6, 48), (0, 49)]), fill=hexc(tones[2]), opacity=0.5)
    for d in both(C, [(10.2, 13.2), (15.2, 22), (15.2, 45.8)]):
        s.neon(d, red, 0.9, glow=1.8)
    s.circle(C, 32, 9.5, hexc(red), 0.45, s.blur(3))
    s.circle(C, 32, 6.0, hexc(NAVY))
    s.circle(C, 32, 4.6, s.rad([(0, (1, 1, 1), 1), (0.4, hot, 1), (1, red, 1)]))
    return s.text("right")


def creep_mite(t):
    grn, hot = NEON["green"]
    tones = tinted(grn)
    s = Svg(64)
    flap = 4.0 * wave(t, 1)
    for side in (-1, 1):  # little wings
        s.path(poly([(C + side * 4, 28), (C + side * (15 + flap), 22 - flap * 0.5), (C + side * (13 + flap), 34), (C + side * 4, 36)]),
               fill=hexc(grn), opacity=0.55, stroke=hexc(grn), width=0.6)
    plating(s, sym(C, [(0, 18), (5, 24), (6.5, 34), (3.5, 44), (0, 46)]), light=tones[2], mid=tones[1], dark=tones[0])
    s.lamp(C, 26, 2.2, grn)
    return s.text("right")


def creep_guard(t):
    cyan, hot = NEON["cyan"]
    tones = tinted(cyan)
    s = Svg(64)
    plating(s, ngon(6, 15, math.pi / 6), light=tones[2], mid=tones[1], dark=tones[0])
    s.circle(C, C, 5.0, s.rad([(0, (1, 1, 1), 1), (0.4, hot, 1), (1, cyan, 1)]))
    # the shield: a turning broken ring
    a0 = t * math.pi / 2  # four arcs: a quarter turn loops
    for k in range(4):
        a, b = a0 + k * math.pi / 2 + 0.25, a0 + (k + 1) * math.pi / 2 - 0.25
        arc = "M{:.3f} {:.3f} A23 23 0 0 1 {:.3f} {:.3f}".format(C + 23 * math.cos(a), C + 23 * math.sin(a), C + 23 * math.cos(b), C + 23 * math.sin(b))
        s.neon(arc, cyan, 1.2, glow=2.0)
    return s.text("right")


def creep_titan(t):
    """The wave boss: a walking fortress (128 units -> 512 px)."""
    mag, hot = NEON["magenta"]
    tones = tinted(mag)
    B = 64.0
    s = Svg(128)
    tread = 2.0 * wave(t, 1)
    for side in (-1, 1):
        s.path(poly([(B + side * 30, 18), (B + side * 46, 18), (B + side * 46, 110), (B + side * 30, 110)]), fill=hexc(tones[0]), stroke=hexc(tones[1]), width=2.0)
        for k in range(9):
            y = 24 + k * 9.6 + tread
            s.path(poly([(B + side * 33, y), (B + side * 43.5, y)], False), stroke=hexc(tones[2]), width=2.0)
    plating(s, sym(B, [(0, 14), (20, 18), (32, 34), (32, 96), (20, 112), (0, 116)]), light=tones[2], mid=tones[1], dark=tones[0])
    s.path(sym(B, [(0, 24), (15, 27), (24, 38), (24, 92), (15, 103), (0, 106)]), fill=hexc(tones[2]), opacity=0.5)
    for d in both(B, [(20.4, 18.4), (32.4, 34), (32.4, 96), (20.4, 111.6)]):
        s.neon(d, mag, 1.4, glow=2.8)
    for side in (-1, 1):
        for y in (44, 62, 80):
            s.lamp(B + side * 18, y, 2.0, NEON["amber"][0], 0.5 + 0.5 * wave(t, 1, y / 60.0))
    s.circle(B, 62, 24, hexc(mag), 0.5, s.blur(7))
    s.circle(B, 62, 14.5, hexc(NAVY))
    s.circle(B, 62, 12, s.rad([(0, (1, 1, 1), 1), (0.35, hot, 1), (0.8, mag, 1), (1, mix(mag, NAVY, 0.6), 1)]))
    s.path(poly([(B - 8, 26), (B, 18), (B + 8, 26)], False), stroke=hexc(mag), width=1.6)
    return s.text("right")


CREEPS = {"scout": creep_scout, "brute": creep_brute, "mite": creep_mite, "guard": creep_guard}


# ---------------------------------------------------------------- pickups
def pickup(shape):
    s = Svg(64)
    if shape == "gem":
        c, hot = NEON["green"]
        s.circle(C, C, 17, hexc(c), 0.45, s.blur(5))
        outline = sym(C, [(0, 12), (12, 24), (0, 52)])
        s.path(outline, fill=hexc(NAVY), stroke=hexc(NAVY), width=2)
        s.path(sym(C, [(0, 12), (12, 24), (0, 52)]), fill=s.lin([(0, hot, 1), (0.5, c, 1), (1, mix(c, NAVY, 0.55), 1)], 0.1, 0, 0.9, 1))
        s.path(poly([(C - 12, 24), (C - 4.5, 24), (C, 12)]), fill="#ffffff", opacity=0.7)
        s.path(poly([(C - 4.5, 24), (C + 4.5, 24), (C, 52)]), fill="#ffffff", opacity=0.22)
        s.path(poly([(C - 12, 24), (C + 12, 24)], False), stroke="#ffffff", width=0.6, opacity=0.7)
    elif shape == "coin":
        c, hot = NEON["amber"]
        s.circle(C, C, 18, hexc(c), 0.45, s.blur(5))
        s.circle(C, C, 14.5, hexc(NAVY))
        s.circle(C, C, 13.2, s.lin([(0, hot, 1), (0.5, c, 1), (1, mix(c, NAVY, 0.45), 1)], 0.2, 0, 0.8, 1))
        s.circle(C, C, 9.6, hexc(mix(c, NAVY, 0.25)))
        s.path(ngon(4, 5.6, 0), fill=hexc(hot))
        s.ellipse(C - 5, C - 7, 4.5, 2.2, "#ffffff", 0.55)
    elif shape in ("power", "bomb"):
        c, hot = NEON["cyan" if shape == "power" else "red"]
        s.circle(C, C, 19, hexc(c), 0.45, s.blur(5))
        box = "M{0} {1} h{2} a5 5 0 0 1 5 5 v{2} a5 5 0 0 1 -5 5 h-{2} a5 5 0 0 1 -5 -5 v-{2} a5 5 0 0 1 5 -5 Z".format(C - 9, C - 14, 18)
        s.path(box, fill=hexc(NAVY), stroke=hexc(NAVY), width=2)
        s.path(box, fill=s.lin([(0, mix(HULL_LIGHT, c, 0.3), 1), (1, mix(HULL_DARK, c, 0.3), 1)], 0.2, 0, 0.8, 1))
        s.neon(box, c, 1.0, glow=2.0)
        if shape == "power":  # an up arrow
            s.path(poly([(C, C - 9), (C + 8, C), (C + 3.2, C), (C + 3.2, C + 9), (C - 3.2, C + 9), (C - 3.2, C), (C - 8, C)]), fill=hexc(hot))
        else:  # a burst
            s.circle(C, C + 1, 6.5, hexc(hot))
            for k in range(8):
                a = k * math.pi / 4
                s.path(poly([(C + 8 * math.cos(a), C + 1 + 8 * math.sin(a)), (C + 10.5 * math.cos(a), C + 1 + 10.5 * math.sin(a))], False), stroke=hexc(hot), width=1.6)
    elif shape == "heart":
        c, hot = NEON["magenta"]
        s.circle(C, C, 18, hexc(c), 0.45, s.blur(5))
        d = "M32 50 C12 36 10 22 18 16 C24 12 30 15 32 21 C34 15 40 12 46 16 C54 22 52 36 32 50 Z"
        s.path(d, fill=hexc(NAVY), stroke=hexc(NAVY), width=2.4)
        s.path(d, fill=s.lin([(0, hot, 1), (0.45, c, 1), (1, mix(c, NAVY, 0.5), 1)], 0.2, 0, 0.8, 1))
        s.ellipse(23, 22.5, 4.2, 2.6, "#ffffff", 0.6)
    return s.text("up")


def main(only=()):
    work = tempfile.mkdtemp(prefix="units_")
    paths = []
    want = lambda g: not only or g in only
    try:
        if want("turret"):
            paths += [render(turret_base(), "enemy_turret", "turret_base", 4, work), render(turret_gun(), "enemy_turret", "turret_gun", 4, work)]
        if want("towers"):
            paths += [render(pad(False), "towers", "pad", 4, work), render(pad(True), "towers", "pad_selected", 4, work)]
            for name, draw in TOWERS.items():
                for tier in (1, 2, 3):
                    paths.append(render(draw(tier), "towers", f"{name}_{tier}", 4, work))
        if want("creeps"):
            for name, draw in CREEPS.items():
                for k in range(4):
                    paths.append(render(draw(k / 4), "creeps", f"{name}_{k + 1:02d}", 4, work))
            for k in range(4):
                paths.append(render(creep_titan(k / 4), "creeps", f"titan_{k + 1:02d}", 4, work))
        if want("pickups"):
            for shape in ("gem", "coin", "power", "bomb", "heart"):
                paths.append(render(pickup(shape), "pickups", shape, 4, work))
    finally:
        shutil.rmtree(work, ignore_errors=True)
    print("drew", len(paths), "unit sprites")
    return paths


if __name__ == "__main__":
    out = main(sys.argv[1:])
    if os.environ.get("ART_OUT"):
        kit.preview(out, os.path.join(os.environ["ART_OUT"], "units_preview.png"), cell=160, cols=8)
