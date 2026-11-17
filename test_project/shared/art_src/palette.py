"""The test project's palette: neon accents on deep navy. Every generator reads
its colors here, so sprites, effects, UI and backgrounds stay one family."""

# name -> (rim / glow color, hot inner color) as 0..1 RGB
def _hex(h):
    h = h.lstrip("#")
    return tuple(int(h[i:i + 2], 16) / 255.0 for i in (0, 2, 4))


NAVY = _hex("#070b1a")       # the darkest background tone
HULL_DARK = _hex("#2b365c")  # ship plating, shadow side
HULL = _hex("#4a5b92")       # ship plating
HULL_LIGHT = _hex("#8fa3d8")  # ship plating, lit edge
WHITE = (1.0, 1.0, 1.0)

NEON = {
    "cyan": (_hex("#35e8ff"), _hex("#c9fbff")),
    "magenta": (_hex("#ff3d9a"), _hex("#ffd0e6")),
    "amber": (_hex("#ffa02e"), _hex("#fff0c4")),
    "green": (_hex("#4dff8e"), _hex("#d8ffe6")),
    "violet": (_hex("#9a6bff"), _hex("#e4d8ff")),
    "red": (_hex("#ff4050"), _hex("#ffd2d2")),
    "white": (_hex("#c8d4ff"), _hex("#ffffff")),  # the tintable family (per-bullet colors)
}

HEX = {name: "#%02x%02x%02x" % tuple(round(c * 255) for c in pair[0]) for name, pair in NEON.items()}
