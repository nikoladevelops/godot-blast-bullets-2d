# 3. Decision table

| Situation | Do this | Never do this |
|---|---|---|
| A test fails after your change | Read the FULL failure (`--full`); reproduce with `--suite <file>`; fix the code | Edit the assertion to match new behavior without asking (§0.3) |
| Unexpected `push_error` fails a test | Find the emitter: `rg -n "<text>" src/`; decide whether the call (test input) or the code is wrong | `swallow_errors()` (lint rejects it outside the fuzz allowlist) |
| `CRASH` / missing JUnit report | Stale or broken `.so`: rebuild, rerun; read the log for `SCRIPT ERROR` / `class_db.cpp` | Assume it passed |
| Runner says "src/ changed after the last successful build" | The last build FAILED (or never ran): fix the compile error, rebuild | `--allow-stale` |
| `LEAK` verdict | Something survives the test: `add()`/autofree nodes, free RIDs, disconnect | `--no-leaks` and call it green |
| Snapshot diff shows entries you did not intend | It is a behavior change: find which step caused it (re-snapshot per step) | Commit and hope |
| Snapshot diff is IDENTICAL but a test failed | Tests are stricter in places (signals, timing): the test wins | Ignore the test |
| New property invisible in the inspector | ADD_PROPERTY before its bind, wrong subgroup prefix, or `_validate_property` gate (§16) | Hide the visibility test failure |
| Need to know if your test is real | Mutation-check it (§8.3): break the code, watch it fail, restore | Trust a test you never saw fail |
| Perf change | Benchmark before AND after on the same build (§15) | Claim a speedup from one run |
| Unsure about engine behavior | Probe it (§2.2) | Guess from memory of Godot docs |
| A pattern draws fewer bullets or stacks two | Extend `spawner/test_spawner_pattern_counts.gd`, then fix the generator (§10) | "It looks fine" |
| Adding a pattern knob | Field in `PatternKnobs2D` + one `PATTERN_KNOB` row (§10.3) | Hand-written accessor, declaration and bind |
| Adding a generator argument | One row in `pattern_signatures2d.inc` + the Params struct field (§10.2) | Editing the header, the wrapper and the bind by hand |
| A handler needs reset / free_* / populate_* / a shape change | `call_deferred` it or call its `*_deferred` twin (§12.3) | Call it directly (refused with the structural text) |
| "Homing bullets sometimes miss" | Check inherited momentum vs speed (`inherit_movement_velocity`), turn rate (`homing_smoothing`) vs hitbox | Assume a pattern bug |
| A warning must be pinned | `expect_warning_sequence([...])` | `expect_error_sequence` (it ignores warnings) |
| Your fix makes an existing test fail, or contradicts one that still passes | Read what the test says it pins; ask the user (§0.13, §2.1 E4) | Edit the test, or change only the setters the test does not reach |
| You believe a value "never changes" | `rg` its setter: a bound property is script-writable at any time (§2.1 E5) | Remove the refresh / wake / re-read that keeps it live |
| You add an early return or a guard | Fill the E6 table (null, unresolved, empty, same, out of tree, freed, pooled) | Test only the case you wrote it for |
| A claim about what Godot does | `tools/probe.py` with Godot's own API (e.g. `AtlasTexture.get_image()`) | Reason from memory, or test against the plugin's own reader |
| You fixed one branch, mode or setter | `rg` the siblings; a parametrized or ClassDB-driven test over all of them | Ship the one you saw |
| Hunting freezes / DoS | Time every knob at extremes through `tools/probe.py` (§2.1) | Trust a `>= 1` check to bound a loop |
