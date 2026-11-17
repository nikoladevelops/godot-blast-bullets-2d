#!/bin/sh
# Look check: runs scenes in a window and builds a contact sheet.
#   tools/showcase/run.sh <out_dir> <frame> <keys> res://a.tscn res://b.tscn ...
here=$(cd "$(dirname "$0")" && pwd)
out=$1; frame=$2; keys=$3; shift 3
mkdir -p "$out"
for scene in "$@"; do
	name=$(basename "$scene" .tscn)
	echo "== $name"
	timeout 120 godot --path "$here/../../test_project" --script "$here/shot.gd" -- "$scene" "$out/$name" "$frame" "$keys" 2>&1 \
		| grep -E "ERROR|WARNING|SCRIPT" -A2 | grep -v "leaked at exit\|still in use\|object.cpp\|resource.cpp\|^--" | head -12
done
python3 - "$out" <<'PY'
import glob, sys
from PIL import Image
fs = sorted(glob.glob(sys.argv[1] + "/*_[0-9][0-9][0-9][0-9].png"))
if fs:
    cols = 3 if len(fs) > 4 else 2
    W, H = 1908 // cols, 1041 // cols
    sheet = Image.new("RGB", (W * cols, H * ((len(fs) + cols - 1) // cols)))
    for i, f in enumerate(fs):
        sheet.paste(Image.open(f).convert("RGB").resize((W, H)), ((i % cols) * W, (i // cols) * H))
    sheet.save(sys.argv[1] + "/sheet.png")
PY
