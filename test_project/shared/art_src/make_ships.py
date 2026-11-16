"""Ships (shared/art/<ship>/...): the player's interceptor and the enemy fleet,
drawn as vectors on a 64-unit canvas and rendered by VectorCraft at 4 px per
unit (256 px). The player points up, enemies point down (a vertical shooter's
facing). Animations are seamless loops of engine flames and lights.

    python3 test_project/shared/art_src/make_ships.py [names]   (ART_OUT=<dir> previews elsewhere)
"""
import math
import os
import shutil
import sys
import tempfile

import kit
from palette import HULL, HULL_DARK, HULL_LIGHT, NAVY, NEON
from svgkit import Svg, both, cockpit, hexc, mix, plating, poly, render, sym

C = 32.0  # the axis


def wave(t, k=1, phase=0.0):
    return math.sin(2 * math.pi * (k * t + phase))


def player_ship(t, moving):
    cyan, hot = NEON["cyan"]
    s = Svg(64)
    burn = (1.0 if moving else 0.55) * (1.0 + 0.12 * wave(t, 2))
    for dx in (5.2,):
        for side in (-1, 1):
            s.flame(C + side * dx, 52.5, 9.5 * burn, 2.3, cyan, lick=0.5 * wave(t, 1, 0.25 * side))
    # wings
    wing = sym(C, [(0, 26), (7, 28), (26, 43), (27, 50), (23, 51), (9, 47), (0, 49)])
    plating(s, wing, light=HULL, mid=HULL_DARK, dark=NAVY)
    # wing plates (lighter inner panel)
    for side in (-1, 1):
        s.path(poly([(C + side * 8, 33), (C + side * 21, 43.5), (C + side * 20.5, 47), (C + side * 8, 44)]),
               fill=hexc(mix(HULL, HULL_LIGHT, 0.35)), opacity=0.9)
    # engine pods
    for side in (-1, 1):
        plating(s, poly([(C + side * 3.2, 40), (C + side * 7.4, 40), (C + side * 7.8, 53), (C + side * 2.8, 53)]), outline=True)
        s.path(poly([(C + side * 3.4, 52), (C + side * 7.2, 52), (C + side * 6.8, 54), (C + side * 3.8, 54)]), fill=hexc(hot))
    # fuselage
    plating(s, sym(C, [(0, 5), (2.2, 10), (4.6, 22), (5.6, 36), (4.2, 50), (0, 53)]), light=mix(HULL_LIGHT, (1, 1, 1), 0.25))
    s.path(poly([(C, 8), (C, 20)], False), stroke="#ffffff", width=0.5, opacity=0.35)
    # panel lines
    for y in (30.5, 41):
        s.path(poly([(C - 4.6, y), (C + 4.6, y)], False), stroke=hexc(NAVY), width=0.45, opacity=0.7)
    cockpit(s, C, 21.5, 2.7, 6.0, cyan)
    # neon leading edges + tips
    for d in both(C, [(6.5, 28.5), (25.6, 43.2)]):
        s.neon(d, cyan, 0.9, glow=1.8)
    for d in both(C, [(26.4, 44.5), (26.6, 49.6)]):
        s.neon(d, cyan, 0.8, glow=1.4)
    blink = 0.5 + 0.5 * wave(t, 1)
    s.lamp(C - 26.4, 50.6, 0.9, NEON["red"][0], 0.4 + 0.6 * blink)
    s.lamp(C + 26.4, 50.6, 0.9, NEON["green"][0], 0.4 + 0.6 * (1 - blink))
    s.lamp(C, 6.4, 0.7, cyan, 0.8)
    return s.text("up")


