"""A tiny SVG builder for the hard-surface sprites (ships, towers, creeps, UI):
symmetric hulls from half outlines, plating gradients, neon trim with a real
blurred glow, cockpits and engine flames. VectorCraft renders the SVG
(`vectorcraft-cli convert`), so what is drawn here is what the app draws.

Designs are drawn nose UP on a W x W unit canvas around x = W / 2; `facing`
turns the finished art (up, down, right).
"""
import os

import kit
from palette import HULL, HULL_DARK, HULL_LIGHT, NAVY


def hexc(rgb):
    return "#%02x%02x%02x" % tuple(max(0, min(255, round(c * 255))) for c in rgb)


def mix(a, b, t):
    return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))


class Svg:
    def __init__(self, w, h=None):
        self.w, self.h = w, h or w
        self.defs, self.body, self._n = [], [], 0
        self.blur_ids = {}

    def uid(self, prefix="g"):
        self._n += 1
        return f"{prefix}{self._n}"

    def lin(self, stops, x1=0, y1=0, x2=0, y2=1):
        gid = self.uid()
        s = "".join(f'<stop offset="{o}" stop-color="{hexc(c)}" stop-opacity="{a}"/>' for o, c, a in stops)
        self.defs.append(f'<linearGradient id="{gid}" x1="{x1}" y1="{y1}" x2="{x2}" y2="{y2}">{s}</linearGradient>')
        return f"url(#{gid})"

    def rad(self, stops, cx=0.5, cy=0.5, r=0.5):
        gid = self.uid()
        s = "".join(f'<stop offset="{o}" stop-color="{hexc(c)}" stop-opacity="{a}"/>' for o, c, a in stops)
        self.defs.append(f'<radialGradient id="{gid}" cx="{cx}" cy="{cy}" r="{r}">{s}</radialGradient>')
        return f"url(#{gid})"

    def blur(self, sigma):
        key = round(sigma, 2)
        if key not in self.blur_ids:
            fid = self.uid("f")
            self.defs.append(f'<filter id="{fid}" x="-100%" y="-100%" width="300%" height="300%"><feGaussianBlur stdDeviation="{key}"/></filter>')
            self.blur_ids[key] = fid
        return f'filter="url(#{self.blur_ids[key]})"'

    def add(self, text):
        self.body.append(text)

    # ---- shapes
    def path(self, d, fill="none", stroke=None, width=1.0, opacity=1.0, extra=""):
        s = f' stroke="{stroke}" stroke-width="{width}" stroke-linejoin="round" stroke-linecap="round"' if stroke else ""
        self.add(f'<path d="{d}" fill="{fill}"{s} opacity="{opacity}" {extra}/>')

    def circle(self, x, y, r, fill, opacity=1.0, extra=""):
        self.add(f'<circle cx="{x:.3f}" cy="{y:.3f}" r="{r:.3f}" fill="{fill}" opacity="{opacity}" {extra}/>')

    def ellipse(self, x, y, rx, ry, fill, opacity=1.0, extra=""):
        self.add(f'<ellipse cx="{x:.3f}" cy="{y:.3f}" rx="{rx:.3f}" ry="{ry:.3f}" fill="{fill}" opacity="{opacity}" {extra}/>')

    def neon(self, d, color, width=1.0, glow=2.2, strength=0.9, closed=False):
        """A glowing line: a wide blurred pass, the colored line and a thin white core."""
        c = hexc(color)
        self.path(d, stroke=c, width=width * 2.6, opacity=strength, extra=self.blur(glow))
        self.path(d, stroke=c, width=width)
        self.path(d, stroke="#ffffff", width=width * 0.38, opacity=0.85)

    def lamp(self, x, y, r, color, strength=1.0):
        """A glowing dot (nav lights, cores, sensors)."""
        c = hexc(color)
        self.circle(x, y, r * 2.6, c, 0.75 * strength, self.blur(r * 1.3))
        self.circle(x, y, r, c)
        self.circle(x, y, r * 0.5, "#ffffff", 0.9)

    def flame(self, x, y, length, half, color, lick=0.0, down=True):
        """An exhaust flame from (x, y), pointing down the canvas (behind a nose-up ship)."""
        s = 1 if down else -1
        tipx, tipy = x + lick * length * 0.18, y + s * length
        def tongue(L, w):
            ty = y + s * L
            tx = x + lick * L * 0.18
            return (f"M{x - w:.3f} {y:.3f} Q{x - w * 0.95:.3f} {y + s * L * 0.45:.3f} {tx:.3f} {ty:.3f} "
                    f"Q{x + w * 0.95:.3f} {y + s * L * 0.45:.3f} {x + w:.3f} {y:.3f} Z")
        c = hexc(color)
        self.path(tongue(length * 1.15, half * 1.5), fill=c, opacity=0.55, extra=self.blur(half * 0.9))
        g = self.lin([(0, color, 0.95), (0.6, color, 0.7), (1, color, 0.0)], 0, 0 if down else 1, 0, 1 if down else 0)
        self.path(tongue(length, half), fill=g)
        g2 = self.lin([(0, (1, 1, 1), 1.0), (1, (1, 1, 1), 0.0)], 0, 0 if down else 1, 0, 1 if down else 0)
        self.path(tongue(length * 0.55, half * 0.5), fill=g2)

    def text(self, facing="up"):
        turn = {"up": "", "down": f'transform="rotate(180 {self.w / 2} {self.h / 2})"',
                "right": f'transform="rotate(90 {self.w / 2} {self.h / 2})"'}[facing]
        return (f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" viewBox="0 0 {self.w} {self.h}">'
                f'<defs>{"".join(self.defs)}</defs><g {turn}>{"".join(self.body)}</g></svg>')


