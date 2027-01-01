#!/bin/sh
# What asks the physics space, with the project setting "Run On Separate Thread": right answers and no engine error.
# The setting is read when Godot starts, so an override.cfg is there for the length of the run.
cd "$(dirname "$0")/../.." || exit 1
override=test_project/override.cfg
if [ -e "$override" ]; then echo "$override exists already, not touched"; exit 1; fi
trap 'rm -f "$override"' EXIT
printf '[physics]\n2d/run_on_separate_thread=true\n' > "$override"
out=$(timeout 100 "${GODOT_BIN:-godot}" --headless --fixed-fps 60 --audio-driver Dummy --path test_project --script "$PWD/tools/showcase/physics_thread.gd" 2>&1)
echo "$out" | grep -E '^(ok|WRONG|PHYSICS)|ERROR' | sort | uniq -c | sort -n
if echo "$out" | grep -q 'ERROR' || ! echo "$out" | grep -q '^PHYSICS THREAD: DONE'; then echo "PHYSICS THREAD: FAILED"; exit 1; fi
echo "PHYSICS THREAD: OK"
