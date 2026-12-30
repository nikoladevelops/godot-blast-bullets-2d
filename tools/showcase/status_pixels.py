"""Compare the mean RGB of every shell and hurtbox across renderer and HDR modes."""
import sys
from pathlib import Path

from PIL import Image, ImageStat


def means(path):
    picture = Image.open(path)
    assert picture.size == (960, 960)
    for k in range(18):
        x = (k % 6) * 160
        for kind in range(2):
            y = (k // 6 * 2 + kind) * 160
            yield ImageStat.Stat(picture.crop((x, y, x + 160, y + 160))).mean[:3]


folder = Path(sys.argv[1])
reference = list(means(folder / "gl_compatibility-0.png"))
failed = False
for name in ["gl_compatibility-1", "forward_plus-0", "forward_plus-1"]:
    data = list(means(folder / (name + ".png")))
    for kind, what in enumerate(["shell", "hurtbox"]):
        errors = [max(abs(a - b) for a, b in zip(data[i], reference[i])) / 2.55
                  for i in range(kind, 36, 2)]
        print(name, what, "largest mean channel difference (% of full scale):",
              " ".join(f"{e:.2f}" for e in errors))
        failed |= max(errors) > 3
sys.exit(int(failed))