def poly(points, closed=True):
    return "M" + " L".join(f"{x:.3f} {y:.3f}" for x, y in points) + (" Z" if closed else "")


def sym(cx, left, closed=True):
    """A symmetric outline from its left half: (dx, y) pairs from the top of the
    axis down the left side (dx = distance left of the axis)."""
    pts = [(cx - dx, y) for dx, y in left] + [(cx + dx, y) for dx, y in reversed(left) if dx != 0]
    return poly(pts, closed)


def both(cx, pts):
    """The same open polyline on both sides of the axis: [(dx, y), ...] -> two path strings."""
    return poly([(cx - dx, y) for dx, y in pts], False), poly([(cx + dx, y) for dx, y in pts], False)


def plating(svg, d, light=HULL_LIGHT, mid=HULL, dark=HULL_DARK, outline=True):
    """A hull plate: lit from the top-left, dark outline."""
    if outline:
        svg.path(d, fill=hexc(NAVY), stroke=hexc(NAVY), width=2.0)
    svg.path(d, fill=svg.lin([(0, light, 1), (0.45, mid, 1), (1, dark, 1)], 0.2, 0, 0.8, 1))


def cockpit(svg, x, y, rx, ry, color):
    svg.ellipse(x, y, rx + 0.7, ry + 0.7, hexc(NAVY))
    svg.ellipse(x, y, rx, ry, svg.rad([(0, mix(color, (1, 1, 1), 0.75), 1), (0.55, color, 1), (1, mix(color, NAVY, 0.7), 1)], 0.4, 0.3, 0.75))
    svg.ellipse(x - rx * 0.28, y - ry * 0.38, rx * 0.3, ry * 0.22, "#ffffff", 0.8)


def render(svg_text, folder, name, scale, work):
    """SVG -> PNG through VectorCraft (scale = pixels per unit)."""
    src = os.path.join(work, name.replace("/", "_") + ".svg")
    open(src, "w").write(svg_text)
    dst = os.path.join(kit.ART, folder, name + ".png")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    kit.flatpak("vectorcraft", ["convert", src, dst, "--scale", str(scale)], [work, os.path.dirname(dst)])
    return dst
