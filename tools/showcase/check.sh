#!/bin/sh
# Property-name check of scenes: tools/showcase/check.sh res://a.tscn ... (no arguments: every showcase scene)
here=$(cd "$(dirname "$0")" && pwd)
project="$here/../../test_project"
if [ $# -eq 0 ]; then
	set -- res://main.tscn $(cd "$project" && find examples launcher shared stress test_lab -name '*.tscn' | sort | sed 's#^#res://#')
fi
out=$(timeout 300 "${GODOT_BIN:-godot}" --headless --path "$project" --script "$here/check_scenes.gd" -- "$@" 2>&1 | grep -v "^Godot Engine\|^$")
echo "$out"
echo "$out" | grep -q " 0 problem(s)" # CI: a problem (or no verdict) fails the step