def fighter(t, moving):
    """The standard enemy: forward-swept wings, a single eye."""
    mag, hot = NEON["magenta"]
    s = Svg(64)
    burn = (1.0 if moving else 0.5) * (1.0 + 0.15 * wave(t, 2))
    s.flame(C, 50, 9 * burn, 2.6, NEON["amber"][0], lick=0.5 * wave(t, 1))
    dark, mid, light = mix(NAVY, mag, 0.10), mix(HULL_DARK, mag, 0.22), mix(HULL, mag, 0.30)
    wing = sym(C, [(0, 30), (8, 30), (24, 12), (27, 14), (25, 34), (14, 46), (0, 44)])
    plating(s, wing, light=mid, mid=dark, dark=NAVY)
    for side in (-1, 1):
        s.path(poly([(C + side * 10, 32), (C + side * 22.5, 18), (C + side * 22, 32), (C + side * 13.5, 41)]), fill=hexc(light), opacity=0.55)
        # cannons at the wing tips (pointing up = forward for this design before the turn)
        plating(s, poly([(C + side * 23.6, 6), (C + side * 26.2, 6), (C + side * 26.6, 20), (C + side * 23.2, 20)]), light=light, mid=mid, dark=dark)
        s.lamp(C + side * 24.9, 6.2, 0.9, NEON["amber"][0], 0.9)
    body = sym(C, [(0, 8), (3.4, 12), (6.2, 26), (7.0, 40), (4.6, 51), (0, 52)])
    plating(s, body, light=mix(light, (1, 1, 1), 0.2), mid=light, dark=dark)
    for d in both(C, [(8.4, 30), (24.2, 12.6)]):
        s.neon(d, mag, 0.9, glow=1.8)
    for d in both(C, [(25.4, 33.6), (14.2, 45.6)]):
        s.neon(d, mag, 0.7, glow=1.4, strength=0.7)
    pulse = 0.75 + 0.25 * wave(t, 1)
    s.circle(C, 27, 6.2, hexc(NAVY))
    s.circle(C, 27, 5.0, s.rad([(0, (1, 1, 1), 1), (0.35, hot, 1), (0.8, mag, 1), (1, mix(mag, NAVY, 0.6), 1)]))
    s.circle(C, 27, 8.5, hexc(mag), 0.45 * pulse, s.blur(3.0))
    s.path(poly([(C - 3.6, 41), (C, 45), (C + 3.6, 41)], False), stroke=hexc(mag), width=0.8)
    return s.text("down")


def drone(t):
    """A small saucer: comes in swarms."""
    amb, hot = NEON["amber"]
    s = Svg(64)
    dark, mid, light = mix(NAVY, amb, 0.08), mix(HULL_DARK, amb, 0.18), mix(HULL, amb, 0.25)
    spin = t * 2 * math.pi / 3  # three-fold symmetric: a third of a turn loops
    for k in range(3):
        a = spin + k * 2 * math.pi / 3
        x, y = C + 17 * math.cos(a), C + 17 * math.sin(a)
        plating(s, poly([(C + 8 * math.cos(a - 0.5), C + 8 * math.sin(a - 0.5)), (x + 3 * math.cos(a - 1.2), y + 3 * math.sin(a - 1.2)),
                         (x + 4.5 * math.cos(a), y + 4.5 * math.sin(a)), (x + 3 * math.cos(a + 1.2), y + 3 * math.sin(a + 1.2)),
                         (C + 8 * math.cos(a + 0.5), C + 8 * math.sin(a + 0.5))]), light=light, mid=mid, dark=dark)
        s.lamp(x + 2.2 * math.cos(a), y + 2.2 * math.sin(a), 1.0, amb, 0.9)
    s.circle(C, C, 12.6, hexc(NAVY))
    s.circle(C, C, 11.6, s.lin([(0, light, 1), (0.5, mid, 1), (1, dark, 1)], 0.2, 0, 0.8, 1))
    ring = "M{:.3f} {:.3f} A8.6 8.6 0 1 1 {:.3f} {:.3f} Z".format(C - 8.6, C, C - 8.6, C + 0.01)
    s.neon(ring, amb, 0.9, glow=1.6)
    pulse = 0.8 + 0.2 * wave(t, 1)
    s.circle(C, C, 7.5, hexc(amb), 0.4 * pulse, s.blur(2.5))
    s.circle(C, C, 4.6, s.rad([(0, (1, 1, 1), 1), (0.4, hot, 1), (1, amb, 1)]))
    return s.text("up")


