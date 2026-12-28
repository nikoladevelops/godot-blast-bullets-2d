#!/bin/sh
# Look check of the bullet looks: draws every preset of BulletLook2D in a window
# (sheets of 16) and saves the pictures.
#   tools/showcase/looks.sh <out_dir> [columns] [bullet px] [speed]
here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$1"
out=$(cd "$1" && pwd); shift
for range in "1 16" "17 32" "33 48" "49 60"; do
	set -f
	timeout 120 "${GODOT_BIN:-godot}" --path "$here/../../test_project" --script "$here/looks.gd" -- $range "$out/looks_$(echo "$range" | tr ' ' '_').png" "$@" 2>&1 \
		| grep -E "ERROR|WARNING|SCRIPT" -A2 | grep -v "leaked at exit\|still in use\|object.cpp\|resource.cpp\|^--"
done
ls "$out"
