# 7. Test harness

### 7.1 Running tests (only supported path)

```sh
python3 tools/run_tests.py                  # every suite, leak-checked
python3 tools/run_tests.py --suite volley    # substring/glob filter (repeatable)
python3 tools/run_tests.py --changed [COMMIT] # what a change since COMMIT (default HEAD) can touch; never instead of the full run
python3 tools/run_tests.py --fail-fast       # stop scheduling after the first red file
python3 tools/run_tests.py --isolated        # one process per file: the last gate (always so in CI)
python3 tools/run_tests.py --suite a --suite b --together  # these files in ONE process, no second try
python3 tools/run_tests.py --mix 7           # other files share a process than usual: finds leftovers (a few numbers before a merge)
python3 tools/run_tests.py --list            # discover without running
python3 tools/run_tests.py --self-test       # canaries: PASS, FAIL, LEAK, strict mismatch; planted in a group: also crash, hang, parse error, no test, leftovers
python3 tools/run_tests.py --no-leaks        # faster, NOT green (skips the leak gate)
python3 tools/run_tests.py --report          # + test_project/test_results/summary.json (slowest first)
python3 tools/run_tests.py --full            # every failure message unclipped (all failing parameters)
python3 tools/run_tests.py --realtime        # real-time pacing (default: simulated time)
python3 tools/lint_tests.py                  # static test lint (run first by the runner; exit 3 = failed)
```

- Time is SIMULATED (`--fixed-fps 60`): every frame advances exactly 1/60 s
  as fast as the CPU allows. Frame-counted tests behave like real time.
- Small files share a process (about 7; the group follows from the path alone, never from a time;
  `## own process: <why>` below `extends` keeps a file apart, a long one too; runs of no more files than jobs need no groups). A group that is not perfectly clean counts for
  nothing: its files run again one by one and THAT verdict stands. All clean alone = still red,
  `TOGETHER`: a file leaves something behind (a meta, a setting, a static) another one stumbles
  over. Fix the leftover (`BlastTest.before_all` resets interpolation, pause and time scale); only when it is
  Godot's own (a changed tick rate leaves a remainder in its frame timing) keep the file apart.
- `--changed` picks by `tools/test_map.py`: which test files EXECUTED which source file (recorded with Clang's coverage
  counters, `python3 tools/test_map.py`, 2 to 3 min, kept for all checkouts). A `.cpp` picks the tests that ran its
  code, a header those of every unit that includes it, a new or edited test always itself, a change that can bind also the
  suites that read ClassDB and name a class it can change (or no class at all). No map, a new source, a scene outside `tests/`, the build: everything. `--why <file>` lists.
- `user://` lies in `test_results/user_data` (Linux): two checkouts can test at once.
- A long file with a list of seeds runs in parts: `## run parts: 3 CHAOS_SEEDS DEFAULT_SEEDS`
  gives three processes a third of the constant each through that environment variable (not with
  `--isolated`, not when you set the variable yourself).
- The assert count may differ between two runs only in `integration/test_first_game.gd` (it plays an
  unseeded game); the test count never.
- A file is green only when ALL hold: exit 0, GUT JUnit with 0 failures
  (missing report = CRASH, never PASS), no leaks in the `--verbose` exit
  report, no `SCRIPT ERROR`, no `godot-cpp/src/core/class_db.cpp` error.
- Stale-build guard: every SUCCESSFUL build writes
  `test_project/addons/blastbullets2d/bin/.build_stamp`; tests and snapshots
  refuse to run while any `src/` file is newer than it. A failed build keeps
  the refusal (before the stamp, objects compiled before the error made a
  failed build look fresh and tests ran against the previous library).
- Never run test files with `--script`; the runner does the class-cache
  refresh, per-file processes, JUnit and leak verdicts.
- Lint rules (`tools/lint_tests.py`): R1 no `extends SceneTree`; R2 every
  suite `extends BlastTest`; R3 no GUT `wait_*_frames`; R4 `swallow_errors()`
  only in `volley/test_volley_crash_proof.gd`; R5 `at_least=true` expects
  need a `# lint: at-least <reason>` comment; R6 every suite listed in
  `test_project/tests/README.md`; R7 no stray `print(` (only `print("BENCH`);
  R8 no suite function shadows a GutTest internal (names read from
  `addons/gut/test.gd`); R9 every picture, sound and font in git has its
  `.import` file in git (it holds the UID the scenes ask for: without it a
  fresh clone rolls a new one and every scene prints "invalid UID").

### 7.2 Leak detection

- The runner fails files matching `ObjectDB instances leaked`,
  `Leaked instance:`, `RID ... leaked`, `resources still in use`,
  `Orphan StringName`.
- `BlastTest.after_each` asserts `debug_assert_no_dangling()` and zero new
  orphans after EVERY test: a leak fails at the test, not at exit. The
  dangling check also runs `BulletVolley2D.debug_check_invariants()` on every
  tracked volley (per-bullet storage covers the bullets, orbit/homing
  counters match their arrays, a pooled volley holds no pickup, graze,
  sound, material or custom data) and rejects duplicate pool entries and
  incomplete queued splits. A new per-volley invariant goes there.
- Deliberate leakers/failers live in `test_project/tests_meta/` and run only
  via `--self-test` (they must be reported, never green).
- `integration/test_steady_state_memory.gd` pins the live Object count over
  repeated warm shots (retention leaks the exit report never sees).

### 7.3 Harness facts

- From an idle point `await idle(k)` runs exactly k factory ticks;
  `await physics(n)` resumes INSIDE frame n before the factory ticked
  (n-1 ticks). `factory.debug_advance_time(delta)` runs one tick with any
  delta (zero included) from an idle point; with `--fixed-fps`,
  `Engine.time_scale` does not change the delta.