def bomber(t):
    """Wide and heavy: slow, lots of health, fires spreads."""
    vio, hot = NEON["violet"]
    s = Svg(64)
    dark, mid, light = mix(NAVY, vio, 0.10), mix(HULL_DARK, vio, 0.22), mix(HULL, vio, 0.28)
    for side in (-1, 1):
        s.flame(C + side * 13, 47, 7.5 * (1 + 0.15 * wave(t, 2, 0.2 * side)), 2.4, NEON["magenta"][0], lick=0.4 * wave(t, 1, 0.3 * side))
    hull = sym(C, [(0, 12), (9, 13), (22, 20), (29, 30), (28, 40), (19, 48), (8, 46), (0, 50)])
    plating(s, hull, light=mid, mid=dark, dark=NAVY)
    inner = sym(C, [(0, 15), (8, 16), (19, 22.5), (24, 30), (23, 38), (17, 43.5), (8, 42), (0, 45)])
    s.path(inner, fill=s.lin([(0, light, 1), (1, mid, 1)], 0.2, 0, 0.8, 1), opacity=0.9)
    for side in (-1, 1):
        plating(s, poly([(C + side * 10.5, 40), (C + side * 15.5, 40), (C + side * 16, 49), (C + side * 10, 49)]), light=light, mid=mid, dark=dark)
        # bomb bays
        for k, y in enumerate((24, 31)):
            on = 0.5 + 0.5 * wave(t, 1, 0.25 * k + (0.5 if side > 0 else 0))
            s.lamp(C + side * 17.5, y, 1.5, vio, 0.35 + 0.65 * on)
        s.path(poly([(C + side * 4, 16), (C + side * 9, 44)], False), stroke=hexc(NAVY), width=0.5, opacity=0.7)
    for d in both(C, [(9.2, 13.4), (22.2, 20.4), (28.8, 30.2)]):
        s.neon(d, vio, 0.9, glow=1.8)
    s.path(sym(C, [(0, 20), (4.5, 22), (5.5, 34), (0, 40)]), fill=hexc(NAVY))
    s.path(sym(C, [(0, 22), (3.3, 23.5), (4.1, 33), (0, 37.5)]), fill=s.lin([(0, hot, 1), (0.5, vio, 1), (1, mix(vio, NAVY, 0.6), 1)]))
    s.path(sym(C, [(0, 22), (3.3, 23.5), (4.1, 33), (0, 37.5)]), fill=hexc(vio), opacity=0.5, extra=s.blur(2.2))
    return s.text("down")


def lancer(t):
    """Thin and fast: twin prongs around a charged core (the laser enemy)."""
    red, hot = NEON["red"]
    s = Svg(64)
    dark, mid, light = mix(NAVY, red, 0.10), mix(HULL_DARK, red, 0.22), mix(HULL, red, 0.28)
    s.flame(C, 52, 8 * (1 + 0.15 * wave(t, 2)), 2.0, NEON["amber"][0], lick=0.4 * wave(t, 1))
    for side in (-1, 1):
        prong = [(C + side * 4.5, 30), (C + side * 6.5, 6), (C + side * 9.0, 4), (C + side * 12.5, 26), (C + side * 20, 38),
                 (C + side * 19, 44), (C + side * 9, 44), (C + side * 4.5, 40)]
        plating(s, poly(prong), light=light, mid=mid, dark=dark)
        s.neon(poly([(C + side * 7.0, 6.5), (C + side * 5.6, 28)], False), red, 0.8, glow=1.6)
        s.neon(poly([(C + side * 12.8, 27), (C + side * 19.6, 38.4)], False), red, 0.7, glow=1.4, strength=0.7)
    plating(s, sym(C, [(0, 26), (5.2, 30), (6.2, 44), (3.4, 53), (0, 54)]), light=mix(light, (1, 1, 1), 0.2), mid=light, dark=dark)
    charge = 0.6 + 0.4 * wave(t, 1)
    s.circle(C, 17, 7.0, hexc(red), 0.5 * charge, s.blur(3.0))
    s.circle(C, 17, 2.4 + 0.8 * charge, s.rad([(0, (1, 1, 1), 1), (0.5, hot, 1), (1, red, 1)]))
    cockpit(s, C, 36, 2.6, 4.2, red)
    return s.text("down")



