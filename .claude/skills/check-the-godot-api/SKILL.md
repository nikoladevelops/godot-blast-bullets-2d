---
name: check-the-godot-api
description: Look up the exact Godot / godot-cpp API (class, method, property, signal, enum, include, C++ types) for the 4.5 API BlastBullets2D builds against. Use before writing or reviewing C++ that calls Godot, or whenever unsure whether a Godot method exists or what it is called.
---

# Check the Godot API instead of guessing

```sh
python3 tools/api_lookup.py Area2D --filter monitor   # include, base classes, methods, properties, signals, enums
python3 tools/api_lookup.py Node2D --inherited         # plus everything it inherits
python3 tools/api_lookup.py Vector2 --filter angle     # built-in types
python3 tools/api_lookup.py --search intersect         # every class, member and utility function by name
```

- The answer is the API of `tools/config.json` `godotVersion` (4.5: the plugin's minimum, so
  every later Godot loads it). A method that only exists in a newer Godot is not there: do
  not use it (AGENTS.md §7.5).
- Types are godot-cpp's: float -> double, int -> int64_t, RefCounted -> Ref<T>, other
  classes -> T *, typed arrays -> TypedArray<T>. Class parameters are `const T &` in the
  headers (`godot-cpp/gen/include/godot_cpp/classes/`).
- Never bind a typed Node/Object parameter (§14): bind `const Variant &`, read it with
  `live_argument2d<T>`.
- Behavior is checked by running it: `python3 tools/probe.py -c 'probe("x", <expr>)'`.