- The runner prints only the first failing assert per test and GUT clips
  array diffs: join problems into one string to see them all.
- A `Packed*Array` read from an Array is a copy (write it back).
- `push_warning` lands in `get_errors()` (`err.is_push_warning()`); pin it
  with `expect_warning_sequence`. `BlastTest.after_each` fails a test that
  leaves a plugin warning unclaimed, also one printed by bullets still flying
  while `after_each` steps the frames (GUT closes the test's error list before
  `after_each`, so the gate reads `gut.error_tracker`). Unclaimed warnings
  once hid two spurious ones a user saw (a factory fallback warning at
  `add_child`, a size warning despite the tile checkbox). `expect_no_errors()`
  ignores warnings: pin silence with `expect_warning_sequence([])`. A GDScript
  `push_warning` is not classified as a warning by GUT (the self-test canary
  uses a plugin warning).
- NEVER name a suite helper like a GutTest internal (`_fail`, `_pass`, ...):
  the override replaces GUT's own and every failing assert of the file
  PASSES (the gameplay soak once "passed" with `assert_true(false)`). Lint
  R8 rejects it; a new suite that passes on its first run gets a canary
  `assert_true(false)` once, to see it fail.
- `obj.set("misspelled", v)` silently does nothing: assert `k in obj` and
  read the value back when a test sets properties by name.
- NEVER `free()` nodes you `watch_signals()` on: freeing several watched
  nodes hangs GUT at the end of the test (plain Node2Ds too; the runner's
  per-file timeout then reports a CRASH). Let autofree take them.
- A spawner's first homing retarget pass is spread over the interval by the
  order the homing spawners came to their factory (`next_homing_turn`, golden
  ratio; a full `reset()` starts over), so a level plays the same in every run.
  It once went by instance id, which differs from run to run (Godot's loader
  threads take ids in between): nothing in the simulation may read an id's
  VALUE (comparing two for age is fine, `spawner/test_spawner_tree_reentry`). A test
  that counts reach events or depends on the queue for a few frames sets
  `homing_retarget_phase` (every pass re-pushes the targets and a bullet on
  one reports the reach again, unless `homing_retarget_keeps_same_targets`). One passed locally and failed in CI (`test_volley_signal_timing`).
- The mouse is drivable headless: `mouse_to(pos)` (BlastTest) feeds motion
  events so `factory.get_global_mouse_position()` reads `pos` (the window's
  stretch transform is measured, never assumed; a Camera2D is honored).

### 7.4 The behavior snapshot (`tools/api_snapshot.py`)

Runs `test_project/snapshot/api_snapshot.tscn` headless and stores what the
plugin does as short hashes plus the exact error/warning texts each call
produced (JSON in `test_project/test_results/snapshots/`, gitignored).
Sections:
- `surface`: ClassDB surface of every plugin class (found through ClassDB, so a new
  class joins by itself: a hand-written list once missed nine; methods, argument names
  and types, default values with their Variant type, properties with
  hints/usage in order, every property's default value, signals, enum constants).
- `patterns`: every static BulletPatterns2D method over defaults, amounts
  (-1, 0, 1, 2, 7, 24, 10001), markers, one-argument perturbations and seeded
  combinations.
- `generate`: `BulletPatterns2D.generate` for every shape and every knob.
- `layouts`: 48 multi-ring + 8 fill-inside seeded outline combinations per
  outline shape.
- `spawner`: every pattern source x every inspector-visible knob (spawn
  transforms + preview dots/track/rings) and every preset.
- `setters`: hostile setter probes (NaN, INF, negatives, huge) for spawner,
  volley and data resources.
- `traces`: deterministic volley flights (`debug_advance_time`) for every
  motion feature.
- `volley_api`: every bound BulletVolley2D method x 3 argument sets on a
  plain and a featured volley: return value, errors, full per-bullet state
  before and after a tick.
- `sound`: seeded sound flights (`debug_seed_cosmetic_rng`, `debug_advance_time`):
  rolled mix, followed hum, capped flight, three-level ducking, clear/expiry
  triggers; plays and busy voices named by entry index, never instance ids.
- `escort`: escort flights (every shape, facing, hunt style and ending) over 90 frames.
- `zone`, `turret`: `BulletZone2D` (every response, reflect mode, shape, arcs, fields) and
  `BulletTurret2D` (every pick, lead, turn speed, arc, range) over 60 frames.
- `look`: every look preset and every way to color one: shader code, uniforms, baked
  colors, the MultiMesh numbers of a flight, what bursts and afterglow left.
- `y_sort`: the rows of plain, colored and dressed bullets, trails, effects, a beam
  and lightning at steps of 1, 8 and 40 px.
- `flock`: seeded flock flights (each rule alone, defaults, cap, turn cap,
  face_heading off, wide separation, a parting stack, Shared vs Per Volley,
  a homing swarm): poses, headings, steering vectors and neighbor counts.
- `lasers`: deterministic laser flights at 1/16 s ticks (every type x aim,
  walls, reflections, extension, sweeps, pierce limits, hit intervals,
  graze) among fixed targets: per-tick geometry and every laser signal; plus
  one LaserSpawner2D shot per pattern source (every `*_seed` knob set).

Unseeded randomness is detected (each call runs twice) and recorded by size
only. `save` refuses a stale build. `diff a b` exits 1 on any difference and
prints the first entries per section (`--limit N`).

### 7.5 Supported Godot versions

BlastBullets2D 5.0.0 targets Godot 4.8. Use the vendored GUT 9.7.1.
To test another supported editor, set `GODOT_BIN` to its absolute path for
`python3 tools/run_tests.py`, its `--self-test` and the editor smoke test.
Use a separate checkout if the editor rewrites project or import metadata.
The weekly workflow runs a newer preview when available.