# ---------------------------------------------------------------- bosses (128 units -> 512 px, nose down)
B = 64.0


def _tint(color):
    return mix(NAVY, color, 0.10), mix(HULL_DARK, color, 0.22), mix(HULL, color, 0.30)


def boss_warden(t):
    """Boss 1: a wide crescent with a heavy core and four cannons."""
    mag, hot = NEON["magenta"]
    dark, mid, light = _tint(mag)
    s = Svg(128)
    for side in (-1, 1):
        for dx in (22, 34):
            s.flame(B + side * dx, 92, 13 * (1 + 0.12 * wave(t, 2, 0.1 * dx)), 3.6, NEON["amber"][0], lick=0.4 * wave(t, 1, 0.2 * side))
    crescent = sym(B, [(0, 44), (14, 40), (34, 22), (52, 12), (60, 22), (58, 50), (48, 76), (36, 92), (18, 94), (10, 84), (0, 86)])
    plating(s, crescent, light=mid, mid=dark, dark=NAVY)
    inner = sym(B, [(0, 50), (15, 46), (34, 30), (50, 21), (54, 26), (52, 49), (44, 71), (33, 84), (20, 86), (12, 77), (0, 79)])
    s.path(inner, fill=s.lin([(0, light, 1), (1, mid, 1)], 0.2, 0, 0.8, 1), opacity=0.85)
    for side in (-1, 1):
        for a, b in (((16, 47), (30, 84)), ((34, 31), (44, 70)), ((20, 62), (50, 50))):
            s.path(poly([(B + side * a[0], a[1]), (B + side * b[0], b[1])], False), stroke=hexc(NAVY), width=0.8, opacity=0.7)
        for dx, y0 in ((51, 8), (40, 16)):  # cannons
            plating(s, poly([(B + side * (dx - 2.6), y0), (B + side * (dx + 2.6), y0), (B + side * (dx + 3.2), y0 + 22), (B + side * (dx - 3.2), y0 + 22)]), light=light, mid=mid, dark=dark)
            s.lamp(B + side * dx, y0 + 0.6, 1.8, NEON["amber"][0])
        for k, (dx, y) in enumerate(((47, 44), (43, 58), (37, 71))):
            s.lamp(B + side * dx, y, 1.5, mag, 0.45 + 0.55 * (0.5 + 0.5 * wave(t, 1, 0.2 * k)))
    for d in both(B, [(14.5, 40.4), (34.2, 22.6), (52, 12.8)]):
        s.neon(d, mag, 1.3, glow=2.6)
    for d in both(B, [(58.6, 50), (48.6, 76.2), (36.4, 92.4)]):
        s.neon(d, mag, 1.1, glow=2.2, strength=0.7)
    # central tower + core
    plating(s, sym(B, [(0, 26), (8, 30), (13, 50), (12, 74), (6, 96), (0, 100)]), light=mix(light, (1, 1, 1), 0.2), mid=light, dark=dark)
    pulse = 0.75 + 0.25 * wave(t, 1)
    s.circle(B, 58, 13.5, hexc(NAVY))
    s.circle(B, 58, 20, hexc(mag), 0.5 * pulse, s.blur(6.0))
    s.circle(B, 58, 11.5, s.rad([(0, (1, 1, 1), 1), (0.3, hot, 1), (0.75, mag, 1), (1, mix(mag, NAVY, 0.6), 1)]))
    ring = "M{:.3f} {:.3f} A15.5 15.5 0 1 1 {:.3f} {:.3f} Z".format(B - 15.5, 58, B - 15.5, 58.01)
    s.path(ring, stroke=hexc(mag), width=0.9, opacity=0.8)
    s.path(poly([(B - 6, 84), (B, 91), (B + 6, 84)], False), stroke=hexc(mag), width=1.2)
    s.path(poly([(B - 6, 78), (B, 85), (B + 6, 78)], False), stroke=hexc(mag), width=1.2, opacity=0.6)
    return s.text("down")


def boss_hive(t):
    """Boss 2: a hexagonal carrier, six pods around a green reactor."""
    grn, hot = NEON["green"]
    amb = NEON["amber"][0]
    dark, mid, light = _tint(grn)
    s = Svg(128)
    def hexagon(r, turn=0.0, cx=B, cy=B):
        return poly([(cx + r * math.cos(turn + k * math.pi / 3), cy + r * math.sin(turn + k * math.pi / 3)) for k in range(6)])
    for k in range(6):  # pods on arms
        a = k * math.pi / 3 + math.pi / 6
        x, y = B + 44 * math.cos(a), B + 44 * math.sin(a)
        s.path(poly([(B + 20 * math.cos(a), B + 20 * math.sin(a)), (x, y)], False), stroke=hexc(NAVY), width=9.5)
        s.path(poly([(B + 20 * math.cos(a), B + 20 * math.sin(a)), (x, y)], False), stroke=hexc(mid), width=7.0)
        plating(s, hexagon(12.5, a, x, y), light=light, mid=mid, dark=dark)
        s.path(hexagon(8.2, a, x, y), fill=hexc(NAVY))
        on = 0.5 + 0.5 * wave(t, 1, k / 6.0)
        s.circle(x, y, 9.5, hexc(amb), 0.45 * (0.4 + 0.6 * on), s.blur(3.0))
        s.circle(x, y, 5.6, s.rad([(0, (1, 1, 1), 1), (0.45, NEON["amber"][1], 1), (1, amb, 1)]))
    plating(s, hexagon(34), light=mid, mid=dark, dark=NAVY)
    s.path(hexagon(29), fill=s.lin([(0, light, 1), (1, mid, 1)], 0.2, 0, 0.8, 1), opacity=0.85)
    for k in range(6):
        a = k * math.pi / 3
        s.path(poly([(B + 16 * math.cos(a), B + 16 * math.sin(a)), (B + 33 * math.cos(a), B + 33 * math.sin(a))], False), stroke=hexc(NAVY), width=0.8, opacity=0.8)
    s.neon(hexagon(34.4), grn, 1.2, glow=2.6)
    pulse = 0.75 + 0.25 * wave(t, 1)
    s.path(hexagon(17), fill=hexc(NAVY))
    s.circle(B, B, 22, hexc(grn), 0.5 * pulse, s.blur(6.0))
    s.path(hexagon(14.5), fill=s.rad([(0, (1, 1, 1), 1), (0.35, hot, 1), (0.8, grn, 1), (1, mix(grn, NAVY, 0.6), 1)]))
    s.path(hexagon(21.5), stroke=hexc(grn), width=0.9, opacity=0.8)
    return s.text("down")


def boss_sovereign(t):
    """Boss 3: a spiked dreadnought, violet armor around a red eye."""
    vio, vhot = NEON["violet"]
    red, hot = NEON["red"]
    dark, mid, light = _tint(vio)
    s = Svg(128)
    for side in (-1, 1):
        s.flame(B + side * 12, 100, 14 * (1 + 0.12 * wave(t, 2, 0.2 * side)), 4.0, NEON["magenta"][0], lick=0.4 * wave(t, 1, 0.25 * side))
    for side in (-1, 1):  # blade wings
        blade = [(B + side * 14, 40), (B + side * 40, 30), (B + side * 60, 6), (B + side * 56, 44), (B + side * 62, 70),
                 (B + side * 44, 62), (B + side * 34, 92), (B + side * 22, 78), (B + side * 14, 84)]
        plating(s, poly(blade), light=mid, mid=dark, dark=NAVY)
        s.path(poly([(B + side * 18, 46), (B + side * 40, 37), (B + side * 53, 22), (B + side * 50, 46), (B + side * 53, 60),
                     (B + side * 41, 55), (B + side * 33, 80), (B + side * 24, 70), (B + side * 18, 74)]),
               fill=s.lin([(0, light, 1), (1, mid, 1)], 0.2, 0, 0.8, 1), opacity=0.8)
        s.neon(poly([(B + side * 40.4, 30.2), (B + side * 59.6, 7)], False), vio, 1.3, glow=2.6)
        s.neon(poly([(B + side * 56.4, 44), (B + side * 61.6, 69)], False), vio, 1.1, glow=2.2, strength=0.75)
        s.neon(poly([(B + side * 44.2, 62.6), (B + side * 34.2, 91)], False), vio, 1.0, glow=2.0, strength=0.6)
        for k, (dx, y) in enumerate(((26, 50), (34, 47), (42, 44))):
            s.lamp(B + side * dx, y, 1.4, red, 0.4 + 0.6 * (0.5 + 0.5 * wave(t, 1, 0.22 * k)))
    spine = sym(B, [(0, 14), (6, 20), (15, 40), (17, 70), (11, 100), (4, 112), (0, 114)])
    plating(s, spine, light=mix(light, (1, 1, 1), 0.2), mid=light, dark=dark)
    for y in (34, 82, 96):
        s.path(poly([(B - 12, y), (B, y + 5), (B + 12, y)], False), stroke=hexc(NAVY), width=0.8, opacity=0.8)
    pulse = 0.75 + 0.25 * wave(t, 1)
    eye = sym(B, [(0, 44), (11, 58), (0, 72)])
    s.path(sym(B, [(0, 41), (13.5, 58), (0, 75)]), fill=hexc(NAVY))
    s.circle(B, 58, 20, hexc(red), 0.55 * pulse, s.blur(6.0))
    s.path(eye, fill=s.rad([(0, (1, 1, 1), 1), (0.3, hot, 1), (0.75, red, 1), (1, mix(red, NAVY, 0.5), 1)]))
    s.path(sym(B, [(0, 48), (2.2, 58), (0, 68)]), fill=hexc(NAVY), opacity=0.85)
    s.path(sym(B, [(0, 38), (16, 58), (0, 78)]), stroke=hexc(vio), width=0.9, opacity=0.8)
    s.lamp(B, 104, 2.2, vio)
    return s.text("down")


BOSSES = {"warden": boss_warden, "hive": boss_hive, "sovereign": boss_sovereign}

# folder -> [(stem, frames, draw(t))]; the player's and fighter's names are the ones the test lab uses.
SPRITES = {
    "player_ship": [("idle", 8, lambda t: player_ship(t, False)), ("moving", 8, lambda t: player_ship(t, True))],
    "enemy_ship": [("idle", 8, lambda t: fighter(t, False)), ("moving", 8, lambda t: fighter(t, True))],
    "enemy_drone": [("drone", 8, drone)],
    "enemy_bomber": [("bomber", 8, bomber)],
    "enemy_lancer": [("lancer", 8, lancer)],
}


def main(only=()):
    work = tempfile.mkdtemp(prefix="ships_")
    paths = []
    try:
        for folder, anims in SPRITES.items():
            if only and folder not in only:
                continue
            for stem, count, draw in anims:
                for k in range(count):
                    name = f"{stem}_{k + 1:02d}" if count > 1 else stem
                    paths.append(render(draw(k / count), folder, name, 4, work))
            print("drew", folder)
        if not only or "bosses" in only:
            for name, draw in BOSSES.items():
                for k in range(4):  # a four-frame pulse of the core and the lights
                    paths.append(render(draw(k / 4), "bosses", f"{name}_{k + 1:02d}", 4, work))
            print("drew bosses")
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return paths


if __name__ == "__main__":
    out = main(sys.argv[1:])
    if os.environ.get("ART_OUT"):
        kit.preview(out[::4], os.path.join(os.environ["ART_OUT"], "ships_preview.png"), cell=256, cols=4)
