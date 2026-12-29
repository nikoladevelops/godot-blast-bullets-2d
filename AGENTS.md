# AGENTS.md — BlastBullets2D: how to work on this codebase

Godot 4 GDExtension (C++ via godot-cpp) + headless GUT test suites. Stability
and performance come first; every behavior change is proven by an executed
test, every refactor by an unchanged behavior snapshot. Every fact below was
verified by running it; if one turns out wrong, fix this file in the same
change.

**If you read nothing else, read §0, §1 and §2 (with §2.1).** Hunting bugs or auditing
another model's work: also §31. Use the table
of contents for the rest: the sections are written to be looked up, not read
once.

§0 and §2.1 are mechanical on purpose. They do not depend on how hard you
think or on your reasoning budget: every step produces a command output you
can paste. If you cannot show the output, the step did not happen, and the
work is not done. A fix campaign by a model once shipped 24 "red-first,
proven" commits: one was wrong about Godot, two broke working behavior, two
were half done and three changed a contract nobody approved (§2.1 lists them).
Each would have been caught by a rule below. "My effort setting was too low"
is not an explanation; skipping a step is.

| § | Topic | § | Topic |
|---|---|---|---|
| 0 | Golden rules | 10 | Pattern module (BulletPatterns2D, spawner patterns) |
| 1 | Commands | 11 | Volley (BulletVolley2D) architecture |
| 2 | The work loop (do it like this); 2.1 the fix protocol | 12 | Factory, spawner, signals, pooling |
| 3 | Decision table | 13 | Pattern bake cache |
| 4 | Playbooks | 14 | Contracts and pitfalls catalog |
| 5 | Commits | 15 | Benchmarks and performance lessons |
| 6 | Never edit | 16 | Inspector groups and serialization |
| 7 | Test harness | 17 | Documentation generation |
| 8 | Writing tests | 18 | tools/ catalog |
| 9 | Searching and reading | 19 | Final report template |
|  |  | 20 | Graze (zones, tick stage, routing, preview) |
|  |  | 21 | Sound (mixer, triggers, listeners, RNG) |
|  |  | 22 | World controls (time scale, despawn bounds, randomization, pickups) |
|  |  | 23 | Flocking (BulletFlock2D, flock pass, step_flock, spawner group) |
|  |  | 24 | Splitting (BulletSplitData2D, capture, flush, spawner group) |
|  |  | 25 | Feature mixing (MixLedger, FeatureMix catalog, cover suites) |
|  |  | 26 | Spawner architecture (PatternSpawner2D, BulletSpawner2D, LaserSpawner2D) |
|  |  | 27 | Lasers (LaserData2D, LaserVolley2D, factory lasers, LaserSpawner2D) |
|  |  | 28 | Emitter bullets (BulletEmitterData2D, emit queue, flush) |
|  |  | 29 | Runtime control, colors, per-bullet lifetimes, scale-in, interpolation |
|  |  | 30 | Sprite animations (src/sprite/: SpriteFrames rules, frame reader, frame cache) |
|  |  | 31 | Rules for automated bug hunters (other models): Godot facts, false-positive traps, report format |
|  |  | 32 | The showcase: asset kit, examples, games, launcher, look checks |
|  |  | 33 | Clashes (BulletClash2D: bullets against bullets and beams), hit-stop, apply_settings |
|  |  | 34 | Collision culling (sleeping hitboxes), and why the simulation is not on the GPU |
|  |  | 35 | Formations (BulletFormation2D: slots, launch, return) |
|  |  | 36 | Zones (BulletZone2D: clear, reflect, pickups, fields); property tables of plugin nodes |
|  |  | 37 | Turrets (BulletTurret2D: picking, turning, leading, guns that hold fire) |
|  |  | 38 | Looks (BulletLook2D: bullets drawn by one shader, bursts, afterglow) |
|  |  | 39 | Escorts (BulletEscort2D: bullets that fly around bullets, hunt and come back) |
|  |  | 40 | Y-Sorting (YSortStage2D: everything the factory draws, in rows below a y-sorted node) |
|  |  | 41 | The bullet debugger (hitboxes, marks, lines, the card of a bullet) |
|  |  | 42 | Combat (BulletHurtbox2D, damage, BulletStatus2D, BulletExplosion2D) |

## 0. Golden rules

1. **Never guess.** Read the code (`rg -n`), probe the engine, run the test.
   Cite `file:line` for every claim you make. Never invent a godot-cpp name:
   `python3 tools/api_lookup.py <Class> --filter <text>` (or `--search <text>`)
   answers from the 4.5 API this plugin builds against, with godot-cpp's types.
2. **Failing test first.** A bug fix starts with a test that fails for the
   right reason; a fix you never saw red is not proven.
3. **Never weaken a test** to make it pass. Fix the code, or ask the user
   (with engine-code references) when the contract itself is in question.
4. **A refactor changes nothing observable.** Prove it with
   `tools/api_snapshot.py diff` (IDENTICAL) before you commit.
5. **Hot paths are sacred** (§15): no per-bullet allocation, no per-bullet
   engine boundary crossing, benchmark before AND after.
6. **Build only with `tools/compile_debug_build.py`**; check its exit code
   before you test (a failed build leaves the old library).
7. **Small steps:** one concern per change, build + test + snapshot after
   each, commit each green step (§5).
8. **Error and warning texts are public API.** Keep them byte-identical
   unless the change is the point (then pin the new text in a test).
9. **Ask the user** before changing a contract (public behavior, wording,
   defaults); fix plain bugs without asking but list them in the report.
10. **Finish green:** full suite + `--self-test` + format check +
    `check_portability.py` + snapshot diff + benchmark gate (+ `run_editor_smoke.py` when editor/preview code
    changed, + `run_sanitizer_tests.py` when casts, enums, integer math,
    lifetimes or user-callback paths changed, + `run_release_tests.py` before a release
    or after inlining / LTO-sensitive changes), then report with Big-O and a ratings table (§19).
    CI (`.github/workflows/tests.yml`) runs lint, format, portability, the self-test,
    the suites on the debug AND release library, the editor smoke and an MSVC
    build of the library (`windows-2025`) on every push;
    sanitizers and fuzz soaks weekly.
11. **Your own red test proves your intent, not the contract.** Red-then-green
    shows the code does what YOU decided. Before you decide, name where the
    expected behavior comes from: Godot's own output (`tools/probe.py`), an
    existing test, `doc_classes/`, or §14. "Godot does X" without probe output
    is a guess, even when you are sure (§2.1, case 1).
12. **A fix covers every sibling or it is not done.** List every branch,
    caller, setter and copy that has the same shape (`rg`), fix all of them,
    and say which you checked. Prefer one ClassDB-driven test that walks them
    all over one hand-picked example (§2.1, cases 4 and 5).
13. **An existing test or doc that disagrees with your fix is a contract
    question: stop and ask.** Never "fix" a pinned behavior without the user
    (§0.9); never route around a pin by only changing the code it does not
    reach (§2.1, case 7).
14. **Unfinished is a valid result; claiming it done is not.** Report what is
    open; report a refutation only with the probe or test output that refutes
    it.

## 1. Commands

```sh
GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py   # build (exit 1 = failed; never raw scons, never edit SConstruct)
python3 tools/run_tests.py                                       # 326 files / 3983 tests, ~60 s, leak-checked
python3 tools/run_release_tests.py [--no-build] [run_tests args]  # the suites against the RELEASE (LTO) library a game ships (~2 min build)
python3 tools/compile_web_build.py [--threads yes|no] [--debug]     # bin/web/ with the Emscripten of the target Godot's web templates (finds ~/emsdk)
python3 tools/export_test_project.py                              # releases/<name>.zip -> releases/<name>_test_project.zip (CI does it too)
python3 tools/run_tests.py --suite <substring> --full            # one area, every failure message unclipped
python3 tools/run_tests.py --self-test                           # proves the harness still catches failures/leaks
python3 tools/probe.py -c 'probe("x", AtlasTexture.new().get_size())'  # ask the engine / the built plugin (§2.2); hangs still show progress
python3 tools/run_editor_smoke.py                                # headless EDITOR run of tests/editor_smoke/ (editor-only paths)
python3 tools/run_sanitizer_tests.py [--sanitizer address|undefined] [--suite <x>]  # suites under ASan + UBSan (~12 min both; Linux/GCC)
python3 tools/api_snapshot.py save <label>                       # behavior snapshot (~10 s, §7.4)
python3 tools/api_snapshot.py diff <label_a> <label_b>           # must print IDENTICAL for a refactor
python3 tools/format_code.py [--check] [files or dirs]           # clang-format (repo .clang-format)
python3 tools/check_portability.py                               # what only MSVC / Clang reject (pedantic, narrowing, std includes, non-ASCII literals)
python3 tools/run_benchmarks.py [--scenario <name>] [--gate]     # performance (§15)
GODOTPP_NONINTERACTIVE=1 python3 tools/generate_xml_docs.py      # regenerate doc_classes (§17)
python3 tools/api_lookup.py Area2D --filter monitor               # the real Godot API (4.5 target), godot-cpp types + #include
python3 tools/editor_configs.py [--check]                          # rewrite the VS Code / Zed / Rider buttons from tools/editor_tasks.json
python3 setup.py versions [--godot 4.8] [--readme]                 # THE tool versions per Godot (Emscripten, NDK, JDK, Apple minimums, GUT); --readme rewrites the README table (CI checks it)
python3 tools/load_check.py [--export Linux] [--from-build bin]     # Godot loads the plugin in a fresh, empty project (editor + game, exports)
python3 tools/run_godot.py [--editor]                              # run the showcase / open the editor (prints the pid for a debugger)
python3 tools/link_godot.py                                        # .godot-bin/ = the selected Godot, for the editor debuggers
```

Editor buttons (generated, never edit by hand: CI checks them): VS Code
Ctrl+Shift+B picks "Build: Debug" / "Build: Debug With Debug Symbols (for
debugging)" / "Build: Release", F5 debugs "Godot Editor" / "Godot Game" (built
with symbols first); Zed Alt+Shift+T (tasks) and F4 (debugger); Rider's run
configurations (Run, or Debug on "Godot Editor" / "Godot Game"). The symbols
build sets `GODOTPP_DEBUG_SYMBOLS=yes` for that build only (tools/config.json is
untouched); the next plain debug build recompiles without them.

## 2. The work loop (this is how the expert works)

Follow these steps in order for EVERY change. Expected output is shown so you
know what "done" looks like.

1. **Understand before touching.** Find the code: `rg -n "name" src/`.
   Read the whole function and its callers (`Read` with offset/limit for big
   files: never assume what a function does from its name). Find the tests
   that pin it: `rg -n "name" test_project/tests`. Note the error texts.
2. **Probe what you are unsure about** (engine behavior, current output):
   `python3 tools/probe.py snippet.gd` (or `-c '<code>'`, or `-` for stdin).
   The snippet is the body of a BlastTest test (`factory`, `add()`,
   `await idle()`, `H` work); `probe(label, value)` prints one line, written
   to disk at once (a hang still shows how far it got: `--timeout 60`), and
   the errors and warnings it caused are printed after. The tool deletes its
   files. Probe Godot's OWN answer when you claim engine behavior: e.g.
   `AtlasTexture.get_image()` for what an atlas draws, never our reader.
3. **Take a snapshot** when you will change C++: build, then
   `python3 tools/api_snapshot.py save before`.
4. **Bug fix: write the test first.** Add it to the suite of that area (or a
   new suite: §8.4), run it, and confirm it FAILS for the reason you
   expect (the assert message, not a script error).
5. **Change the code** in the smallest steps you can. After each step:
   ```sh
   GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py   # must print "Compilation finished successfully"
   python3 tools/run_tests.py --suite <area>                        # "ALL n TEST FILES PASSED (... no leaks)"
   python3 tools/api_snapshot.py save after && python3 tools/api_snapshot.py diff before after
   ```
   A pure refactor must print `IDENTICAL`. A bug fix shows ONLY the entries
   you meant to change: read each one; anything else is a regression.
6. **Format** what you touched: `python3 tools/format_code.py src/<dir>`.
7. **Hot path touched?** Benchmark before and after (§15) on the same
   machine and build; differences under ~5% p50 are noise.
8. **Full verification:** `python3 tools/run_tests.py`,
   `python3 tools/run_tests.py --self-test`, `python3 tools/format_code.py --check`.
9. **Public API or docs changed?** Update `doc_classes/` (§17) and list new
   suites in `test_project/tests/README.md` (the lint fails otherwise).
10. **Commit** the green step (§5), then continue with the next step.

Habits that matter:
- Before changing any message text, `rg` the tests for SEVERAL fragments
  of it (prefix and suffix): `expect_errors_containing` pins substrings, so
  searching one part misses the pin. Run the FULL suite before every commit,
  not only the area suite (a reworded curves error once passed its area
  suite and broke `volley/test_volley_api_coverage.gd`).
- Scripted multi-file edits: assert every `old` text occurs exactly as many
  times as you expect BEFORE writing (`str.replace("", x)` inserts x between
  every character: an empty match once exploded `pattern_generate2d.cpp`). Re-read the diff (`git diff --stat`, `git diff`) after.
- Mechanical rewrites (regex over many functions) are fine when the
  compiler and the snapshot check them; fix the few compile errors by hand.
- When a benchmark regresses, diagnose before reverting: the cause is often
  a per-bullet store/allocation or a mutable context the compiler must
  reload (§15.3).
- Keep unrelated local changes out of your commits (the benchmark logs
  under `test_project/benchmarks/log/`).

### 2.1 The fix protocol (mandatory evidence for every fix)

Before you commit a fix, write down these six answers, each with the command
output that supports it. They go into the final report (§19), one row per fix.
A fix missing any of them is not done.

| # | Question | How you answer it (evidence) |
|---|---|---|
| E1 | **Where does the expected behavior come from?** | Godot's own output (`tools/probe.py`: the engine API, not our code), an existing test (`file:line`), `doc_classes/` text, or a §14 row. "It is obviously right" is not a source. |
| E2 | **Is it reachable through the public API?** | A probe or test that triggers it from GDScript (no `debug_*` hook that real code cannot call). Not reachable: report it as latent, do not "fix" it. |
| E3 | **Who else has the same shape?** | The `rg` you ran for siblings (other branches of the same `if`, the other selection modes, the twin setter on the other spawner, the laser twin of a bullet path) and the list it gave. Fix all of them or name the open ones. |
| E4 | **What pins the old behavior?** | `rg` of the tests for the function, property and several fragments of every message you touch. A pin that disagrees with your fix = STOP, ask (§0.13). |
| E5 | **Who writes and reads every value you now trust or cache?** | For a "this never changes" premise: every bound property can be set from a script at any time (`rg "set_<name>"` + ClassDB). For a stored snapshot: when does it go stale? |
| E6 | **What did the guard or early return change for every input class?** | A table of null, unresolved path, empty, same value, out of tree, freed, pooled, huge/NaN: what each did before and after. |

Then the usual gates: red test for the right reason (§2.4), mutation check
(§8.3), snapshot diff (§2.5), full suite, and for a hot path the benchmark.

**The cases this protocol comes from** (one campaign, October 2026; each
was committed as "red-first, proven"):

| # | What shipped | What broke | The rule that catches it |
|---|---|---|---|
| 1 | "A zero AtlasTexture region axis ignores the origin" (assumed) | Wrong: Godot keeps `region.position` (probed with `AtlasTexture.get_image()`); the reader baked pixels Godot never draws | E1: probe the engine, test against the engine's own output |
| 2 | An early return `if (node == get_movement_path_node()) return;` | `set_movement_path_node(null)` stopped clearing a path that resolved to nothing (both sides null) | E6: the null / unresolved row |
| 3 | "A Global Position never changes, so the retarget loop can sleep" | A script moving `laser_target_position` never reached lasers in flight | E5: every bound property is writable at runtime |
| 4 | The orbit-off stop on an empty pool, fixed in the shared-target branch | Random / Round Robin / Distribute took another branch and still skipped it | E3: every branch of the same function; a parametrized test over every mode |
| 5 | "Same-value writes keep the error latch" in 13 setters | ~40 other setters still re-armed: the behavior became inconsistent | E3 + a ClassDB sweep (`test_every_same_value_write_keeps_the_auto_fire_latch`) |
| 6 | The graze-exit sound placed at a position stored when the visit started | Stale: the target had moved; the exit belongs where it is now | E5: a stored snapshot goes stale |
| 7 | The same-value latch change itself | An existing test (`test_auto_fire_reports_a_misconfiguration_once`) pinned the opposite ("configuration touched: re-armed"); it passed only because its setter was not changed | E4: a pin that disagrees is a question for the user |
| 8 | A fix that compared targets through `orbit_target_identity` | Added an engine call per bullet per tick inside reach (hot path) | §0.5: read what a helper does before calling it per bullet |
| 9 | A mechanism replaced by a parameter | The old member stayed behind, unused | After replacing something: `rg` the old name, zero uses |

**Bug-hunt and audit campaigns.** Every claim in a report has a probe or
test output behind it: "found N bugs" counts only reproduced ones, "refuted"
only with the output that refutes it. Static review misses whole classes
that a brute-force probe finds in minutes: sweep extremes (every int and
float knob of every source at 1e9, 1e6, 1000, 0.001, with and without
Fill Inside, timed with `Time.get_ticks_msec()` through `tools/probe.py`).
That sweep found a pattern that froze for over 10 minutes (§10.4.7) that no
reviewer had seen.

## 3. Decision table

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

## 4. Playbooks

### 4.1 Fix a bug
1. Reproduce: smallest script or test that shows it (`tools/probe.py`),
   through the public API (§2.1 E2).
2. Find the cause in code; cite `file:line`. Look for siblings: the same
   mistake is often copied (e.g. velocity composed without the fall speed
   appeared in 8 setters) (§2.1 E3).
3. Answer E1, E4, E5 and E6 of §2.1 BEFORE writing the fix. If E1 has no
   source or E4 finds a pin that disagrees: ask the user.
4. Red test in the area's suite (assert the documented behavior, exact
   texts). Run: it fails for the right reason. When the expected behavior
   is Godot's, the test compares against Godot's own API, not a literal you
   derived.
5. Minimal fix; rebuild; the test passes; the full suite passes.
6. Snapshot diff: only the intended entries changed.
7. Commit: `Fix <thing>` + one line of why. Record the E1-E6 row for §19.

### 4.2 Pure refactor (behavior must not change)
1. `save before` on the current build.
2. Change one thing (e.g. extract a helper); keep every expression, cast and
   operation order: float results must stay bit-identical (`a/2.0f` and
   `a*0.5f` are equal; `0.0` vs `-0.0` after `x*0` is NOT; `Vector2(r(), r())`
   has unspecified evaluation order; `Transform2D(rot, pos)` + `set_scale`
   differs from the 4-argument constructor).
3. Build, `save after`, `diff before after` → `IDENTICAL`; run the area's
   suites; benchmark if the hot path moved.
4. The snapshot only covers what it exercises: if your refactor touches a
   path it does not reach (check by breaking it on purpose), add a snapshot
   section first and re-baseline at the OLD code: `git checkout <old> -- src/`,
   build, `save base`, `git checkout HEAD -- src/`, build.

### 4.3 Add or change a volley feature / property
Read §11 first. Then the checklist in §8.5. Per-bullet state lives in
parallel arrays sized per volley; if your array must reset on a new life,
add it where the others of its feature reset (bounce arrays: ONE list in
`visit_bounce_ledger`; rotation arrays: `visit_rotation_trio`). Per-bullet
work in the tick goes into the matching stage of `move_bullets` (§11.2).

### 4.4 Patterns: add a knob, a generator argument or a shape
See §10. A new knob = one table row; a new generator argument = one
signature row + a Params field (append at the END: positional GDScript calls
must keep working); a new shape = registry row + Params struct + signature
entry + `generate_<shape>2d` + dispatch + track case.

### 4.5 Performance change
`run_benchmarks.py --scenario <x>` before, change, rebuild, after; repeat a
surprising result. A/B against an old commit: §15.2. Never update the
baseline unless the change is accepted (say so in the commit).

### 4.6 Documentation
Bound API change → §17. Description text only → edit `doc_classes/*.xml`
directly (BBCode, escape `<` `>`), rebuild, regenerate: the diff must be
empty apart from escaping.

### 4.7 Formatting
`python3 tools/format_code.py <files or dirs>` after editing C++.
`--check` must pass before you finish. X-macro tables (`*.inc`) are not
formatted (rows are aligned by hand). Formatting-only commits go into
`.git-blame-ignore-revs` (`git config blame.ignoreRevsFile .git-blame-ignore-revs`).

## 5. Commits (user rule — overrides any tool or harness default)

- NEVER add `Co-Authored-By` lines, and never mention Claude, Anthropic, or
  any AI model/assistant anywhere in a commit (title, body, trailer).
- Title: imperative, short and descriptive, at most 50 characters
  (`Fix flower bullet count`, `Add spawner cadence tests`).
- Body: optional, at most 3 short lines saying what changed and why. No
  essays, no test counts, no file lists.
- Commit only when the user asks (or the approved plan says so); one commit
  per green step. Push only when asked; never force-push without approval.
- Stage files explicitly; never stage unrelated changes (e.g. the local
  benchmark logs under `test_project/benchmarks/log/`). New test files
  come with their `.uid` (run a headless `--import` if it is missing).

```sh
git add <the files you changed>
git commit -m "Fix flower bullet count" -m "FAN splits the amount over petals."
```

## 6. Never edit

- `SConstruct` (use `tools/*.py` / `setup.py`).
- `test_project/addons/gut/` (vendored GUT).
- `tools/config.local.json` (this computer's Godot paths; git-ignored, never in the committed
  `tools/config.json`).
- The structure of generated `doc_classes/*.xml` (description text only; §17).

## 7. Test harness

### 7.1 Running tests (only supported path)

```sh
python3 tools/run_tests.py                  # every suite, leak-checked
python3 tools/run_tests.py --suite volley    # substring/glob filter (repeatable)
python3 tools/run_tests.py --changed-only    # files plausibly affected by uncommitted changes
python3 tools/run_tests.py --fail-fast       # stop scheduling after the first red file
python3 tools/run_tests.py --list            # discover without running
python3 tools/run_tests.py --self-test       # canaries must report PASS (the harness can go green) + FAIL + LEAK + strict mismatch
python3 tools/run_tests.py --no-leaks        # faster, NOT green (skips the leak gate)
python3 tools/run_tests.py --report          # + test_project/test_results/summary.json (slowest first)
python3 tools/run_tests.py --full            # every failure message unclipped (all failing parameters)
python3 tools/run_tests.py --realtime        # real-time pacing (default: simulated time)
python3 tools/lint_tests.py                  # static test lint (run first by the runner; exit 3 = failed)
```

- Time is SIMULATED (`--fixed-fps 60`): every frame advances exactly 1/60 s
  as fast as the CPU allows. Frame-counted tests behave like real time.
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

### 7.5 Other Godot versions (the 4.5+ matrix)

The plugin targets the 4.5 API (`compatibility_minimum = "4.5"`): one build
runs on every later version. To run the suites on another official build, use
a throwaway git worktree (an older or newer editor rewrites `project.godot`,
`.import` and `.uid` files on import): `git worktree add --detach <dir> HEAD`,
copy `test_project/addons/blastbullets2d/` (minus untracked junk) into it,
swap `test_project/addons/gut/` for the GUT release of that Godot (§31.2:
9.6.1 for 4.6, 9.5.0 for 4.5 with an `is_push_warning()` shim), drop
`.godot/`, `--import` once, then `GODOT_BIN=<binary> python3 tools/run_tests.py`
(+ `--self-test`, `run_editor_smoke.py`, `run_release_tests.py --no-build`).
Official binaries: `gh release download <tag> -R godotengine/godot-builds`.
Last run (2026-12-29): 4.6.3, 4.7.2, 4.8 all green (317 files / 3833 tests,
also with `BLAST_COLLISION_CULLING=1`, self-test, editor smoke, release library); 4.5.2 green except the two
files GUT 9.5 itself fails (§31.2). Version-dependent engine facts are tested
against the running engine's own answer (`AtlasTexture.get_size()`,
`Engine.get_version_info().hex`), never a hard-coded rule of one version.

## 8. Writing tests

### 8.1 Doctrine (`test_project/tests/common/blast_test.gd`)

- Builders: `quick_volley()`, `make_spawner()` (shooting + homing OFF
  before it enters the tree), `make_preview_spawner()`, graze:
  `make_graze_target(pos, group)`, `graze_volley(transforms, speed)`,
  `step_factory(n, delta)`, `H.make_graze_zone(radii, group)`,
  `H.record_graze(emitter)` + `H.graze_kinds(log)`, `mouse_to(pos)`,
  `handle_events(emitter)` (empty handlers on its hit / graze / expiry
  signals, for tests whose subject is not the handler: unhandled events warn), `H`
  (`blast_test_helpers.gd`: `make_volley_data`, `make_still_data`,
  `make_speed`, `make_rotation`, `make_effect_layer`, `make_flat_curve`,
  ...), `make_wall/make_area/make_probe_scene/add` (autofreed).
- Frames: `await idle(n)` (idle frame: structural factory calls allowed) vs
  `await physics(n)` (INSIDE the physics step: structural calls rejected;
  call `idle()` first). NEVER GUT's `wait_*_frames` (resumes after n+1
  frames, skews every count).
- Pin errors RIGHT AFTER the hostile call: `expect_error_sequence(["exact
  text", ...])` (exact count + order + wording; preferred),
  `expect_error(text)`, `expect_errors_containing(text, N)` (EXACTLY N),
  `expect_no_errors()` (mid-test checkpoint), `expect_warning_sequence`
  (same contract for warnings). End-of-test lumps hide bugs.
- `Array(...)`-wrap engine arrays before `assert_eq` against literals.
- Headless rendering: the dummy RenderingServer stores multimesh buffers but
  `get_instance_transform_2d()` returns identity — decode `multimesh.buffer`
  (one bullet's change is in it after the sweep, or a frame later outside one)
  (`volley/test_volley_render_buffers.gd`).

### 8.2 Checklist for a good test

- Name: `test_<behavior>_<expectation>`.
- One behavior per test; shared builders over local setup; no magic numbers
  without a comment (frame budgets, tolerances, layer values).
- Time budgets measure work, not the wall: `work_msec()` / `work_usec()` (the
  main thread's CPU time on Linux) against `time_budget_ms(ms)`; wall-clock
  budgets failed at random (1 full run in 8) while the machine was busy.
- Determinism: no wall-clock sleeps; frame counts with margins (early-break
  loops `for i in N: await physics(); if cond: break`); `seed()` any
  randomness you assert on.
- Each `push_error`/`push_warning` gets an expect with the EXACT text.
- New API surface: `has_method` bind check + happy path + reject-and-keep +
  OOB + pool-reuse neutrality (spawn → pool → respawn, no state leaks).
- Prefer GENERIC tests that walk `get_property_list()` / `get_method_list()`
  / `ClassDB.class_get_method_list()` so future additions are covered
  automatically (range contract sweep, bake invalidation sweep, subgroup
  lock, visibility sweep, every-generator wording sweep).
- Invariants beat examples: "the next tick moves the bullet by exactly
  (reported velocity + g dt) dt" catches every composition bug at once.

### 8.3 Mutation check (prove a test is real)

Copy the source file to a scratch location, break the fix on purpose (old
wording back, `if (false && ...)`), rebuild, run the suite: it must FAIL on
exactly the tests you expect. Restore the copy, rebuild, run again (green).

### 8.4 New suite template (copy, rename, list in `tests/README.md`)

```gdscript
extends BlastTest
## <One paragraph: the contract this file pins.>


func test_<behavior>_<expectation>() -> void:
	var sp := make_spawner(H.make_volley_data(4, 0.0, 30.0), BulletSpawner2D.PATTERN_FROM_HELPER_RING, 4)
	watch_signals(sp)
	sp.helper_ring_radius = 80.0
	var pts: Array = sp.collect_spawn_transforms()
	assert_eq(pts.size(), 4, "exact count")
	sp.helper_ring_radius = NAN
	expect_error_sequence(["helper_ring_radius must be finite"]) # exact text, right after the call
	assert_true(sp.shoot_once(), "fires")
	for i in 30: # early-break wait, never a fixed long wait
		await idle(1)
		if get_signal_emit_count(sp, "volley_fired") > 0:
			break
	assert_signal_emit_count(sp, "volley_fired", 1, "exactly once")
```

### 8.5 New-feature checklist (do all of these)

1. Bind check (`has_method`) + happy-path test.
2. Setter reject-and-keep: NaN/Inf/OOB/negative/inverted, old value kept,
   exact error text pinned.
3. Inspector: right group/subgroup (§16), per-mode visibility, gating
   setters call `notify_property_list_changed()`, hint strings byte-exact,
   serialized enums locked.
4. Pattern geometry? The setter calls `on_pattern_changed()` (§13).
5. Pool-reuse neutrality + no-dangling (automatic via `after_each`, but add
   explicit state assertions).
6. Signals: emission counts incl. negative cases; liveness check after
   every emit (§12.4).
7. `doc_classes/<Class>.xml` (§17), `tests/README.md` entry (lint R6).
8. Hot path touched? Benchmark before/after (§15).

### 8.6 GUT reference

(See also §8.8 for merging suites.)

- Discovery: `.gutconfig.json` points at `res://tests/`; files named
  `test_*.gd`, extending `BlastTest`. Each file runs in its OWN Godot process.
- Lifecycle: `before_all` / `before_each` / `after_each` / `after_all`.
  `BlastTest.before_all` turns the spawner cache verifier ON (§13);
  `before_each` builds a fresh `factory`; override with `await super()` first.
- Asserts: `assert_eq/ne`, `assert_almost_eq/ne`, `assert_gt/gte/lt/lte`,
  `assert_true/false`, `assert_between`, `assert_has`, `assert_has_method`,
  `assert_null/not_null`, `assert_freed/not_freed`, `assert_no_new_orphans`,
  `assert_string_contains`, `assert_connected`, `assert_has_signal`,
  `assert_is/typeof`, `assert_eq_deep`. Prefer the typed assert matching the
  comparison (failure output shows got/expected).
- Signals: `watch_signals(obj)`, `assert_signal_emit_count(obj, name, n)`,
  `assert_signal_emitted_with_parameters`, `get_signal_emit_count`,
  `get_signal_parameters`. Use COUNTS for exactly-once contracts.
- Parameters: `func test_x(i: int = use_parameters([...]))` runs once per
  value with full before/after_each isolation; this GUT version reports them
  under one `<parameterized>` case.
- Doubles (`double`/`spy`/`stub`): available, unused so far.
- Strict errors: any `push_error`/engine error not claimed by an `expect_*`
  fails the test; `BlastTest.after_each` adds the same for plugin warnings.

### 8.7 Integration tests, scenes and feature mixing

- Harness pattern: `make_spawner(data, source, n)` + `make_wall(pos)` /
  `make_area` on known layers + `watch_signals` on factory/spawner/volley.
  `make_wall` defaults to layer value 4 (matches `H.make_*_data` masks); the
  bounce suite uses its own convention (bounce wall 8, plain 16).
- A spawner added to the tree auto-fires: use `make_spawner()` or
  `set_shooting_enabled(false)` BEFORE `add()`.
- Scene tests: author a `.tscn` under `test_project/tests/scenes/` and
  `load().instantiate()` it (`integration/test_scene_moving_turret.gd`); this
  also locks serialization (property names + enum ids survive load).
- Physics tests need REAL frames: spawn → `await physics(k)` with
  early-break; assert counts, signals AND finiteness.
- Re-entrancy: `integration/test_reentrant_frees.gd` frees things inside
  every signal handler.
- Chaos: `integration/test_chaos_fuzz.gd` runs a seeded battlefield (up to 8
  spawners sharing flock/graze/sound/split Resources, real physics, frees,
  reparents, resets, pickups, live edits, handlers acting inside the sweep)
  and demands zero errors, balanced books, finite bullets and a clean
  MixLedger (§25) after every step. A failure names its seed: rerun it alone with `CHAOS_SEEDS=<seed>,`,
  bisect with `CHAOS_SKIP=<op ids>` / `CHAOS_SKIP_HANDLERS=1`, soak with
  `CHAOS_SEEDS=200`. New operations go into `_operate` (idle point) or
  `_handler` (inside the sweep: only what is legal there). In DEBUG builds
  Godot refuses `free()` on an object that is emitting, so a plain handler
  `queue_free()`s the emitter; the run also takes the RELEASE path through
  `BulletFactory2D.debug_free_like_release` (§12.4, emit guard).
- API storm: `integration/test_api_storm.gd` sets random properties of and
  calls random methods on every plugin class (ClassDB-driven: new API joins by
  itself) while a battle runs, also from inside every signal, with values from
  ordinary to NaN / 1e30 / freed nodes, then checks books, finiteness, engine
  errors, time per step and that a reset leaves a factory as good as new.
  `STORM_SEEDS=<n>` / `STORM_FROM` / `STORM_ONLY` / `STORM_STEPS` soak it, one
  seed per process finds more (a crash ends only its own); `STORM_LOG=<file>`
  names the call that crashed. Its first find: `BulletPickupData2D.value`
  holding a freed node crashed `get_volley_data`.
- Feature crosses: combine 2–4 systems; assert each system's signature, full
  finiteness and pool-reuse neutrality. Pairwise beats exhaustive.
- Preview tests: `make_preview_spawner`, `await idle(6)` for rebuilds,
  `debug_check_layer_coincidence(tol)`, `debug_get_preview_stats()`
  (spin/move keep `rebuilds`/`*_draws` flat).
- Spawner-owned vs factory-owned routing: connect BOTH signal sets and
  assert the silent side stayed silent.
- Gameplay soak: `integration/test_gameplay_soak.gd` plays a scripted game
  (packed-scene enemies dying inside hit handlers, a boss whose spawners
  are freed inside one, hit-stop, pauses, bombs, pickups, splits, emitters,
  a laser) and checks per frame what a game expects (exact ballistic motion,
  frozen bullets, hits within reach, shots on `collect_spawn_transforms()`,
  the game's own data untouched) and that EVERY cycle plays like the first
  (grazes, hits, kills per cycle) with memory flat to one object after the
  pools are emptied. `SOAK_MINUTES=<n>`, `SOAK_SEED=<n>`, `SOAK_SKIP=<parts>`
  (bisect). It found the split template that emptied the game's spawn data
  and the template cache that kept freed data alive: whole-run totals and
  a loose memory band had both hidden them.

### 8.8 Merging suites and shared helpers

- One contract, one suite: before adding a file, find the suite that pins
  the contract (`tests/README.md`) and add the test there. A suite is split
  only by lifecycle needs (a `before_each` the other tests must not get).
- Shared test helpers live in `common/blast_test.gd` (`step_factory`,
  `origins`, `min_pair_distance`, `broken_bullets`, the builders) and
  `common/blast_test_helpers.gd` (`H.*` data builders); a private copy of
  one is a merge to do.
- To merge suites: `python3 tools/test_inventory.py save before.json`,
  merge (lifecycle overrides must not clash; a helper with the same name
  but another body gets a descriptive name), move the README entries,
  `save after.json`, `diff before.json after.json` (no MISSING, no FEWER
  ASSERTS), full suite green. The October 2026 merge took 210 files to 191
  with every test and assert kept.

## 9. Searching and reading

```sh
rg --files test_project/tests -g 'test_*.gd'      # suite inventory (-g globs the BASENAME)
rg -n "push_error|emit_signal" src/bullet_volley/   # fail-loud sites (pin exact text in tests)
rg -n "^func test_" test_project/tests/volley/test_volley_bounce.gd
rg -n 'BulletSpawner2D::shoot_once' src/           # where a method lives (files are split, §11/§12)
rg -n "PATTERN_ARGS_ring" src/patterns/            # a generator's signature row
```

- Big files: read the region you need (`Read` with offset/limit); never edit
  a file you have not read.
- Includes are root-relative (`"data/..."`). New `.cpp` files under `src/`
  are picked up automatically (recursive glob).

## 10. Pattern module (`src/patterns/`, class `BulletPatterns2D`)

### 10.1 File map

| File | Holds |
|---|---|
| `patterns_shapes.cpp` | direct-placement generators: grid, fan, spiral, line, aimed, rain, scatter, star polygon, multi/counter spiral (one `arm_spirals2d` core + `spiral_facing2d`), cross, wave, waterfall, lattice, corridor |
| `patterns_curves.cpp` | loop generators: ring, flower, ellipse, star, heart, rose, lissajous, circle (`dense_curve_loop2d` = dense sweep → even resample → fill outline) |
| `patterns_polygons.cpp` | rectangle, polygon, triangle, trapezoid, diamond; corner builders, `build_symmetric_polygon_loop`, `layout_polygon_corners2d`, `stack_at_marker2d` |
| `patterns_edges.cpp`, `patterns_polyline.cpp` | edge from points / image edges; polyline (and the spawner Path2D layout) |
| `pattern_layout2d.cpp` | the outline layout engine `layout_outline_slots` (On Outline / Layers / Fill Inside), resamplers, generator head checks (`pattern_check_amount`, `pattern_check_marker`, `pattern_check_corner_layout`, `danmaku_validate_head`), layer helpers |
| `pattern_preview_tracks2d.cpp` | `helper_sample_outline_*`: the curve each pattern's bullets sit on |
| `pattern_signatures2d.inc` | ONE row per argument of every `helper_generate_transforms_*` (§10.2) |
| `bullet_patterns2d_bindings.cpp` | the generated wrappers + every bind (one line each) |
| `bullet_patterns2d.hpp`, `pattern_params2d.hpp` | class + enums; the `<Shape>Params2D` structs (defaults = GDScript defaults) |
| `pattern_knobs2d.hpp`, `pattern_knob_table2d.inc`, `pattern_knob_checks2d.hpp` | spawner knobs, the knob table (§10.3), its value checks + shared array validators |
| `pattern_dispatch2d.cpp`, `pattern_track_dispatch2d.cpp` | per source: knobs → Params → `generate_<shape>2d`; knobs → preview track |
| `shape_burst2d.*` | `ShapeBurst2D`: turns every slot along its line from the pattern's middle and hands out its share of the speed (distance / farthest distance), so the pattern grows or shrinks as one shape |
| `pattern_gating2d.cpp`, `pattern_presets2d.cpp`, `pattern_registry2d.cpp` | inspector gating, presets, ONE registry table (ids, names, prefixes, capabilities; `get_shapes()`) |
| `pattern_generate2d.cpp` | `BulletPatterns2D.generate(shape, amount, marker, params)` (writes knobs by name through the same table and checks) |
| `pattern_bake_cache2d.*`, `pattern_pose2d.*` | the spawner bake cache (§13) |
| `pattern_debug2d.cpp` | outline debug inspectors used by tests |
| `patterns_internal.hpp`, `pattern_curves2d.hpp` | shared declarations and formulas used by a generator AND its track |

The module never touches the scene tree: the spawner resolves children /
aimed target / Path2D curve into `PatternInputs2D`
(`bullet_spawner2d_patterns.cpp`, `generate_raw_pattern`).

### 10.2 Generators and the signature table

Every generator is a native core `generate_<shape>2d(amount, marker, const
<Shape>Params2D &p)` returning `PatternSlots2D` (std::vector, no Variant per
bullet). Inside, inputs read as `p.<field>`; the function names itself once
and rejects input in a fixed order (`patterns_shapes.cpp`, grid):
```cpp
const char *caller = "helper_generate_transforms_grid";
PATTERN_REQUIRE(pattern_check_amount(caller, transforms_amount));       // "<caller>: transforms_amount must be between 0 and 20000." (the limit: §10.4)
PATTERN_REJECT_IF(!Math::is_finite(p.jitter) || p.jitter < 0.0, "jitter must be a finite number >= 0."); // pushes "<caller>: <tail>", returns {}
PATTERN_REQUIRE(pattern_check_marker(caller, marker_transform, false)); // finite marker (true = also invertible)
```
Shortcuts: `danmaku_validate_head(caller, amount, marker)` = amount + finite
invertible marker; `pattern_check_corner_layout(caller, p.corner,
p.outline.layer_layout)` = the six polygon corner checks in pinned order.
Check ORDER is part of the contract (only the first failing check reports).

`pattern_signatures2d.inc` describes the GDScript wrapper of each generator:
```
#define PATTERN_ARGS_heart(REQ, OPT) \
	OPT(real_t, size, 150.0, size) \
	OPT(real_t, base_rotation, 0.0, base_rotation) \
	OPT(bool, face_outward, true, face_outward) \
	OPT(real_t, facing_offset_degrees, 0.0, facing_offset_degrees) \
	PATTERN_OUTLINE_HEAD(REQ, OPT) \
	OPT(int, layer_layout, 1, outline.layer_layout)
PATTERN_GENERATOR(heart, HeartParams2D)
```
`REQ(type, name, field)` / `OPT(type, name, default_literal, field)`; field
is the Params path (`outline.`/`corner.` for the shared layout structs).
The table expands into the header declarations (with C++ defaults), the
wrapper bodies and the binds (D_METHOD names + DEFVALs). Rules: exact C++
types (enum types feed the doc's `enum=`, real_t vs double is visible);
defaults are LITERALS (never `Params{}.x`: real_t is float, so 0.3 would
become 0.30000001 in the bound default); new arguments go at the END of an
entry (positional calls); the Params struct default must match the row.

### 10.3 Spawner knobs (`pattern_knob_table2d.inc`)

ONE row per spawner "Patterns" property in inspector (and `.tscn`)
order, expanded into the spawner getters/setters (validation via
`pattern_knob_checks2d.hpp`, message "BulletSpawner2D: <knob> <text>,
keeping the old value."), their declarations and binds, and the by-name
writer of `generate()`. New knob = field in `PatternKnobs2D` + one
`PATTERN_KNOB` row. `PATTERN_PROPERTY` rows (node paths, arrays, enum-typed
Path2D knobs, spawner settings) keep hand-written accessors in
`bullet_spawner2d_pattern_properties.cpp`. The dispatch copies knobs into
Params; the shared layouts come from `outline_layout()` / `corner_layout()`.

New shape = registry row (next free id) + knobs + table rows + Params
struct + signature entry + `generate_<shape>2d` + a dispatch and a track
case; gating follows its prefix.

### 10.4 Invariants every generator keeps

Pinned by `spawner/test_spawner_pattern_counts.gd`,
`test_spawner_pattern_bake.gd`, `test_spawner_preview_coincidence.gd`,
`test_spawner_preview_track_coincidence.gd`, `patterns/test_patterns_gating.gd`,
`factory/test_factory_helper_edges.gd`:
1. Exactly `helper_bullets_amount` transforms (On Outline, Layers, Fill
   Inside; gaps redistribute, overflow shrinks spacing).
2. No two bullets closer than 0.5 px. Closed curves sweep exactly once
   (watch retraces: odd roses, shared-factor Lissajous, multi-revolution
   spirographs); self-crossing curves use `resample_loop_even_distinct`.
3. Pure function of its inputs (the bake cache relies on it; random
   patterns take a seed; seed 0 = a fresh seed from the clock, so tests and
   snapshots always set one).
4. The preview track draws the curve the bullets sit on, for EVERY source
   (dots within 1.5 px x pattern_scale). Formulas both sides need live in
   `patterns_internal.hpp` / `pattern_curves2d.hpp`.
5. Every bad input fails loud once with exact wording; amount errors read
   "<fn>: transforms_amount must be between 0 and 20000." for every shape
   generator (polyline keeps its pinned "must be in 0..20000."). The number
   is the developer-set limit `BulletPatterns2D.max_bullets_per_pattern`
   (project setting `blastbullets2d/patterns/max_bullets_per_pattern`,
   default 20000; `pattern_max_bullets()` in `pattern_inputs2d.hpp`, never a
   constant). The same limit bounds every volley (`validate_spawn_data_fields`:
   `spawn_volley`, the spawner's span path, `populate_bullets_pool`). Why 20000: a volley is ONE physics area with a shape per
   bullet and Godot's broadphase BVH hitches for seconds on thousands of
   clustered shapes and aborts the game past ~35k (measured on 4.7.2; spread
   out, 100k works). Several volleys stacked on one thin curve abort it too
   (three 20000-bullet rings of 150 px, 0.05 px apart, joining in one frame;
   ten 10000-bullet rings; a 96k spread-out stress runs fine): an engine limit
   no per-volley cap can prevent, documented on `set_max_bullets_per_pattern`.
   Tests reset the limit in `BlastTest.before_each`.
6. Fill Inside never searches forever: `fill_spacing_that_fits` answers an
   impossible `fill_margin` at once (`fill_margin_unreachable`), floors the
   refinement at `helper_outline_fill_min_spacing` (default 0.5, also at 1/1000
   of the shape so a scan stays ~1M cells) and tests cells through a segment
   grid. Taking it away brings back 20-100 s freezes (the editor preview runs it).
7. No knob makes a loop run longer than the bullets need: a count knob that
   sizes a loop (petals, points, vertices, gaps, grid cells) is bounded by
   `pattern_max_bullets()` (a `>= 1` check alone let 2e9 FAN petals freeze for
   6 s). Helpers over point clouds stay O(n log n): `outline_build_boundary`
   once sorted by insertion with `atan2` in the inner loop, and a Fill Inside
   flower of 20000 petals (17 silhouette points each) ran past the 10-minute test timeout.
   Pinned by `factory/test_factory_helper_edges.gd`; the extreme-knob sweep
   in §2.1 is how to check a new generator.

Not merged on purpose: the six arc-length resamplers (precision and
threshold differences change bits).

## 11. Volley (`src/bullet_volley/`, class `BulletVolley2D`)

One volley = one spawn call = N bullets in one MultiMesh + one physics area.
Per-bullet state is struct-of-arrays (`all_cached_*`, `all_bounce_*`, ...).

### 11.1 File map

```
bullet_volley2d.hpp            the class: fields grouped per feature + declarations
bullet_volley2d_internal.hpp   inline helpers shared by several volley TUs
bullet_volley2d.cpp            lifecycle: spawn, enable_volley (pool reuse), begin/release life, enable/disable/clear bullet
bullet_volley2d_tick.cpp       tick() + move_bullets (THE per-bullet loop) and its stages (hot path)
bullet_volley2d_render.cpp     physics interpolation pass
bullet_volley2d_setup.cpp      MultiMesh/buffer setup (one set_buffer per spawn)
bullet_volley2d_collision.cpp  area + ONE shared shape, intake, dedup, paused-overlap park/replay, drain
bullet_volley2d_{bounce,homing,orbit,motion,curves,wobble,gravity,lifetime,timers,attachments,
                 effects,animation,teleport,area,pickups,debug,bindings}.cpp   one feature each
                                 (area: circle/rect queries + clears, cull_outside_bounds)
bullet_volley2d_graze.cpp      graze arming, per-tick zone snapshot (prepare_graze_tick), live dispatch (§20)
bullet_volley2d_flock.cpp      flock arming (flock_set_config = THE choke point), join/leave/get, readouts (§23)
bullet_volley2d_colors.cpp     per-bullet colors: the 12-float MultiMesh format, seeding, get/set color API (§29)
bullet_volley2d_look.cpp       what a dressed volley hands the shader per tick, its bursts and afterglow, set_look (§38)
bullet_volley2d_formation.cpp  the bullets' seats in a BulletFormation2D: hold, launch, release, wake; the script API (§35)
bullet_volley2d_zone.cpp       the bullets' side of BulletZone2D: which met a zone, turning one back, field forces (§36)
bullet_volley2d_escort.cpp     escorts: joining a leader, leaving it, the signals and the script API (§39)
bullet_volley2d_combat.cpp     what its bullets do to whom they hit, explode_bullet, all_bullets_explode (§42)
bullet_volley2d_emitter.cpp    emitter arming (emitter_arm = THE choke point), the timer pass, emitter_set (§28)
bullet_volley2d_describe.cpp   what the debugger asks a volley: hitboxes, lines, one bullet in words (§41)
bullet_volley2d_readouts.cpp   script readouts (live count/indexes, life age, split/bounce/emitter per bullet, scale-in, pickup data)
homing_target_deque.hpp        per-bullet/shared target queue (RingDeque2D: allocates nothing while empty)
```

### 11.2 The tick (`bullet_volley2d_tick.cpp`)

`tick()`: drain collisions (impact pose) → `prepare_graze_tick` (armed
volleys) → `move_bullets` → homing reached events → graze events →
animation finished → lifetime. `move_bullets` computes a
`const MoveTick2D t` once (hoisted flags, shared curve samples, pattern
length, lock snapshot, `core_limit` = the size every always-sized array
covers) and reuses ONE `BulletStep2D b` scratch for all bullets
(`b.begin(i, ...)` resets only what each bullet must start from). Per
bullet, in order:
`step_homing` (own deque wins, shared is the fallback) → `step_flock`
(turn toward the factory pass's steering vector; §23) →
`step_direction_curves` → `step_wobble` → `step_rotation` (+ adjust
direction, bounce visual) → velocity refresh → `step_pattern_and_forces`
(pattern, wind, gravity) → `step_orbit` → `step_place` (transform, shape,
attachment, trail, reached test) → `step_graze` (only while a zone has a
live target; §20) → `step_speed` (next tick's speed).
A bullet a formation holds (§35) skips every steering stage: `step_held` ->
`step_place` -> `step_graze`; `step_launched` counts a launched one's way back.
The loop is compiled twice (`move_all`): a volley that nothing steers, spins,
holds or pushes (`MoveTick2D::flies_straight`) runs only place, graze and speed.
A new stage must be part of that test, or it never runs for a plain volley.
`given_curves` / `given_patterns` / `given_attachments` say whether any bullet of
this life ever got one (`debug_check_invariants` finds a write that forgot them).
All stages are `_ALWAYS_INLINE_` in this TU: keep per-bullet code in ONE
translation unit; a `_ALWAYS_INLINE_` helper called from another file links
but fails at extension LOAD time (CRASH) — move its definition to
`bullet_volley2d_internal.hpp`.

### 11.3 Shared helpers (use them; do not re-implement)

| Helper | Use |
|---|---|
| `for_range` / `collect_range<Arr>` | every `all_bullets_*` method: one range validation, then per bullet |
| `validate_bullet_index(i, fn)` | per-bullet entry check (loud); guarantees `0 <= i < amount_bullets` |
| `reject_pooled_handle(fn)` | a pooled volley is a stale handle: refuse writes (frozen bullets accept them) |
| `refresh_cached_velocity(i)` | the documented composition: direction x speed + inherited + fall speed |
| `present_bullet_transform(i, delta)` | push a changed cached transform to shape, MultiMesh, attachment, interpolation |
| `teleport_bullet_to(i, origin, delta)` | the shared teleport body |
| `visit_bounce_ledger(f)` / `visit_rotation_trio(f)` | the ONE list of those per-bullet arrays |
| `homing_drop_own_targets(i)` / `homing_resync_count(i)` | per-bullet homing counter bookkeeping |
| `bullet_homing_push` / `shared_homing_push` | counted pushes (a rejected push is never counted) |
| `orbit_keep_lock_across_replace_for_bullet` | single routing point for a front change |
| `direction_curve_owns_direction(i)` | direction setters refuse (one warning) while a direction curve steers |
| `sample_volley_curve(curve, use_unit, fallback)` | a curve at the volley clock |
| `apply_direction_axis2d` | one direction-curve channel (x or y) |
| `write_multimesh_transform2d` | the 8-float MultiMesh layout |
| `area_ready_or_error(fn)` | area accessors on a never-spawned volley |

### 11.4 Life states and pooling

ACTIVE → last bullet out → POOLED (auto pooling on: `release_life` drops
attachments, homing, orbit, timers, records, the volley's own connections,
owner, user Resources, groups, metadata; the handle is stale and
`enable_bullet` refuses it) or PARKED (auto pooling off: frozen, still owned,
wakeable). `begin_life` is the single new-life path (one generation bump =
`get_life_id`). `disable_bullet` FREEZES (state kept; `reset_state` /
`bullet_reset_state` clear ledgers); active-only timers hold while parked.

### 11.5 Per-bullet data model

Entry `i` drives bullet `i`; per-bullet (valid) > shared (valid) > default;
explicit all-zero = intent; tile checkboxes wrap short arrays. Curves:
clear FREEZES the last sample (pinned).

## 12. Factory, spawner, signals, pooling

### 12.1 Map

```
src/
  register_types.cpp                      class registration
  factory/bullet_factory2d.cpp            lifecycle, containers/debugger, interpolation, tick/render sweeps
  factory/bullet_factory2d_spawn.cpp      request validation, spawn_volley(+_span), pool pre-population
  factory/bullet_factory2d_structural.cpp reset/free_*/clear_*, *_deferred queue, bookkeeping
  factory/bullet_factory2d_effects.cpp    factory-owned one-shot effects
  factory/bullet_factory2d_world.cpp      time_scale, despawn bounds (+ preview layer), area clears/counts + bullets_cleared
  factory/bullet_factory2d_pickups.cpp    bullets -> pickups conversion engine (§22.3)
  factory/bullet_factory2d_stats.cpp      frame stats, monitors, debug_*
  factory/bullet_factory2d_debugger.cpp   the Debugger group, making the debugger, telling it what happens to bullets (§41)
  factory/bullet_factory2d_graze.cpp      graze debug readouts (the factory's detector lives in it)
  factory/graze_detector2d.cpp            GrazeDetector2D: graze target lists (stable slots, scans on the update interval, x-sorted slab order)
  factory/bullet_factory2d_flock.cpp      the per-sweep flock pass over the volley snapshot + debug_get_flock_stats (§23)
  factory/bullet_factory2d_clash.cpp      the clash pass (bullets against bullets and beams) + debug_get_clash_stats (§33)
  factory/flock_solver2d.cpp              FlockSolver2D: gather, exact spatial hash grid, one steering vector per bullet; FlockConfig2D, FlockView2D
  factory/bullet_factory2d_formation.cpp  the formation pass (after the flock pass), its signals after the volleys, bind / release (§35)
  factory/bullet_factory2d_escort.cpp     leaders tick before their escorts; who escorts whom (§39)
  factory/bullet_factory2d_zone.cpp       the zone pass: fields before the volleys move, the answers after them, pulses (§36)
  formation/   BulletFormation2D (the node), FormationState2D (who has which slot), formation_layout2d (where the slots are), formation_properties2d.inc (§35)
  turret/      BulletTurret2D (the node), turret_math2d (lead, arc), turret_properties2d.inc (§37)
  look/        BulletLook2D and its layers (resources), the shader, LookRenderer2D (what a factory draws through looks) (§38)
  escort/      BulletEscort2D (the settings), escort_ride2d (a volley's escorts as plain data, the math of their places), escort_properties2d.inc (§39)
  ysort/       YSortStage2D (the rows and who hangs in them), y_sort_cuts2d (where a line crosses rows) (§40)
  factory/bullet_factory2d_ysort.cpp      the Y-Sorting group, the sorted node, one drawing per frame (§40)
  factory/bullet_factory2d_warm_up.cpp    warm_up: looks, shaders and frames ready before the first shot (§38); factory/warm_up2d.* what there is to do
  combat/      BulletHurtbox2D (the node), BulletStatus2D, BulletExplosion2D, HitPayload2D (what a hit does) (§42)
  factory/bullet_factory2d_combat.cpp     explosions, statuses on any node, the shaking camera (§42)
  zone/        BulletZone2D (the node), zone_shape2d (exact geometry), zone_look2d (the plain data of a pass), zone_properties2d.inc (§36)
  factory/living_list2d.hpp               LivingList2D: the volleys / lasers in a life, the first fired in front (§12.2)
  factory/bullet_crowd2d.*                BulletCrowd2D: physics queries that see past the plugin's own bullets (§14)
  factory/collision_cull2d.*              CollisionCull2D: bullets with nothing to hit nearby leave the broadphase (§34)
  factory/bullet_factory2d_lasers.cpp     spawn_laser(+_span), the laser list and pool, tick_lasers, redraws, clears (§27)
  factory/bullet_factory2d_emitter.cpp    the emitter-bullet queue and flush_emits (§28); factory/emit_queue2d.hpp its plain data
  factory/bullet_factory2d_bindings.cpp   _bind_methods
  bullet_spawner/pattern_spawner2d.hpp    PatternSpawner2D (abstract base: WHERE/WHEN to fire); the hooks a spawner type implements (shot_preflight/shot_prepare/fire_shot, process_owned, restart_owned_clocks, ...)
  bullet_spawner/pattern_spawner2d.cpp    wiring, cadence, spin, bursts/telegraph, pattern lists, the shoot_once skeleton, lifecycle
  bullet_spawner/pattern_spawner2d_pattern_properties.cpp  hand-written pattern accessors + presets
  bullet_spawner/pattern_spawner2d_patterns.cpp   scene inputs -> generate_raw, bake cache use
  bullet_spawner/pattern_spawner2d_preview.cpp    preview snapshot/rebuild, pose, debug_* geometry
  bullet_spawner/pattern_preview_draw2d.*         PatternPreviewDraw2D: one preview layer (dots or arrows) as a canvas item under the generator's item
  bullet_spawner/pattern_spawner2d_movement.cpp   Path2D movement, teleport
  bullet_spawner/pattern_spawner2d_randomization.cpp  placement rolls (scale/rotation/position), timing ranges
  bullet_spawner/pattern_spawner2d_graze.cpp      Graze group: target sources + detector, refresh/resolve_graze_targets, ring preview (a canvas item; `debugger/graze_preview_layer2d.hpp` holds its plain ring data)
  bullet_spawner/pattern_spawner2d_sound.cpp      Sound group: entries + listener sources, On Shot / On Telegraph
  bullet_spawner/pattern_spawner2d_bindings.cpp   the base's _bind_methods + _validate_property
  bullet_spawner/bullet_spawner2d.hpp     BulletSpawner2D: what a shot fires as bullets
  bullet_spawner/bullet_spawner2d.cpp     shot hooks (spawn data, fire_shot), graze/sound arming + live re-arm, speed roll, lifecycle hooks
  bullet_spawner/bullet_spawner2d_homing.cpp     homing/orbiting, target resolution, live steering, orphan policy, live-volley API
  bullet_spawner/bullet_spawner2d_flock.cpp      Flocking group: flock_enabled/flock/flock_scope, the shared FlockConfig2D, arming at shot
  bullet_spawner/bullet_spawner2d_formation.cpp  Formation group: formation_path, formation_fill_only, "formation_full" (§35)
  bullet_spawner/bullet_spawner2d_split.cpp      Splitting group
  bullet_spawner/bullet_spawner2d_bindings.cpp   the bullet groups' _bind_methods + _validate_property
  bullet_spawner/bullet_spawner2d_modifiers.cpp  the modifiers list (BulletModifiers2D): sum, size (list, pattern and trigger part: data/shot_modifiers2d.*, take_shot_modifiers)
  bullet_spawner/laser_spawner2d_modifiers.cpp   the same for lasers (LaserModifiers2D)
  bullet_spawner/bullet_spawner2d_shape_burst.cpp  Shape Burst group: the `arrange_slots` hook (shot, readout and preview) + the speed shares at the shot
  bullet_spawner/bullet_spawner2d_colors.cpp     Bullet Colors group (colors handed to spawn_volley_span next to the transforms)
  bullet_spawner/bullet_spawner2d_emitter.cpp    Emitter Bullets group (the shared EmitterConfig2D, cycle refusal)
  bullet_spawner/bullet_spawner2d_escort.cpp     Escorts group: the second spawner's pattern around every bullet of a shot (`collect_shot`, `on_shot_fired`), the refusal of a way back (§39)
  bullet_spawner/bullet_spawner2d_live.cpp       apply_to_live_volleys(LiveVolleyGroup flags), home/aim/speed of live volleys
  bullet_spawner/laser_spawner2d.*               LaserSpawner2D: Lasers + Laser Targeting groups, laser arming, orphan policy (§27)
  laser/       LaserVolley2D (laser_volley2d.cpp lifecycle + API, _tick.cpp phases/geometry/walls/contacts/graze/sound, _render.cpp draw + interpolation)
  data/        inspector Resources: BulletVolleyData2D, BulletSpeed/Rotation/Curves/Wobble/EffectLayerData2D, GrazeZone2D, BulletFlock2D,
               BulletSoundData2D, BulletPickupData2D, BulletSplitStage2D, BulletSplitData2D (every accepted edit emits `changed` once:
               `data/test_data_setter_contract.gd` sweeps it)
  pooling/     VolleyPool (parked volleys per key), VolleyPoolKey2D
  attachments/ BulletAttachment2D + its object pool
  debugger/    BulletVolleyDebugger2D and its parts: hitboxes, marks, lines, the card of a bullet (§41)
  sprite/      sprite_anim2d (THE SpriteFrames rules: resolver, timing, bake loop, SpriteAnim2D, frame_draw_size2d),
               frame_image2d (pixels as Godot draws a frame), frame_texture_cache2d (the factory's frame textures) (§30)
  core/        header-only: warn_once2d, cached_string_names2d, easing2d (Tween port), dynamic_sparse_set, live_object2d (script Variant -> live Object by id),
               collision_shape_helper2d, reentrancy_guard2d, transform_math2d, graze_targets2d (graze target lists' helpers, point target ids),
               node_scan2d (THE target filter of homing and graze, their node-name / children scans, PREVIEW_META_KEY)
```

### 12.2 Flows

- Spawn: `BulletFactory2D.spawn_volley` → `spawn_volley_internal` → pool pop
  by `VolleyPoolKey2D` (bullet count + shape) or fresh alloc →
  `enable_volley` (validates EVERYTHING before mutating; a refused enable
  changes nothing) → `set_up_bullet_instances` (one `set_buffer`). The
  spawner uses the span path (`spawn_volley_span`, no Variant boxing).
- Order: whatever acts on bullets (sweep, signals, timers, clears, zones,
  formations, clashes, pickups, listings) walks `living_volleys` /
  `living_lasers` (`LivingList2D`: active and parked ones, sorted by
  `life_number`), never `all_volleys` / `all_lasers`: there a reused node stands
  where it was MADE, and a level plays differently on a warm pool (another
  bullet gets the last formation slot). Which of two volleys is older is
  `life_number`, never the instance id. Only bookkeeping about nodes (teardown,
  world moves, invariants) walks the storage.
- Factory sweep: the snapshot is (instance id, pointer) pairs, never slots
  (a handler `free()` swap-removes `all_volleys`); `volley_free_epoch` skips
  the ObjectDB lookup unless something was freed; `sweep_tick_stamp` /
  `sweep_timer_stamp` give one tick and one timer pass per volley per step.
- Spawner loop: `_process` runs iff `needs_process()`. Order: movement →
  spin → preview → shooting/bursts. `shooting_*` signals track auto-fire
  transitions only; auto-fire errors are latched (one report per
  misconfiguration until a config setter CHANGES a value: a write of the
  value already held is a no-op and keeps the latch, an Array write always
  counts; ClassDB-swept by `test_spawner_config_ux`
  `test_every_same_value_write_keeps_the_auto_fire_latch`).
- Preview: two canvas items per spawner (`PatternPreviewDraw2D`, owned by
  `SpawnerPreview2D`) under the generator's canvas item, geometry
  snapshotted UNSPUN in generator space; spin/move are the item transform,
  so spinning/moving costs 0 rebuilds / 0 redraws. Redraws are queued once
  per frame (`queue_preview_redraw`, like `queue_redraw`). Spawners sharing
  a generator each own their items; a freed generator takes its item along
  (`lost()`: the next refresh re-attaches to the current generator). No
  node: nothing a script can find, free or receive a tree signal from.
  Readout: `debug_get_preview_layers()`, `BlastTest.preview_drawn_transform`.
- Movement: the spawner travels a Path2D at runtime (`advance_movement`,
  bounded 64-leg catch-up; `Easing2D::ease` parity-tested vs Tween).

### 12.3 The runtime model: user code, frees, structural calls, threading

- Everything runs on the main thread (physics callbacks included); no locks.
  Do not add threads.
- R1, ONE user-code scope (`core/user_code_scope2d.hpp`): every place the
  plugin hands control to user code runs inside it: every emit
  (`emit_on2d` / `guarded_user_call2d` / `GuardedScope2D`), attachment
  callbacks, timer and collect callbacks, script getters (`Object::get` /
  `call` on targets), `PackedScene::instantiate`, `duplicate()` of user
  Resources, every runtime `add_child` / `remove_child` (`run_user_code2d`),
  resource drops under the guards. Godot's OWN signals count too: a plugin
  call on a node or container may emit one synchronously (`set_texture`:
  `texture_changed`; `move_to_front`: the container's `child_order_changed`;
  `set_visible`; `set_stream` / `set_material`: `property_list_changed`).
  `test_every_signal_godot_emits_for_the_plugin_runs_in_scope` hooks every
  signal of every plugin node and names the ones outside. A NEW user-code
  site goes through
  `run_user_code2d` (or the guards); `integration/test_user_code_scope.gd`
  and `test_release_free_matrix` prove every channel
  (`BulletFactory2D.debug_in_user_code_scope()`). The depth is a plain
  global in a .cpp (an inline function's static would be a GNU unique
  symbol).
- R2, free() inside the scope acts like queue_free(): every plugin class's
  PREDELETE (factory, volley, laser, both spawners, attachment) refuses a
  free while the depth is > 0 and queues it (Godot detaches the node). The
  volley and laser run their normal teardown at once (books stay exact),
  the factory only queues (its teardown would delete children under a
  drain), a spawner applies its orphan policy at once
  (`apply_orphan_policies_once`). "Queued == gone" after user code:
  `user_code_freed2d(node, id)`, `survived_user_code`, `LifeWatch::died()`,
  `factory_gone()`, `shot_owner_dying()`. The plugin's own deletions pass
  (`marked_for_internal_deletion`, laser `internal_deletion`). Pinned by
  `integration/test_free_model.gd`.
- R3, ONE structural gate (`core/structural_gate2d.hpp`,
  `BLAST_STRUCTURAL_METHODS`): `reset`, the `free_*` / `populate_*` pool
  methods, `set_collision_shape_runtime`, `enable_volley` with a new shape
  type are refused inside the scope or the physics query flush (and during
  the factory's own sweep) with ONE text: "<Class>.<method>: can't run
  inside a BlastBullets2D callback (...) or the physics query flush. Use
  call_deferred(...) [or <method>_deferred()]." Everywhere else they run,
  a physics frame included: plain `call_deferred` works. A new structural
  method gets a table row (`regression/test_deferred_matrix.gd` checks the
  table == the proven set). Gameplay calls (clears, conversions, spawning,
  re-arming) stay legal in handlers.
- R4, internal drawings are canvas items, not nodes
  (`core/canvas_draw_item2d.hpp`, `core/fx_shard2d.hpp`): graze rings,
  despawn preview, laser debug overlay, the debugger's shapes, trail and
  one-shot effect shards, the pattern preview (`PatternPreviewDraw2D`).
  Showing, hiding or building one runs no user code, so the move loop, the
  effect aging and a preview rebuild (apart from the aimed target's
  `get_velocity`) run none. Prove a draw
  change in a real window (pixel diff vs the old build). A new RS item starts
  VISIBLE: never cache "already set" server state (no getters).
- The `*_deferred` twins queue through `queue_structural_call` (next idle
  frame) and are safe from anywhere.
  The queue holds plain C++ calls (`std::function`), never method-name
  Callables: `Object::callp` locks the factory for the call, so a `free()`
  of it from a callback inside a deferred reset was refused ("locked
  object"). The flush checks `watch_life()` after every call.
  `free_active_bullets()` DESTROYS; clear/expiry return drained volleys to
  the pool (or park them with auto pooling off).

### 12.4 Signals (live, in-tick) and liveness

- Every bullet signal fires synchronously inside `BulletVolley2D::tick`:
  `area_entered` / `body_entered` / `bounce_*` (drain, impact pose),
  `bullet_homing_target_reached` (after the move),
  `sprite_animation_finished`, `life_time_over` (lifetime pass). The bullet
  is ALIVE in the handler (custom data, transforms, velocity, counts,
  attachment readable).
- The plugin decides afterwards from the post-handler state: a hit kills
  only if the count is still at max (a heal vetoes it); expiry kills only
  bullets whose life was not extended; a homing auto-pop pops only if the
  front is still the reached target; a handler that disabled the bullet
  gets no extra effects; freed targets are skipped; a pause stops the sweep.
- Handlers may spawn and edit bullets freely; structural calls are refused
  there (§12.3): `call_deferred` or the `*_deferred` twins. A call deferred
  from physics still runs inside the physics frame but OUTSIDE the query
  flush, where structural calls are accepted (`integration/test_engine_facts.gd`).
- Routing: a spawner volley emits on its spawner, a factory volley on the
  factory, never both. A signal the live owner spawner has NOTHING connected
  to falls through to the factory (`core/signal_route2d.hpp`,
  `route_owned_signal2d`: hits, bounces, `life_time_over`, `bullet_split`,
  every laser signal), so one global factory handler sees the hits of every
  NPC spawner; the unhandled-event warnings then check both ("(on it or on
  BulletFactory2D)"). A new routed emit uses the helper. The ONE exception is graze (§20): `bullet_grazed` /
  `bullet_graze_exited` bubble to the owner spawner (while alive) and then
  ALWAYS to the factory (graze changes nothing and must outlive enemies). A freed spawner takes its connections along
  (`orphaned_volleys` decides what its bullets do).
- C++ liveness: never carry a raw `Object*` across user code or
  `call_deferred` (godot-cpp converts Variant args before your id check
  runs). Capture `get_instance_id()` before the emit and compare
  `ObjectDB::get_instance(id) == expected_ptr` after (`tick_may_continue`,
  `revalidate_configured_volley`, the movement `alive()` lambda). Stop
  touching `this` when it fails.
- Attachment callbacks (`on_bullet_spawn/enable/disable`, `on_spawn_in_pool`)
  and timer callbacks are plain calls, not signals: Godot locks neither the
  factory nor the volley, so user code may `free()` either in the middle of
  any operation (a spawn, a tick, a clear, a reset, a teardown). After user
  code: a volley tests `survived_user_code(self_id)` (itself AND its
  `factory_life`); a factory operation holds `watch_life()` and stops on
  `died()` (the bool outlives the factory; `this` does not); a loop over
  volleys snapshots (pointer, id) pairs BEFORE user code
  (`snapshot_volley_entries`) and validates each through ObjectDB, never
  reading `get_instance_id()` from a pointer that may be freed; an RAII
  scope re-checks its owner in the destructor (`ReentrancyGuard`,
  `FactoryOperationGuard`). A second `free()` from inside a PREDELETE is
  refused with `cancel_free()` (`predelete_state`); Godot keeps ONE "free
  ok" flag per object, so the refusal also cancels the running deletion,
  which then finishes with `queue_free()`. The factory deletes its children
  inside its own PREDELETE handler: Node's teardown (after the handler) would
  run their callbacks where a second free is no longer refused. A volley
  emitting its OWN signal (`self_emit_depth`: sprite_animation_finished,
  bullet_homing_target_reached) whose handler frees the factory is detached
  and queue_freed by the teardown, never deleted under Godot's emit. Pinned by
  `integration/test_callback_free_matrix`, `test_signal_free_matrix` (run them under
  `tools/run_sanitizer_tests.py --sanitizer address` after touching any of
  this: a write into freed memory passes every assert).
- Emit guard (`core/emit_guard2d.hpp`, `core/emit_on2d.hpp`): Godot refuses
  `free()` on an emitting object ONLY in debug builds (`Object::callp`'s lock
  check is `DEBUG_ENABLED`); an exported release game deletes it in the middle
  of the plugin's code. EVERY plugin emit goes through `emit_on2d(emitter,
  ...)` (never a bare `emit_signal`): spawner, factory, volley and laser keep
  an `EmitGuardState2D`, PREDELETE refuses a free while one is emitting
  (`cancel_free()`) and the outermost emit then `queue_free()`s it. The
  laser's own guard covers the `set_visible` calls of `begin_life` /
  `release_life` / `enter_pool_unfired` (its only self-emitted signal is
  Godot's `visibility_changed`); `spawn_laser_span` and `laser_finished_now`
  re-check the factory life after them, exactly like the volley twin (a
  handler freeing the factory there used to abort the engine). Tests take
  the release path with `BulletFactory2D.debug_free_like_release(object)`
  (C++ `memdelete`, no lock check): `integration/test_release_free_matrix`
  frees the emitter from EVERY signal of the three classes (ClassDB-driven);
  the laser's own `visibility_changed` is covered by
  `laser/test_laser_pool_and_lifecycle`.
  The same guard covers user code the plugin runs OUTSIDE a signal where the
  caller must outlive it (`guarded_user_call2d`: the aimed target's
  `get_velocity`, a hit target's `_get` read inside the physics flush).
- User code outside signals and callbacks is still user code: `Object::get`
  runs a script `_get` or property getter (the bounce reads the hit target's
  `collision_layer` / velocity), `call("get_velocity")` runs a script method
  (aimed prediction, read ONCE per collect), `PackedScene::instantiate()`
  runs `_init` (attachments), `set_visible` runs `visibility_changed`
  handlers. Every such site re-checks by id afterwards: the volley
  (`survived_user_code`), the target (looked up again), the bullet's life
  (`volley_generation` + bullet epoch: a clear inside may have pooled the
  volley), and a raw factory pointer (re-resolved). Pinned by
  `integration/test_target_script_free_matrix` and the hostile scripts in
  the chaos fuzz.
- A handler may also stop, replace or restart what emitted (movement
  playback, pattern lists): the emitting code re-checks an epoch/serial
  (`movement.epoch`, `cadence.pattern_list_serial`) after the emit and leaves the
  rest to the handler.
- Pinned by `volley/test_volley_hit_contract`, `test_volley_lifetime_contract`,
  `test_volley_signal_timing`, `test_volley_bounce_signals`,
  `test_volley_homing_mixed_deques`, `spawner/test_spawner_orphan_policy`.

### 12.5 Collision pipeline

Area callbacks (ADDED) → object-level dedup window (O(1) hash;
`collision_dedup_by_object = false` for shape-level) → records with
queue-time epochs/velocity/pose → per-tick drain → counting → signals →
bounce. Paused factory: ADDED events are PARKED per volley (no cap:
`PausedOverlaps2D` dedupes through a hash index; the old 4096 cap lost
hits of big volleys resting on a target), cancelled by REMOVED, and
replayed once on resume.

## 13. Pattern bake cache (spawner)

- `resolve_raw_pattern` generates raw transforms (pre spin/scale/skip) once
  per `pattern_version` and re-poses them per shot (one 2x3 multiply per
  bullet). The motion class is MEASURED with probe markers: RIGID,
  TRANSLATION (same basis only, e.g. world-direction rain), NONE. Sources
  with `reads_external_state` (CHILDREN/AIMED/CORRIDOR/CUSTOM/PATH2D) and
  unseeded random always regenerate.
- Every geometry setter calls `on_pattern_changed()` (version bump +
  preview rebuild). Presets write members raw, then call it once.
- Proof: tests run with `debug_set_pattern_cache_verify(true)` (every cached
  result regenerated and compared; mismatch = error = red test);
  `test_spawner_pattern_bake` perturbs EVERY pattern property, and every
  shape knob under its OWN shape. `pattern_cache_mode = Off` exists for
  debugging.
- A bake is reused only where float32 can re-pose it inside the verifier's
  tolerance (`repose_is_exact_enough`: about four epsilons of the largest
  coordinate involved vs `1e-3 + 1e-5 * |marker|`): a bake taken at a huge,
  finite position (the chaos fuzz's hostile moves, 8e35 px) re-posed near the
  origin cancelled the offset to 0. Such a shot regenerates and re-anchors;
  ordinary coordinates keep hitting (`test_a_bake_far_away_is_never_reposed_near_the_origin`).

## 14. Contracts and pitfalls catalog (pinned by tests — do not "fix" back)

- Pool time drops every signal connection of the life, Godot's signals
  included (`draw`, `visibility_changed`, `texture_changed`, `tree_exiting`...),
  on volleys and lasers (`drop_signal_listeners2d`, `core/node_baseline2d.hpp`:
  the names come from ClassDB, so a new Godot signal is covered). They used to
  survive on the 18 signals nobody had listed: the old owner's handlers ran in
  the next life and per-shot connects piled up. Parked volleys keep theirs. A
  script's children go first (Godot connects a child's viewport to its
  parent's `child_order_changed` and takes that back itself).
- Pool time drops everything a life brought: `release_life` unrefs the
  material and its instance shader parameter values too, and a
  pre-populated volley runs the real `release_life` (it kept the populate
  data's resources alive before).
- Ranges: `all_bullets_*(start, end)`: (0, -1) = whole volley, end -1 =
  through the last bullet; out-of-range/inverted ranges push `Invalid index
  range in <fn> ...` once and apply NOTHING (`volley/test_volley_range_contract.gd`).
- `spawn_pattern_list` entries: unknown keys fail loud with a did-you-mean;
  valid keys still apply.
- Pause/resume replays overlaps that began during the pause, exactly once.
- Same-owner full-drain wake keeps linear ballistics; foreign wakes are
  neutralized.
- `spawn_position_offset_space`: Global (default) vs Local; the preview
  draws it where bullets spawn.

| Behavior | Suite |
|---|---|
| Every helper draws exactly `helper_bullets_amount` bullets at distinct spots; flower FAN splits the amount over petals | `test_spawner_pattern_counts` |
| Every shape generator reports amount and NaN-marker errors in one wording | `test_factory_helper_edges` |
| Presets are clean (pattern knobs + spin reset; Transform subgroup and node wiring kept) | `test_spawner_presets` |
| The plugin never edits a container a script handed it (or shares with another node) in place: it builds a new one and assigns that. The Terrain Crest preset cleared and refilled `helper_custom_transforms`, so the script's own array and every spawner holding it changed, and a `{"preset": ...}` override never gave the custom slots back. FeatureMix dumps every game Resource before and after each mix | `test_spawner_presets`, `common/feature_mix.gd` (`_check_game_data`) |
| Nothing done to a volley or laser reaches its next life: every bound method on a LIVE one, pooled in the same frame (queued work still waiting) or later, then compared with a clean next life; `LIFE_SEEDS=<n>` soaks random mixes | `volley/test_volley_pooled_handle_writes`, `laser/test_laser_pooled_handle` |
| Pattern-list entries are temporary overrides (only what an entry changed goes back: a shot handler's edits of other knobs stick); `pattern_list_finished` in both modes | `test_spawner_pattern_lists` |
| Auto bursts clamp to `volleys_remaining`, cancel when auto-fire turns off | `test_spawner_burst_telegraph` |
| Controls before the tree survive `_ready`; `shooting_*` signals are auto-fire only | `test_spawner_cadence` |
| Every failed shot emits `volley_skipped(reason)` | `test_spawner_cadence` |
| Reparenting keeps assigned nodes, tracked volleys, chains and lists | `test_spawner_tree_reentry` |
| Setters reject NaN/Inf/out-of-range with "keeping the old value"; no setter depends on another field | `test_spawner_setter_contract` |
| Fire arc follows spin; the volley chases the targets the arc approved | `test_spawner_homing_propagation` |
| ONE target filter for every node source of homing and graze: Node2D, in the tree, alive, finite, in the bullets' world, never a factory or its nodes, never a preview layer; scans never find the spawner's subtree, Node Group / Node Path may name its children, homing Node Path may name the spawner itself, graze never | `test_spawner_target_filter` |
| Every graze / homing source honors one contract (finds its node, newcomers, interval, filter, edits in flight, orphans, preview, tree order, settings kept, scene round trip; homing: selection, range, retarget, live mouse) | `test_spawner_graze_sources`, `test_spawner_homing_sources` |
| Mouse and Global Positions graze: points with a null signal target, visits follow the point's index, read every tick (no filter, no interval), no cap | `test_spawner_graze_point_sources` |
| Every bound method names every argument (no `_unnamed_argN`) | `integration/test_accessor_contract` |
| Homing queues have no cap (300 targets queue, shared and per bullet); freed targets trimmed; retarget skips dead/pooled/foreign volleys | `test_spawner_homing_queues` |
| No hidden caps: every live homing volley stays tracked and retargets; `homing_max_targets` has no upper bound; no default homing/graze group or name (empty settings are named in warnings) | `test_spawner_homing_tracking`, `test_spawner_homing_selection`, `test_spawner_homing_sources` |
| A bullet steering by its own targets owns its reach even while the shared deque has targets | `test_volley_homing_mixed_deques` |
| Every orbiting bullet circles its own front target; a zero-delta tick moves nothing | `test_volley_orbit_own_center` |
| `get_bullet_velocity` = direction x speed + inherited + fall speed, in the tick AND right after every setter; `bullet_set_velocity` sets the exact total | `test_volley_velocity_composition` |
| Direction setters under a direction curve refuse with one direction-worded warning | `test_volley_core` |
| `bullet_turn` / `all_bullets_turn` / `turn_live_volleys` turn the whole flight (heading, fall speed, drift and direction curves through the bounce frame, sprite, hitbox even with `rotate_only_textures`): from then on exactly the untouched twin's path, rotated; the turn moves nothing and the drawn position keeps gliding | `volley/test_volley_turn` |
| Public surface: one `spawn_volley`, no `BulletType`, shared signal names/payloads, exact stats keys | `test_factory_api_surface` |
| A pooled volley reused for plain data matches a cold volley field by field | `pooling/test_pool_reuse_neutrality` |
| A one-bullet volley behaves like bullet 0 of any volley | `test_volley_single_bullet` |
| Every spawn-data and volley property sits in a group; names and titles unique | `test_volley_data_inspector` |
| Hits/bounces/lifetime/homing fire live; the kill is decided after the handler | `test_volley_hit_contract`, `test_volley_lifetime_contract`, `test_volley_signal_timing`, `test_volley_bounce_signals` |
| A consumed bounce's hit path reports the pose the physics server tested (never the bounce's escape nudge); hit and bounce counters saturate at INT32_MAX with max 0 | `test_volley_hit_contract`, `test_volley_bounce` |
| Every movement pose jump restarts engine interpolation (LOOP wraps, seeks, teleports, the play snap, `movement_stop(true)`, a new path / space / mapping mid play: `apply_movement_pose` does it when the node moved); PING_PONG turns continuously | `test_spawner_movement` |
| A paused factory's transform setters move the attachment node at once (its interpolation pass never runs) | `test_mix_teleport` |
| Preview tracks refuse the lattice/waterfall products the dispatch refuses and never sweep arms x amount | `test_spawner_preview_track_coincidence` |
| `advance_sprite_animation` writes its state first and shows the frame last, once (a hitch over several frames shows the one it ends on): a `texture_changed` handler may start another animation (its first frame used to last twice), clear or free anything | `volley/test_volley_signal_timing`, `integration/test_user_code_scope` |
| A volley's own visibility_changed handlers are guarded on drain/enable/wake (a release-path free is refused, finished with queue_free); freeing the volley from a CHILD's signal is Godot's own boundary | `test_volley_freeze_contract` (the child case is documented, never tested) |
| Effect-layer rebuilds carry an epoch: a nested set_effect_layers/play_effect_animation abandons the outer loop instead of touching a stale bake | `test_volley_fx_layers` |
| `free_bullets_pool` clears the buckets before deleting (tree_exiting/resource callbacks may spawn); release_life re-checks after every resource/connection drop | `test_factory_pooling`, `test_volley_freeze_contract` |
| Every GDScript "how many instances" entry is bounded by max_bullets_per_pattern (populate bullets/attachments/lasers/pickups, generate_random_data, the limit setter's 1e6 ceiling); play_sound rejects a non-finite position | `test_factory_input_limits`, `test_data_setter_contract`, `test_patterns_bullet_limit` |
| VolleyPoolKey2D takes shape_type as an int64 and range-checks before storing (engine enums are unfixed: cast-before-check is UB) | `test_pool_key_validity` |
| The per-bullet and tick sparse sets are validated (dense/sparse bijection) by debug_check_invariants / debug_assert_no_dangling after every test; `debug_get_active_set_stats().consistent` exposes the same check | all suites, `test_volley_readouts` |
| A script chain inheriting `_process`/`_physics_process` from a base GDScript keeps them: the engine's script method list includes inherited script methods | `test_spawner_tree` |
| A GDScript `_draw`/`_get_configuration_warnings` on a spawner replaces the native virtual (the plugin gizmo draw and editor warnings): plugin work stays in `_notification`, but these two virtuals remain a documented limitation | documented, not tested |
| Freeing a volley (or any ancestor) from a CHILD's signal is Godot's own boundary: the engine destroys the parent's children before the plugin's PREDELETE refusal can cancel | documented, never tested (§14 above) |
| disable_bullet freezes; opt-in reset; parked vs pooled; pooled wake refused | `test_volley_freeze_contract` |
| Every clock restarts per life, holds while parked/paused, finite under hitches | `test_volley_clock_audit` |
| Custom data per bullet and shared, readable in every callback, never leaks through the pool | `test_volley_custom_data_contract` |
| `LaserData2D.custom_data` is every fired laser's custom data from `laser_fired` on; `set_custom_data` replaces it for one laser | `laser/test_laser_pool_and_lifecycle` |
| orphaned_volleys policies; unhandled hits warn once | `test_spawner_orphan_policy` |
| Every setter round-trips or rejects loudly and keeps the old value | `integration/test_accessor_contract` |
| Homing aims through inherited spawner momentum | `test_volley_homing_drift` |
| `homing_smoothing` is the heading's turn rate whatever owns the facing: spinning bullets and movement patterns turn like plain ones (`turned_towards2d`; they snapped to the target every tick, so a spinning bullet that pierces trembled inside its first target) | `volley/test_volley_homing` |
| reset_finished fires after the reset; handlers can respawn | `test_factory_lifecycle` |
| Graze: one graze per ring per bullet life (Once), outer ring first, swept test, inclusive effective radius (bullet size counted) | `test_volley_graze_core` |
| Graze visits: one exit per visit that grazed, naming its target; killed/frozen bullets never exit; a vanished target ends or moves its visits silently | `test_volley_graze_exit` |
| Graze handlers are live; events of disabled/woken bullets, freed targets, replaced zones are dropped; a pause finishes the batch | `test_volley_graze_handlers` |
| Spawner volleys are armed before any shot signal; graze bubbles spawner -> factory; orphans keep grazing on the factory | `test_spawner_graze`, `test_spawner_graze_orphans` |
| The ring preview draws exactly the runtime targets; never saved, never a marker or homing candidate | `test_spawner_graze_preview`, `run_editor_smoke.py` |
| No graze target cap (300+ targets, a member joining after the shot counts next tick); a target keeps its slot while others come and go | `test_volley_graze_targets` |
| Graze target sources (node group, path, name, children: the spawner decides who grazes, zones only how), filter, update interval, refresh; edits reach flying bullets; orphans keep the settings; homing's refresh is `retarget_live_volleys()` | `test_spawner_graze_sources` |
| Past 8 targets the slab finds exactly what testing every target finds (same events, same ties) | `test_volley_graze_slab` |
| Area clears: edge-inclusive circle/rect, negative rects normalized, `bullets_cleared` after the busy latch (handlers can spawn); despawn bounds spare bullets heading back in and are silent; `time_scale` scales volley ticks, effects and timers (not spawners) | `factory/test_factory_world` |
| A sound entry's `trigger`/`enabled` edits reach volleys in flight (`BulletSoundData2D::mask_epoch`, recomputed lazily) | `sound/test_sound_flight` |
| A fading sound voice is never restarted or stolen again; a pool of fading tails never starves new plays | `sound/test_sound_mixer_unit` |
| A followed bullet keeps one hum voice per sound entry | `sound/test_sound_flight` |
| Cosmetic sound and effect rolls never consume Godot's global RNG (seeded gameplay is unchanged) | `sound/test_sound_rng_isolation` |
| Teleports and transform setters move trail layers with the bullet at once (also on a paused factory) and restart the interpolation history | `integration/test_mix_teleport` |
| The tick that locks an orbit (a first lock, or RelockAlways re-acquiring the ring after every retarget pass) moves a full step: onto the ring, then along it | `spawner/test_spawner_homing_orbit` |
| Every way a bullet leaves fires exactly its own sound and effect trigger once (a manual split leaves like a clear) | `integration/test_mix_trigger_ledger` |
| keep_homing children of the parent's data home like the parent (its target AND its steering: texture control, smoothing, reach, auto pop, delay/duration/lose range) when no live owner spawner aims them; authored child_data that steers is used exactly, plain child_data (no texture control, rotation data or movement pattern) takes the parent's steering: it once had the target, flew straight on and warned. A child of a parent that steered always steers (`homing_steers_bullet`) | `spawner/test_spawner_split`, `volley/test_volley_split_core` |
| `BulletSpawner2D.teleport` jumps without a velocity kick (a position written by hand is never inherited either), a playing path keeps its shape from the new spot, `carry_live_bullets` shifts the owned volleys | `spawner/test_spawner_movement` |
| `shoot_once_with` is one counted shot with pattern-list entry overrides, restored afterwards (only what it changed), never a list report | `spawner/test_spawner_pattern_lists` |
| A speed factor (`all_bullets_scale_speed`, `bullet_speed_scale_*`, `BulletModifiers2D.speed_scale`, `scale_live_volleys_speed`, a split's speed multiplier) also multiplies what a speed curve gives the bullet (`all_speed_factors`, empty = 1), for the bullet's life and its split children; the bounce's own multiplier stays apart | `integration/test_mix_speed_curves`, `volley/test_volley_velocity_composition` |
| Shape Burst: at every moment the bullets stand on the pattern scaled and turned by ONE factor; the farthest flies at the data's speed, a bullet in the middle stays, a pattern without a size is an ordinary shot, placement rolls come after, Off changes no bit | `spawner/test_spawner_shape_burst` |
| A speed or velocity write raises only a capped `max_speed`: 0 stays unlimited | `volley/test_volley_velocity_composition` |
| `set_bullet_scale` keeps pose and direction and rescales the hitbox in both `rotate_only_textures` modes | `volley/test_volley_core` |
| A bubbled graze event revalidates its target after the owner spawner's handler: the factory never receives a Variant built from a freed target (bullet and laser dispatch), and a live target array is read by id (`live_object2d`), never through godot-cpp's Variant object operator | `laser/test_laser_spawner`, `volley/test_volley_graze_handlers` |
| `apply_to_live_volleys(groups)` applies homing / graze / sound / flock / split / emitter to flying volleys; a volley armed alike is untouched (spent rings stay spent). The live legs walk (pointer, id) snapshots and re-check the spawner after every resource PREDELETE; `LaserSpawner2D.apply_to_live_lasers` does the same for lasers (a zone that frees the spawner mid-leg stops it) | `spawner/test_spawner_graze`, `sound/test_sound_spawner_contract`, the flock suites, `spawner/test_spawner_emitters`, `laser/test_laser_spawner` |
| Per-bullet colors: 12-float MultiMesh format only while used, part of the pool key; colors survive every upload, the interpolation pass and a parked wake; split children wear their parent's color | `volley/test_volley_colors`, `spawner/test_spawner_colors` |
| Per-bullet lifetimes: an own lifetime ignores the volley timer (also in an infinite volley), a handler extending it keeps the bullet, a wake after expiry restarts it | `volley/test_volley_lifetime` |
| Scale-in grows bullets (hitbox and graze rings too) to full size exactly; graze's size bound grows with any bullet scaled after arming | `volley/test_volley_scale_in`, `volley/test_volley_graze_core` |
| Emitter bullets: one shot per bullet per tick (no catch-up burst), fired after the sweep through the template (auto-fire error latch), caps carry over / drop with one warning, a chain back to the spawner refused once | `spawner/test_spawner_emitters` |
| Lasers: phases announced once each inside the tick, contacts end only after they started, pierce_limit cuts beams and spends bolts, a wall stops (once per block) or reflects, interpolation keeps a sweeping beam on its muzzle | the `laser/` suites |
| A factory queued for deletion (a free refused under its emit guard) stops its sweep: no spawn outside the tree, `debug_advance_time` refuses it | `integration/test_release_free_matrix` |
| A pooled or never-fired laser refuses every write once; the pool strips custom data, metadata, groups and node settings | `laser/test_laser_pooled_handle` |
| Inside every laser signal a handler may end, re-arm, retarget, edit the shared data, spawn, teleport, re-apply or queue structural calls: no error, balanced books | `laser/test_laser_handler_matrix` |
| Every pattern source fires one beam per slot, on its slot | `laser/test_laser_patterns` |
| A bullet spawner and a laser spawner give the same where/when timeline for the same settings | `spawner/test_spawner_base_parity` |
| Warm laser, emitter and colored shots retain no object (headless audio frees stopped playbacks in real time: drain before counting) | `integration/test_steady_state_memory` |
| A following laser reads its anchor once per tick: a lost anchor (freed, queued) leaves EVERY beam where it is, an anchor out of the tree holds the beams and they ride it again without a slide; the spawn offset rides on top of the spun frame (never turned by the spin) | `laser/test_laser_spawner` |
| Laser retargets use each laser's own aim; None leaves the beams without a target; targets come from the factory's world | `laser/test_laser_spawner`, `spawner/test_spawner_target_filter` |
| A parked homing volley stays on the retarget list (woken, it is retargeted); `LIVE_HOMING` clears parked chases and arms a parked volley when it wakes; a cleared volley leaves the list | `spawner/test_spawner_live_volleys` |
| A Variant a script hands in is read by id (`core/live_object2d.hpp`), never through its pointer: a freed node is refused like any non-target | `spawner/test_spawner_live_volleys`, `laser/test_laser_spawner` |
| Orphan policies apply in every factory the spawner fired into; Clear / Remove freed inside a busy factory operation run right after it (structural queue) | `spawner/test_spawner_orphan_policy` |
| A telegraph refused at the bounds retries a burst interval later (warning first); get_velocity user code that cancels the wave, burst or telegraph wins; telegraph_sec 0 with a max still warns; auto chains end at a cap or budget set mid-chain | `spawner/test_spawner_burst_telegraph`, `factory/test_factory_despawn_triggers` |
| Movement velocity is measured over the time each step took (endpoint frames, Loop wraps); a new path or space is a jump | `spawner/test_spawner_movement` |
| Every system that plays SpriteFrames (bullets, `play_sprite_animation`, pickups, trails, one-shots, `spawn_layer_effect`, the laser body and its five LaserSpriteLook2D slots) picks, times and draws a frame by the same rules; an AtlasTexture frame draws its region (margin box, zero region = whole atlas, nested, compressed), never its sheet | `integration/test_sprite_frames_contract` |
| An AtlasTexture rect is TRUNCATED per component like Godot (`Rect2 -> Rect2i`): a fractional region/margin bakes the size `get_size()` draws (never a round()ed box), a region axis under 1 px is the atlas's whole axis, and a region past the sheet is CLIPPED to it (fully outside reads transparent) - never "unreadable", which fell back to drawing the WHOLE sheet across the quad The box SIZE is Godot's own `get_width()` / `get_height()`: its rule changed between versions (4.5 truncates region + margin as one sum, 4.6+ each part; 4.5 sizes a sub-pixel axis 0 px), so a re-derived rule stretched frames on 4.5 | `integration/test_sprite_frames_contract` |
| `override_frame_color` toggled live keeps the animation's frame, time, paused and finished state | `volley/test_volley_fx_layers` |
| A rejected range applies NOTHING, also through a nested all_bullets_* call (callers return on `!ensure_indexes_match_amount_bullets_range`: the emptied (0, -1) reads as the whole volley); every range method names its args `bullet_index_start` / `bullet_index_end_inclusive` | `volley/test_volley_range_contract` (state-checked sweep) |
| Gravity setters and state resets report the velocity without the dropped fall speed at once | `volley/test_volley_velocity_composition` |
| A laser queued for deletion is never pooled, popped, listed, counted or ticked; an ended laser (fading included) no longer counts for max_live_lasers or appears in get_live_lasers, while teleport carry and orphan policies still reach a fading beam | `laser/test_laser_pool_and_lifecycle`, `laser/test_laser_spawner` |
| set_anchor keeps a running sweep; an anchor outside the tree (spawn_laser, set_anchor) is ridden once it enters, without a jump; a teleport moves a beam only when its own anchor jumped | `laser/test_laser_aim_and_motion`, `laser/test_laser_spawner` |
| end_laser from a live handler announces every phase it entered before laser_finished | `laser/test_laser_beam_phases` |
| A spent beam and a target that left the graze list end a laser graze visit silently (like bullets) | `laser/test_laser_graze` |
| LaserData2D look edits (frames: `looks_serial`, body material, z_index, body mode repeat; every LaserSpriteLook2D edit, passed on by the data) reach lasers in flight | `laser/test_laser_render_interpolation`, `laser/test_laser_looks` |
| Scenes saved with the old per-look laser properties (`*_frames`, `effects_scale`, `material`) load into the looks (`LaserData2D::_set`) and never save them again | `laser/test_laser_looks` |
| No bound method takes a typed (non-Resource) object: object arguments are Variants read by id (`live_argument2d`), a freed or wrong object is refused with one error | `integration/test_accessor_contract` |
| One-shot frame changes write tint and spin to the shown frame's shard; a fresh instance without ramp or fade is white; the manual hatch rebuilds on look edits; a full reset re-bakes effect-layer art (`FrameTextureCache2D::clear_epoch`) | `volley/test_volley_fx_layers` |
| `spawn_layer_effect(layer, at, scale, modulate)`: size and tint belong to one play and every play of a layer shares one bake; a manual ring on the auto size doubles while its oldest slot still plays (up to 4096), an explicit `max_instances` recycles the oldest | `volley/test_volley_fx_layers` |
| A one-frame non-looping animation finishes after its frame's time (AnimatedSprite2D); a zero region axis is the whole atlas WITHOUT the margin's size | `volley/test_volley_signal_timing`, `integration/test_sprite_frames_contract` |
| A burst chain taken over at its last shot still reports burst_finished; an auto warning never fires past a cap reached during it; the capping shot reports shooting_finished even when its handler hands out a budget; one runtime step per frame across a process_callback switch | `spawner/test_spawner_burst_telegraph`, `spawner/test_spawner_cadence` |
| A new volley's area joins the physics space only after layer, mask, monitorable and every shape are posed (`set_up_area` configures, `attach_area_to_space` at the end of `set_up_bullet_instances`): joined first under the default layer/mask 1, 40 cold 64-bullet volleys cost a 3 s stall in the next step; Godot refuses `area_set_monitorable` inside the query flush only for areas IN a space, and its BVH never re-pairs a resting area that turns monitorable after joining | `integration/test_cold_spawn_stall` |
| Monitor callbacks of a volley whose factory is gone do nothing (`factory_alive()` first; a queue-freed volley's area still fires inside the same frame) | `integration/test_signal_free_matrix` |
| Circle and Ellipse turn with their aim once (`helper_ellipse_rotate_with_marker`, on by default): a turned marker moves every bullet around it AND turns it by the same angle, like ring/star/polygons; both bake as RIGID. Heart, rose, flower and Lissajous stay world-fixed by design | `spawner/test_spawner_preview_rotation`, `spawner/test_spawner_pattern_bake` |
| `LaserSpawner2D.modifiers` (`LaserModifiers2D`): a modified gun plays exactly like a plain one whose data holds the products. No data is copied: `LaserVolley2D` reads EVERY tunable value of its data through its `LaserTuning2D` (`tuning.length(*d)`, never `d->length`), so live edits of the data still reach it; the pool forgets it. A new tunable value: a row in `laser_modifier_properties2d.inc`, a field in `LaserTuning2D` + `LaserModifierSum2D::of`, every read | `laser/test_laser_modifiers` (`MOD_SEEDS=<n>`) |
| `BulletSpawner2D.modifiers` (`BulletModifiers2D`) work on what a shot is made from, never on what the user owns: the list is summed at every shot (`sum_modifiers_for_shot`: in-place array edits count) and on `changed`; the pattern and its preview are generated from a changed COPY of the knobs (`pattern_modified` / `modify_pattern`), size scales the shot's own transforms, speed goes through `apply_speed_factors`, hits / bounces / lifetime / custom data ride in the spawner-owned copy of the spawn data (`cached_template_sum`), the trigger through `ShotCadence2D::fire_rate`. Bullets in flight keep what they were fired with; 0 hits / 0 bounces (endless) stay endless; absurd stacks stop growing at float32 | `spawner/test_spawner_modifiers` |
| `helper_aimed_target_group`: without a live assigned target, aimed shots and the corridor aim at the nearest usable member (`resolve_aimed_target`: never the spawner or its ancestors), found once per collect; nobody there = `volley_skipped("no_aimed_target")` and no telegraph, without an error; one warning per group name nobody ever joined | `spawner/test_spawner_aimed_group` |
| Pattern-list and `shoot_once_with` overrides snapshot natively (`PatternStateSnapshot2D`: the knob struct + the hand-written properties) and restore only what changed; a knob setter given its current value bumps no pattern version | `spawner/test_spawner_pattern_lists` |
| Every data-resource setter skips a same-value write (`core/assign_if_changed2d.hpp`: no `changed`); an Array or Dictionary write always counts (in-place edits) | `data/test_data_setter_contract` (same-value sweep) |
| One frame repays at most `max_shots_per_frame` (default 8, >= 1) late shots, bursts and list entries, then resyncs | `spawner/test_spawner_cadence` |
| `spawn_volley` / `enable_volley` refuse a `spawner_id` that is not 0 or a live BulletSpawner2D (nothing spawned); `get_active_bullet_count` skips pooled and queued volleys; the volley counter is `debug_get_active_volleys_amount` | `factory/test_factory_api_surface` |
| A same-value config write keeps the auto-fire latch (no re-report every frame from a script writing its config); a real change or an Array write re-arms it | `spawner/test_spawner_config_ux` (ClassDB sweep over both spawner types) |
| The smoothing fan's off path clears only per-bullet smoothing the fan wrote (`homing_smoothing_fanned`); a script's per-bullet values survive retarget passes | `spawner/test_spawner_homing_propagation` |
| An empty homing pool still stops live orbits when orbiting is off, in every selection mode | `spawner/test_spawner_homing_orbit` |
| `keep_tracking_when_active` off: the beam holds its line (also when the target is gone, anchored or not) through ACTIVE **and FADING**; Lock On also holds the length it locked at (ends where the warning line ended) | `laser/test_laser_aim_and_motion` |
| A laser Global Position target is re-picked on the retarget interval (a script may move it) | `laser/test_laser_spawner` |
| A laser graze exit plays where its target is at the exit | `laser/test_laser_graze` |
| A zero AtlasTexture region axis keeps its origin (Godot's `_get_region_rect` only fills the size); an out-of-sheet region is clipped like `get_image()` (fully outside = transparent), not rejected | `integration/test_sprite_frames_contract` |
| Every public `helper_sample_outline_*` count (`transforms_amount`, `vertices`, `points`) and `helper_cross_arm_count` is bounded by the live `pattern_max_bullets()`: the samplers used to sweep 1e9 points (`points * 2` overflowed) while the generator refused the same value | `patterns/test_patterns_bullet_limit` |
| One-shot sprite effects age on `capped_volley_delta` like bullets, lasers and timers: a raw `delta * time_scale` tick at 1e300 left `fx_clock` where adding 1/60 is a no-op, freezing every later effect on frame 0 | `factory/test_factory_world` |
| Pool time drops the modulate ramp and the instance shader parameter dictionary/CanvasItem overrides (even after a script cleared the material); `debug_check_invariants` rejects a pooled volley holding either | `pooling/test_pool_reuse_neutrality` |
| Live resource replacement drops old Refs whose script PREDELETE may free the owner: `graze_release` / `sound_release` / the laser's `graze_arm`/`graze_clear`/`sound_arm` run the drop under the emit guard (a free is refused+queued), and `split_arm` moves the old config/spawn-data into locals that drop after the last write. Never a write through freed memory | `volley/test_volley_crash_proof`, `laser/test_laser_pool_and_lifecycle` |
| Every preview takes its z order from a property (`preview_z_index` / `preview_z_as_relative` on spawners, `despawn_bounds_preview_z_index`, `debugger_z_index`; defaults 4000 / 999) | `integration/test_preview_z_order` |
| Every drawn part of a laser interpolates (body points, width, muzzle, tip, pierce and wall frames each on their own segment angle and clock); a head spent at a wall still plays its impact; laser preview arrows draw at the beam's width | `laser/test_laser_render_interpolation` |
| Every Resource a bound volley method or a spawner property keeps (engine types too: Shape2D, Curve2D, Curve, Gradient, PackedScene...) may be the last Ref of a script whose PREDELETE frees the holder: the drop is guarded or comes last (`cache_collision_shape_typed`, movement pattern curves, `set_movement_progress_curve`, `flock_set_config` / `emitter_arm` drop the old config last) | `volley/test_volley_crash_proof` (ClassDB sweeps over methods and spawner properties), `spawner/test_spawner_live_volleys` |
| `apply_to_live_volleys` stops at the leg whose drop freed the spawner (the next leg read it: SIGSEGV) | `spawner/test_spawner_live_volleys` |
| Every "volleys this spawner owns" query (live legs, census, `max_live_bullets`, carry, list, clear, pickups) walks every factory it may have fired into (`owner_factories2d`), like the laser spawner | `spawner/test_spawner_live_volleys` |
| Live aim / speed / velocity calls count only volleys the write reached (a curve that owns every bullet refuses) | `spawner/test_spawner_live_volleys` |
| A bake is never re-posed where a fresh generation would clamp to the +-400000 world box, nor is a clamped bake | `spawner/test_spawner_pattern_bake` |
| The preview reports nothing the shot does not: legal zero knobs draw no track silently (`PatternTrackQuietScope2D`), a generator refusing a legal knob state draws no preview silently (`PatternQuietScope2D` around the preview's generation only: every generator report goes through `pattern_push_error` / `pattern_push_warning`; the shot reports it), a NaN generator draws nothing; a rebuild inside a `shoot_from` / emitter shot draws at the generator | `spawner/test_spawner_preview_track_coincidence`, `spawner/test_spawner_preview_pose` |
| Layers on Ring / Ellipse / Circle resample the dense ideal curve (never the slot polygon); Fill Inside coarsens a grid past ~1M cells before picking its n cells | `spawner/test_spawner_preview_coincidence`, `factory/test_factory_helper_edges` |
| A pattern preset over the live `max_bullets_per_pattern` is refused whole | `spawner/test_spawner_presets` |
| Every plugin Color property refuses a non-finite color and keeps the old value | `integration/test_accessor_contract` (ClassDB sweep) |
| A layer lookup (`create == false`) never renames or frees a foreign same-named child (graze rings, despawn preview, laser debug) | `spawner/test_spawner_preview_pose` |
| A wake resumes a SUSPENDED attachment only (one attached while frozen already heard the attach); a non-finite offset is reported once per `all_bullets_set_attachment` | `pooling/test_pool_attachments` |
| Laser segment lengths past sqrt(FLT_MAX) are measured in double (`segment_length2d`); `end_laser(true)` inside a natural fade still finishes with On Finish; every read of a pooled laser matches a fresh laser except its life readouts | `laser/test_laser_world`, `sound/test_sound_laser`, `laser/test_laser_pooled_handle` |
| The movement velocity of the frame an endpoint pause ends is measured from the pause's end; a detached spawner shoots from its generator; a `shoot_from` spin past FLT_MAX is refused; a `burst_finished` handler's new warning survives `burst_enabled = false` | `spawner/test_spawner_movement`, `factory/test_factory_despawn_triggers`, `spawner/test_spawner_pattern_lists`, `spawner/test_spawner_burst_telegraph` |
| Paused overlaps are tracked per target shape (a REMOVED ends only a pair parked during the pause); shape mode replays parked records AND new pairs; a parked bounce record's velocity-less estimate spans every physics frame since its pose was read (`queue_physics_frame`) | `volley/test_volley_pause_overlaps`, `volley/test_volley_bounce` |
| The bounce tick id advances every tick (bounce armed inside a hit handler never swallows the drain's other records) | `volley/test_volley_bounce` |
| `stop_pattern_list()` from a handler stops a simultaneous list too (a NEW list started there still runs on its own) | `spawner/test_spawner_pattern_lists` |
| A node path property reads (and saves) the path to a live pointer-assigned node once both share a tree, also when the node entered after the spawner | `spawner/test_spawner_tree_reentry` |
| A zero-delta tick (time_scale 0, a hit-stop) moves a locked rigid orbiter by exactly its center's move since its last tick, never a snap onto its slot (the lock tick may stop short of it) | `volley/test_volley_orbit_own_center` |
| A split child template never changes the spawn data it copies (`Resource::duplicate(false)` shares Array properties: the copy gets fresh arrays); templates of freed spawn data are dropped at the next template and every 512 sweeps | `spawner/test_spawner_split` |
| Every user-code channel runs inside ONE scope; inside it a free() of a plugin object acts like queue_free() (valid now, gone after the frame, books exact) and structural calls are refused with one text; outside it free() deletes at once and structural calls run (a physics frame included) | `integration/test_user_code_scope`, `integration/test_free_model`, `regression/test_deferred_matrix`, `factory/test_factory_handler_rejects` |
| Internal drawings (graze rings, despawn preview, laser debug overlay, debugger shapes, trail and one-shot effect shards, the pattern preview) are canvas items: no node, no tree signal, no user code when shown or hidden, never saved; pixel-identical to the old nodes. Shards follow their owner's effective texture filter / repeat (resynced on its redraw) | `spawner/test_spawner_graze_preview`, `factory/test_factory_despawn_preview`, `laser/test_laser_debugger`, `volley/test_volley_fx_layers` (`test_effect_shards_are_canvas_items_without_nodes`), `spawner/test_spawner_preview_pose`, `integration/test_reentrant_frees` |
| A game session plays the same in every cycle (grazes, hits, kills), keeps the game's data, and ends each cycle at the same Object / Node counts once the pools are emptied | `integration/test_gameplay_soak` |
| `BulletVolleyData2D.texture` draws one image as a one-frame animation (`shown_frames()`: `sprite_frames` wins, the built frames are cached per texture and dropped on a new one); every "does this data have art" check goes through `shown_frames()` | `factory/test_factory_api_surface` |
| `homing_warn_when_no_target` off silences only the "source set up right, found nobody" warning (empty group, nobody named, nobody in range); setup mistakes (empty group name, dead path) still warn; a change re-arms the once-latch | `spawner/test_spawner_homing_sources` |
| Sound On Any Hit plays on every counted hit beside On Destroy / On Hit, a split's silenced death included (the effect trigger's twin) | `sound/test_sound_triggers` |
| Every split request drop runs under the factory's guard (flush end and stopped path); every plugin node holding user Resources refuses a free from its own destructor (`destroying`), attachments included; `populate_lasers_pool` takes the operation guard | `volley/test_volley_crash_proof`, `laser/test_laser_pool_and_lifecycle` |
| A deleted volley never stays in the pool or the volley list: `force_delete` forgets itself AFTER its tree removal (user code there may drain or re-pool it); `VolleyPool::clear` resets the flags of what it drops; `free_disabled_bullets` frees what a handler pooled during the call | `pooling/test_pool_mass_free_reentry` |
| A volley that outlived its factory (moved out by a teardown callback) never touches that factory's pool (`live_pool()`: the pool only while the factory lives) | `pooling/test_pool_mass_free_reentry` |
| A pickup conversion reads its pickup data once, before the spawns run user code (`inherit_custom_data`, `fire_clear_effects`, `motion_mode`) | `factory/test_factory_pickups_hardening` |
| A bolt or curvy body faster than its length per tick glides point by point (no shared path is flight, not a jump) | `laser/test_laser_render_interpolation` |
| A laser hits, grazes and cuts everything it passes, once per pass, at any speed (`laser/laser_volley2d_sweep.cpp`): a head's whole flight of the tick when it is longer than the body (`Beam::way`), a beam's lines between its last pose and this one, a beam width apart (`Beam::passes`, up to 512; walls, reflections and `pierce_limit` on each line). `Beam::each_line` hands them to graze, clashes, zones and the debugger overlay; a box around several lines is asked first, so empty space costs one query. No way: a script jump, a new target of a snapping aim, a teleport, a turn over 90 degrees or a carry over 200 px in a tick, the first hitting tick. A head keeps its speed through reflections (it lost the rest of the tick at every wall), and what stands inside the despawn bounds on its last tick is still hit. Checked against the same laser in slow motion (`LASER_SEEDS=<n>`, `LASER_FROM`) | `laser/test_laser_fast_motion` |
| A beam that ends at a target (`pierce_limit`, a chain) is never drawn past it: not from its uncut length on its first hitting tick, not while it fades (it shot through the target it had stopped at) | `laser/test_laser_pierce`, `laser/test_laser_chain` |
| Such a beam finds its NEAREST targets however many stand in it: Godot names any `max_hits_per_beam` shapes, so a full answer is asked again in halves (the nearer one first); a chain's circle query is narrowed the same way | `laser/test_laser_pierce`, `laser/test_laser_chain` |
| Chain lightning equals a plain search (nearest unused target in range, not behind a wall, from the first or locked target on); `strike_lightning` ends exactly at its target, however far, and stays where a freed one was | `laser/test_laser_chain` (`CHAIN_SEEDS=<n>`) |
| Area enders skip queued lasers; FINISHED reads 0 s of phase time in its handlers | `laser/test_laser_pool_and_lifecycle`, `laser/test_laser_beam_phases` |
| The same game at any physics rate (20 to 240 ticks a second, also changed in flight): distances, turns, clocks, streams and hits agree within what one tick can cover, and with interpolation everything drawn moves by an even step per frame. A weave goes on from the offset of the LAST tick (`wobble_clock`), never from "now minus this tick": every change of the step (slow motion, a hit-stop) once bent its course for good | `integration/test_tick_rates`, `volley/test_volley_clock_audit` |
| A frozen tick steers nothing (wobble, direction curves, bounce sprite pursuit); additive direction curves add 60 times per second of bullet time at any physics rate (slow motion steers slower); both axes normalize once | `volley/test_volley_clock_audit`, `volley/test_volley_bounce` |
| A bounce handler handles a free bounce (no "hit is not handled" warning); Precise Shape skips disabled CollisionShape2D children | `volley/test_volley_bounce` |
| Switching homing Per Bullet -> Shared (spawner) or Each -> Shared (`homing_follow`) drops the per-bullet queues | `spawner/test_spawner_live_volleys` |
| Bulk direction / velocity writes under a shared curve warn once per volley | `spawner/test_spawner_live_volleys` |
| A changed movement time->progress mapping mid-play is a jump (no velocity spike) | `spawner/test_spawner_movement` |
| Every real pattern knob change (table knobs and the Path2D knobs) re-arms the auto-fire report; a same Path2D value is a no-op | `spawner/test_spawner_config_ux` (ClassDB sweep) |
| `get_volley_data` copies own their containers; a pickup `texture_size` above 1000000 px is refused; one zero `texture_size` axis is taken from the art alone | `data/test_pickup_data_resource`, `factory/test_factory_api_surface` |
| A timed shot's first-tick lead applies only in the physics frame it was measured for (`first_tick_due_frame`): a shot fired while the bullet world is paused takes a plain full first step after it (a stale lead once left such bullets a step off) | `spawner/test_spawner_cadence`, `integration/test_gameplay_soak` (SOAK_SEED=777) |
| `BulletFactory2D.set_time_scale_for_mask(mask, scale)`: slow motion for everything that can hit a layer of the mask (volleys and lasers of any owner, new ones from their first tick, and the clocks of the spawners that fire them through `shot_collision_mask()`), once on top of every other scale; a changed mask joins or leaves at once; pickups keep the world's speed; `reset()` keeps the entries | `factory/test_factory_mask_time_scale`, `spawner/test_spawner_cadence` |
| Stops at targets (`bullet_volley2d_ccd.cpp`, `TargetStops2D`): a physics step sees a bullet only where it stands. (1) Every volley: a bullet at a place no step has tested (spawned, woken, teleported) that touches a target there and would leave it faster than its own size stays for this tick (at 100 px per tick a point-blank shot hit nothing). (2) `continuous_collision` (spawn data, off by default): everything that stands on the path at the start of the tick is hit, once, at any speed; the bullet is placed where its OWN shape first touches (a circle of the bound radius once let upright capsules fly through 20 of 20 targets). "Hit already" is what Godot (or the culling: `has_reported`) reported, never a guess from the poses (5 to 30 of 100 shots flew through CharacterBody2D enemies walking at them). A touch no step reports (the target dashed on, its layer changed under the bullet) is recorded by the volley itself a tick later (`settle_stops`), and Godot's late report of it swallowed (`OwnReport`). Off, a 100 px/tick bullet skips an 8 px target later in its flight (the documented limit). It stops exactly at what a slow bullet hits (`is_reported_target`). Checked against a half-pixel walk (`CCD_SEEDS=<n>`, `CCD_FROM`) | `volley/test_volley_continuous_collision` |
| Volleys and lasers act in the order they were FIRED, whichever node the pool handed out: signals, timers, clears, pickups and listings name the first fired first, it gets the last free slot of a formation and the last room of a zone, a nearest search takes it on a tie. A woken parked one keeps its place; a shot fired from inside another one's spawn comes after it (found by the 24:30 and 25:14 mixes, whose second round on the warm pool played differently) | `pooling/test_pool_order` |
| The hits of one volley in one tick are handled by bullet, then by the older target (instance id), then as Godot found them (`sort_collision_records`): the order Godot reports pairs in depends on its broadphase | `volley/test_volley_hit_contract` |
| A one-value effect `random_scale` pair applies its value (only (1, 1) is off); `face_heading` off holds with homing that does not steer through the rotation; the laser preset menu repaints when a knob leaves the preset | `volley/test_volley_fx_layers`, `volley/test_volley_flock_mixing`, `laser/test_laser_data_contract` |
| A paused overlap belongs to its bullet's life: a woken life's pairs replace what an older life parked (a mid-drain record of the old life is dropped, never merged into: `PausedOverlaps2D::restart_for_life`) | `volley/test_volley_pause_overlaps` |
| `enable_volley` (manual reseed) refuses the data and poses `spawn_volley` refuses, with the spawn texts ("Error in enable_volley: ..."), and changes nothing | `factory/test_factory_api_surface` |
| Every loop that runs attachment user code stops at a new life (`volley_generation`): a drain + same-key respawn inside a callback never receives the outer call's attachments | `integration/test_callback_free_matrix` |
| Every homing arming path REPLACES the queues (Distribute deals per bullet with `bullet_replace_homing_targets_with_new_target`, like the retarget pass) | `spawner/test_spawner_live_volleys` |
| `LaserData2D.reflections` is read live by every laser type (heads count `bounces_used`) | `laser/test_laser_bolt_and_curvy` |
| Every open range hint (`or_greater` / `or_less`) accepts a value past its end: a hint never advertises what its setter refuses (ClassDB sweep over the data resources, both spawners and the factory) | `data/test_data_setter_contract` |
| No plugin canvas draw hands non-finite points to the renderer (it crashes the editor's): graze rings and rects (`canvas_draw_rect2d` returns false) whose finite inputs overflow float32 draw nothing; readouts `rings_drawn` / `drawn` | `spawner/test_spawner_graze_preview`, `factory/test_factory_despawn_preview` |
| A spawn or pool call from a `@tool` script in the editor refuses with ONE warning per factory naming the editor (`refused_in_editor`), never the runtime "not in the scene tree" error | `tests/editor_smoke/editor_api_probe.gd` (`run_editor_smoke.py`) |
| `clash_enabled` with an empty `clash` is a setup warning (both spawners) | `clash/test_clash` |
| `apply_settings` checks the elements of an engine-typed Array setting (Array[Transform2D]): a wrong one is refused with the plugin's text and not counted | `spawner/test_spawner_apply_settings` |
| The outline inspectors (`debug_describe_outline`, `debug_outline_quotas`) answer at their limits through an exact grid lookup (`OutlineLookup2D`: same corner and nearest-edge answers, ties to the lowest index) | `patterns/test_patterns_bullet_limit` |
| The shot nesting error names every signal a shot emits (`nested_shot_signal_names`: the class's own + `shooting_stopped`, `shooting_finished`); a simultaneous `spawn_pattern_list` inside a shot handler is refused ONCE up front (fires nothing, no `pattern_list_finished`, the running list untouched); a sequential one starts there | `spawner/test_spawner_cadence`, `laser/test_laser_spawner`, `spawner/test_spawner_pattern_lists` |
| `movement_reverse` keeps the spot for every easing (every crossing scanned, the one nearest the mirrored ratio kept); `get_movement_progress` stays in 0..1 | `spawner/test_spawner_movement` |
| Moving the Path2D or editing its curve while playing is travel (its motion is inherited); a new path / space / mapping is a jump | documented (`movement_path`) |
| An Oscillate spin stores its phase (a fraction of the swing): a frequency change keeps the angle, 0 holds it | `spawner/test_spawner_spin_matrix` |
| Bulk `all_bullets_*` homing pushes / replaces / assigns skip disabled bullets (frozen or dead); a frozen bullet takes its own per-bullet call | documented (probed: all ten methods) |
| A locked FollowTarget ring reports its target's live position (`orbit_reported_center`); a follow-mode change anchors a locked ring where it circles now; a center write on a live FollowTarget ring warns (it has no effect) | `volley/test_volley_orbiting`, `volley/test_volley_api_coverage` |
| A retarget pass replaces the queues, so a bullet on its target reports the reach again after every pass (default, every source and mode); `homing_retarget_keeps_same_targets` leaves a queue holding exactly the picked targets alone (reach once), a different pick still replaces | `spawner/test_spawner_homing_queues` |
| Round Robin keeps its spread through retarget passes: a volley keeps its target while it is still a candidate, else takes the next in the rotation | `spawner/test_spawner_homing_selection` |
| A bounce off a multi-shape target in shape mode handles the contact once (one bounce, one counted hit when consumed); `helper_bullets_amount` refuses 0 (`shooting_enabled` off fires nothing); `max_neighbors` reads nearby cells first, not strictly nearest | documented |
| Long sessions keep motion exact: the orbit angle stays within one turn (an unwrapped float32 angle stopped a slow orbiter dead past ~66000 rad), the wobble phase is reduced to one cycle in double (2 deg off after 11 hours) | `volley/test_volley_orbiting`, `volley/test_volley_curves_wobble` |
| Scale-in grows after the interpolation snapshot (inside `move_bullets`): a frame between ticks draws the size between them | `volley/test_volley_scale_in` |
| Pool time resets every instance uniform the material declares that a script set to a non-default value (read from the RenderingServer before the material drops; an unset uniform then reads null or its default) | `pooling/test_pool_reuse_neutrality` |
| `is_texture_rotation_permanent` with `rotate_only_textures` off: the hitbox turns with the drawn texture at spawn and every tick (`cache_texture_rotation_permanent`: nothing to strip) | `volley/test_volley_texture_rotation_paths` |
| A fade, tint ramp or trail ramp/fade switched off on a flying volley gives back the base color once (`tick_volley_fade`, `whiten_trail_tints`: also when a pooled volley's trail shards start a new life); `set_fade_base_modulate` refuses a non-finite color | `volley/test_volley_fx_layers` |
| A mirrored generator frame is split as a mirrored x axis (`pattern_split_frame_scale2d` takes its rotation from the y axis when det < 0): `scale.x = -1` mirrors every pattern left-right, world-facing ones too (they came out rotated 180 deg: rain fell up) | `spawner/test_spawner_preview_rotation` |
| Aimed and Corridor aims are moved into the unscaled frame before generation (`pattern_unmap_point2d` / `pattern_unmap_direction2d`, spawner shot, preview track and `BulletPatterns2D.generate`): a non-uniform, skewed or mirrored generator still fires at the target | `spawner/test_spawner_preview_rotation` |
| A stream stays speed x interval apart across a time-scale change (a hit-stop starting or ending): the part of a first tick that passed before the change runs at the old factor (bullets and laser bolts; it stacked two shots at 0.01 s) | `spawner/test_spawner_cadence`, `laser/test_laser_spawner` |
| The sweep follows the hitbox (instance origin + the rotated `collision_shape_offset`): the path is halved down to the first piece whose box meets something, then the shape is tried every quarter of its half size (`CCD_SAFE_STEP`; a coarser step missed targets clipped by the hitbox's edge). Groups of 8 bullets ask with one box first | `volley/test_volley_continuous_collision` |
| A hit target queued for deletion, or inside a node queued for deletion (the enemy root of a hurtbox), is gone like a freed one (`hit_target_gone2d`: no hit, no bounce, no pickup collect, never a CCD stop, no laser contact or hit later in the same tick): `queue_free()` in a hit handler never credits a second kill | `volley/test_volley_hit_contract`, `volley/test_volley_continuous_collision`, `laser/test_laser_pierce` |
| A bounce reads the hit target's properties (a script `_get`: user code): a getter that froze, cleared or pooled the bullet leaves nothing to bounce (no reflection, no bounce signal or count); a new chaos seed (7199) found it | `integration/test_target_script_free_matrix` |
| A handler that pauses the factory mid-drain parks only records of bullets still alive in the same life (a clear in the same handler pooled the volley with parked records) | `volley/test_volley_pause_overlaps` |
| A split child that user code inside its spawn (`node_added`, attachment callbacks) detached or handed to another spawner is not aimed or tracked by the old owner (it falls back to the parent's homing) | `spawner/test_spawner_split` |
| The owner spawner's homing-reach forward skips a bullet the volley's own reached handler took out | `volley/test_volley_signal_timing` |
| A factory follows a World2D swapped under it (a SubViewport given a new `world_2d`): checked once per sweep and at every bullet / laser spawn, so no spawn hands the server the freed space and flying volleys move along | `factory/test_factory_world` |
| The plugin's own physics queries (laser hits, group boxes, tips and walls, continuous collision, sound occlusion) never lose a target behind the plugin's own bullets: Godot looks at 2048 shapes per query, picked BEFORE the mask, and a bullet area on the query's mask takes a result slot (33 default bullets once hid every target from a default laser). `BulletCrowd2D` (`factory/bullet_crowd2d.*`) counts the bullets once per sweep past 1024 of them, one box per volley first and per cell only once a query meets too many of those (again once 512 new shapes entered the space since: Godot shows a new area's shapes to queries at once, a pooled volley's as soon as any body moves), cuts a crowded query into pieces and excludes bullet areas once they fill the results. Bullets reaching over 128 px are counted one by one with their real reach (capped at 128 px like the others once, a beam passed a wall behind thousands of 900 px hitboxes and the culling maps called cells clear that were not). EVERY new space query goes through `factory->bullet_crowd()`. Godot's own limit stays: more than 2048 bullets stacked within ~16 px. Cutting ends after `useful_cuts()` = 64 + bullets / 8 pieces, and bullets are counted one by one once a cell would be over 1024 px: 1282 bullets with hitboxes as big as the map around a beam as long asked for billions of pieces (chaos seed 5 froze) | `integration/test_crowded_queries` |
| One bullet per formation slot at every moment (a frozen bullet's slot may be given away: woken, it takes a free one or flies on), a seated bullet stands exactly on its slot, counts read from the bullets, and formation bullets hit exactly what plain Area2Ds at the same places hit | `formation/test_formation_chaos`, `formation/test_formation_collisions` |
| Formation signals come once per physics frame after the volleys moved, never for a bullet that is gone or was woken since; a launch from a script is announced with the next sweep | `formation/test_formation_contract` |
| A held bullet does not age (`hold_life_time`), fall, steer or leave through the despawn bounds; launched it is an ordinary bullet without its old fall speed and flies exactly at its aim (inherited drift made up for) | `formation/test_formation_motion`, `formation/test_formation_launch` |
| Guns under a `BulletTurret2D` (the nearest one above them, found at ENTER_TREE) wait loaded while it holds their fire: no skip signal, no backlog, the first shot in the frame of the lock. What began goes on: burst chains, warned shots, list entries (`shot_is_due`). `shoot_once`, `shoot_once_with` and `begin_burst` are refused (`volley_skipped("no_target")`), `shoot_from` is not | `turret/test_turret_guns` |
| A `BulletZone2D` meets exactly the bullets whose way since its last look touches the way it moved, grew and turned (any speed; checked against a brute-force walk); a teleport, a wake, a new life, `reset_sweep()` and a re-entered tree are no way | `zone/test_zone_sweep` |
| Nothing that comes from outside is ever inside a Reflect zone after its look, however the zone moves and turns: a bullet flying in is turned by its TOTAL velocity (fall and drift included), one the edge catches up with is placed on it; bullets that begin inside leave freely | `zone/test_zone_reflect` (`SHIELD_SEEDS`) |
| Zone signals come before the answer (a handler may spare or take bullets out), every answer names only bullets still in the life that met the zone; a refused `reflected_data` or pickup costs no bullet and reports once | `zone/test_zone_responses`, `zone/test_zone_contract` |
| `BulletFactory2D.clash_max_contacts` (default 100000, 0 = none) stops a clash pass at that many contacts between bullets, both sides of a pair or none, one warning while it lasts: n bullets on one spot touch n * n times (23000 asked for 16 GB: chaos seed 87). Beams do not count | `clash/test_clash` |
| An escort stands exactly on its place around its leader at every tick (leaders tick first), also around a teleported one; a leader that is hit, expired, cleared, frozen or gone lets its escorts go ONCE and never takes them back; the last of `formation` / `escort_bullets` wins; a way back to a leader is refused with one warning | `escort/test_escort_flight`, `escort/test_escort_hunting`, `escort/test_escort_spawner` |
| `collision_culling_enabled` (on by default, from `collision_culling_min_bullets` = 1000 bullets on) never changes a hit or a bounce: same hits, same order, same frames as a plain factory, also from a target that jumped onto sleeping bullets, just appeared, or hit them right before a pause (§34). New bullets sleep until their first tick judged them and never pass through the broadphase just to leave it; a write by hand (teleport, scale, mask) never wakes a bullet itself: the next map covers it (`note_shape_placed`); a paused factory, a stopped sweep or the switch wakes all | `integration/test_collision_culling` |
| A `BulletHurtbox2D` takes damage and statuses after the hit signal's handler (statuses first), stands where its node stands, dies once, and is never hit while dead or invulnerable; `revive` inside `died` spares it | `combat/test_hurtbox`, `combat/test_combat_hits` |
| An explosion hurts exactly what its circle reaches (checked against plain distances), the nearest first; what it sets off waits for the next sweep | `combat/test_explosions` |
| A status deals exactly `damage_per_sec` x its time whatever the tick; the same name is the same thing; its picture leaves a sprite's own material alone | `combat/test_statuses` |
| A pre-populated volley's shapes are disabled BEFORE its area joins the space (40000 bullets: 166 ms -> 17 ms) | measured (`populate_bullets_pool`) |

- A warning or error that describes the DATA (a per-bullet array size, a
  broken SpriteFrames, homing that cannot steer) goes through `WarnOnce2D`
  (once per resource): printed per spawn it repeats every shot. Only a SHORT,
  untiled per-bullet array warns (`size < bullets && !tile`); a tiled or
  longer array covers every bullet and is silent. A warning about wiring that
  code may still complete (an empty factory path, a movement path) waits for
  the first use (a shot, a frame that travels), never `add_child`.
- Edge cases to test everywhere: NaN/Inf scalars and vectors; null array
  entries; empty arrays; short vs oversized arrays; OOB indices (-1/99);
  inverted ranges; zero amounts/sizes/speeds; singular transforms; freed
  factory/generator/target/path mid-flight; pool reuse across lives;
  pause/resume with overlaps in flight; the pattern limit (limit ok, limit+1 rejected);
  finite-but-overflowing values (1e30 velocity: its square is INF in float32);
  maxed timers (64); huge target/queue counts; same-frame expiry+respawn; deferred calls from
  collision handlers; zero-delta ticks; mixed shared + per-bullet features.
- Every compiler, not just GCC (the release builds include MSVC; GCC
  accepts extensions MSVC refuses, and libstdc++ includes more than MSVC's
  STL): never `, ##__VA_ARGS__` with an empty argument list (a bind macro
  takes its hint and hint string explicitly: `PROPERTY_HINT_NONE, ""`),
  include the standard header of every `std::` name you use, never narrow
  inside braces, and build non-ASCII text with `String::utf8(...)`
  (godot-cpp's `String(const char *)` reads Latin-1: "px/s²" showed as
  "px/sÂ²"). `tools/check_portability.py` checks all of it on Linux.
- Never move-assign into a `Dictionary`, even an empty one (`d = Dictionary();`,
  `d = make_dict();`): godot-cpp before 507ed9d (10.0.0-rc2, `binding_generator.py`
  `needs_copy_instead_of_move`) built the new value over the old one WITHOUT
  destroying it, so the old contents (and every object in them) leaked. The pinned
  godot-cpp (507ed9d, PR #2055) swaps; the rule stays so the code never depends on it. Copy from
  an lvalue (the copy assignment destroys first), or `clear()` in place;
  `Array`, `String` and the packed arrays swap and are fine. It leaked every
  resource `restore_settings` put back (`spawner/test_spawner_apply_settings`).
  A default-constructed (empty) Dictionary leaks too: a struct holding one is filled in place, never assigned
  (`PatternStateSnapshot2D`: one leak per `shoot_once_with` shot, pinned by
  `integration/test_steady_state_memory`).
- Never `callable_mp(this, ...)`: use `callable_mp_safe` (`core/safe_callable2d.hpp`) for every
  connection, `call_deferred`, monitor and physics callback. godot-cpp's callable_mp reads the
  instance id through its raw pointer in `is_valid()`, and a signal emission snapshots its slots
  first: a game handler that frees the plugin object earlier in the same emission (a SceneTree
  frame signal, a shared resource's `changed`) made Godot call into freed memory (ASan; pinned by
  `integration/test_stale_plugin_callables.gd`, run it under ASan after touching a connection).
- Shipped manifests say `reloadable = false` (`export_plugin.py` and the release workflow force
  it): with hot reload on, an editor's first launch of a fresh project copy aborted in 5 of 20
  launches (with it off 4-7 of 30-40: the rest is Godot's threaded-import race, §31.2). Hot
  reload is a local opt-in for C++ iteration (`toggle_reloadable.py`), never a release setting.
- Never bind a typed Node/Object pointer parameter: godot-cpp converts the
  argument through the object's raw pointer before the plugin runs, so a
  freed node a script still holds is read after free (it crashed in
  `Object::get_gdtype`; ASan cannot see it, the read is in engine code).
  Bind a `const Variant &` and resolve it with `live_argument2d<T>`.
- Godot facts that bit us: GDExtension virtuals
  (`_get_configuration_warnings`) are not script-callable (expose a public
  twin); a game's script `_ready` / `_process` / `_physics_process` REPLACES
  the extension's virtual of the same name and GDScript refuses
  `super._ready()` on an extension class, so the nodes a game scripts
  (factory, spawners) never override those virtuals: their work runs from
  `_notification` (READY / PROCESS / PHYSICS_PROCESS) gated by their own
  switches (`core/native_callbacks2d.hpp`), and processing stays on while the
  script needs it (pinned by `test_factory_lifecycle`, `test_spawner_tree`); NEVER open the real test_project in an editor with a scene argument
  (headless or not): the editor saves `open_scenes`/`current_scene` in
  `.godot/editor/editor_layout.cfg` and the developer's next launch reopens
  that scene, so a @tool script in it runs in their editor (an editor-smoke
  probe once quit the developer's editor 3 s after every launch); Godot imports `.csv` files inside the project as translations (keep
  logs under a `.gdignore` folder); a warning printed per spawn retains
  objects (use `WarnOnce2D`); `--quit-after` guards headless scripts;
  NEVER `std::make_shared` in src/ (use `std::shared_ptr<T>(new T(...))`):
  its type tag `_Sp_make_shared_tag::_S_ti()::__tag` is a GNU unique
  symbol, glibc then marks the library NODELETE, `dlclose` keeps it, its
  statics outlive Godot's StringName table and EVERY test file reports ~86
  `Orphan StringName` leaks (diagnose with `LD_DEBUG=all ... | grep NODELETE`)). The statically linked libstdc++ (godot-cpp `use_static_cpp`) carries one too (`std::string::_Rep::_S_empty_rep_storage`, readelf binding `<OS specific>: 10`): exported, it pins the library under the OFFICIAL Godot binary (libstdc++ bundled, not exported) while a distro Godot hides it. Linux GCC builds link with `-Wl,--exclude-libs,ALL` (`tools/scons_build_helpers.py`), CI fails on any unique symbol in `readelf --dyn-syms`, and leak work is proven with the official binary (`GODOT_BIN=<official> python3 tools/run_tests.py`).
- Memory errors and undefined behavior the suites cannot see (a write into
  freed memory passes every assert; x86 hides most UB, ARM and the optimizer
  do not): `tools/run_sanitizer_tests.py` finds them with file:line and a
  stack. Rules it taught us:
  - An RAII scope that writes into an object must re-check the owner after
    user code ran inside it (`ReentrancyGuard(depth, this)`,
    `FactoryBusyScope2D`): a callback may `free()` the owner, and the
    destructor otherwise writes freed memory (heap-use-after-free).
  - Every script-bound enum is `enum X : int` and uses
    `BLAST_VARIANT_ENUM_CAST` (`core/variant_enum_cast2d.hpp`, a
    compile-time assert): GDScript may pass any int, and an out-of-range
    value in an enum without a fixed type is UB before a setter rejects it.
  - Clamp a float in floating point BEFORE an int cast
    (`(int)Math::clamp(x / 8.0, 32.0, 256.0)`, never `clamp((int)(x / 8.0),
    ...)`): an out-of-range cast is UB (x86 yields INT_MIN, so a huge track
    fell to its minimum density, a far homing position collapsed onto one
    identity, and 1e17 px/s movement-pattern laps turned bullets back).
    Never let `x + w` of two casted ints overflow a bounds check.
  - Read GDScript ints from an Array/TypedArray as `int64_t`: an int32
    cast wraps 2^32 + 1 onto 1 (a valid layer, a valid hit count). Bound
    `int` parameters wrap the same way before the setter runs: the pattern
    knob table binds int knobs as `int64_t` and refuses what an int cannot
    hold (`PatternKnobCheck2D::FITS`); hand-written int setters still wrap
    like Godot's own int properties.
  - A finite double above FLT_MAX is INF as `real_t`/`float`: setters that
    feed real_t math check `is_finite_real2d`, values handed to the engine as
    floats (sound) `is_finite_float2d` (`core/transform_math2d.hpp`).
- Every plugin MultiMesh (volley, debugger, effect and trail shards) carries
  the fixed custom AABB `never_culled_aabb2d()` (`core/transform_math2d.hpp`):
  a 2D canvas item culls by bounds the renderer does NOT recompute when
  instances move, so without it bullets that flew away from where the bounds
  were taken vanish (the collision debugger once drew no split children).
  The headless dummy renderer never culls: prove a culling fix in a real
  windowed run (a throwaway `zz_*` scene, deleted after).
- Bullet math never turns INF/NaN from finite input: `safe_normalized2d`
  normalizes vectors whose square overflows (`normalized()` returns (0, 0)
  there and the bullet stalls); integrated values (speed, rotation speed,
  fall speed, orbit angle) hold their last finite value; a velocity whose parts
  add up past a float stays at the largest one (`within_real2d`); `step_place` keeps
  a bullet whose step overflows where it is; angles wrap through
  `wrap_angle_pi2d` (a `while (a > PI) a -= TAU` loop never ends at 1e30).
  Pinned by `volley/test_volley_core` (huge directions, extreme motion).
- Feature mixing (pinned by `integration/test_feature_mix_*`: bounce, homing,
  flock, orbit, graze, pickups crossed with every heading/force source).
  The heading and the sprite facing are separate: only homing WITH
  `homing_take_control_of_texture_rotation` steers through the facing, and
  it first re-aligns the facing to the heading when something else moved
  the heading (bounce, flock, wobble, setters); without the control it
  never touches the heading. A bounce reflects the own heading and composes
  the same reflection into the bullet's `BounceFrame2D` (own storage, not the
  bounce ledger; reset per life and per bullet reset): the bullet's share of
  the inherited drift (`bullet_drift(i)`, used by EVERY velocity composition)
  and its direction curves go through that frame, and split children inherit
  it (`SplitRequest2D::framed`). The frame paths are out of line
  (`bounce_frame_*`): inlined they cost split_storm ~15%. Flat walls need
  `bounce_mode` Precise (radial is for round targets). Shot handlers own
  what they change: `cadence.burst_serial` (chains) and `cadence.serial`
  (reset_shooting / fire_n_volleys) are re-checked after every shot emit.
- A pooled volley is a stale handle: every mutator refuses it
  (`reject_pooled_handle`); `volley/test_volley_pooled_handle_writes` calls
  EVERY bound method on a pooled handle (ClassDB-driven) and demands that the
  next life starts exactly like the one before.
- Never convert a script-given Variant to `Object *` through godot-cpp's
  operator (it reads the object's instance binding: a freed node passed from
  GDScript is a use-after-free, and a raw-Variant target Array carried across
  user code is the same bug): `live_object2d<T>(variant)` reads the id and
  resolves it through ObjectDB.
- Plugin-created nodes (containers, the debugger node, sound voices) are
  ordinary children a script can `free()`. Cache them as
  `OwnedNode2D<T>` (`core/owned_node2d.hpp`) and read them through `get()`;
  NEVER validate a pointer with
  `ObjectDB::get_instance(ObjectID(p->get_instance_id())) == p` (that reads
  freed memory). Cold paths heal (`heal_owned_children`, the voice and effects
  containers; effect shards whose container a script freed are rebuilt, see
  `FXShard2D::lost`). `integration/test_owned_children_free.gd` frees each one.
- A spawner freed from user code inside its own shot (an attachment
  callback of the new volley) is queued by the user-code scope like any free
  there (R2). `refused_free_during_shot` stays as a measured-unreachable
  safety net: it refuses a free inside a shot OUTSIDE the scope and pushes an
  "internal error" (a missed user-code channel is a plugin bug).
- Phase 3 of the runtime model (measured with aborting instrumentation over
  the full suite, 200 chaos seeds, 30 mix seeds and the soak) deleted the
  split and emitter flush drop epochs; `FactoryBusyScope2D` (it also refuses
  spawns and wakes from pool-time callbacks) and the interpolation pass's
  attachment snapshot (the opt-in `LOCAL_TRANSFORM_CHANGED` boundary) stay.
- A node freed inside its OWN `add_child` (a `child_entered_tree` handler
  freeing the node being added or the emitting parent) crashes inside Godot
  itself; the plugin cannot guard that, so tests never do it. Same boundary:
  freeing (the release way) the emitter of a GODOT signal or its ancestor
  inside that emit (an attachment's own `visibility_changed`), user code in
  notifications the user opts into (`NOTIFICATION_LOCAL_TRANSFORM_CHANGED`),
  and scripted engine resources (a GDScript `AudioStream` or `Texture2D`).
  Also freeing a node or its ancestor inside its own `child_order_changed`
  (probed with plain nodes, December 2026: `move_child` still walks the freed
  node; `queue_free()` is fine and tested).
  Also freeing a SIBLING while the parent is busy removing a child (a
  `tree_exiting` handler freeing another child of the same parent): Godot
  refuses the removal (`data.blocked > 0`) and keeps a dangling child even
  for plain Node2Ds (probed, November 2026). The plugin's own loops still
  check every entry by id (`free_all_lasers`, `remove_and_delete2d`,
  `free_user_children2d` at pool time: it read a later child through its
  `get_children()` Variant and crashed first), so it never adds a
  use-after-free of its own (Godot itself still crashes later on its dangling
  child, so no suite does this).
- A 2D `NOTIFICATION_TRANSFORM_CHANGED` is DEFERRED (probed: 0 calls inside
  `set_global_transform`, 1 a frame later): attachment transform writes in
  the tick run no user code.
- Every `area_entered` / `body_entered` callback of EVERY node (a game's
  hurtbox too) runs inside Godot's physics query flush, where the server
  refuses `area_set_shape_disabled` and `area_set_monitorable`. Volleys write
  both through `write_shape_disabled` / `write_monitorable`
  (`core/physics_flush2d.hpp`): inside the flush they mark the volley and
  the factory applies the whole state right after it (next sweep start, or a
  deferred call while paused), before the physics step. Flush detection: in
  a physics frame whose SceneTree `physics_frame` has not fired yet (each
  factory records it); the factory sweep never defers (`sweep_depth`). A
  bullet taken out inside the flush keeps its shape until it ends, so the
  monitor callbacks drop records of disabled bullets. Pinned by
  `integration/test_physics_flush_contract`.

## 15. Benchmarks and performance lessons

### 15.1 Running

```sh
python3 tools/run_benchmarks.py                     # 53 headless scenarios x5 (median)
python3 tools/run_benchmarks.py --scenario spawner_ # substring filter (repeatable)
python3 tools/run_benchmarks.py --gate              # exit 1 on regression vs log/baseline.json
python3 tools/run_benchmarks.py --update-baseline   # ONLY for an accepted change; say so in the commit
```

- Read `test_project/benchmarks/log/LATEST.md`. Regression = p50 > +10% AND
  > +0.05 ms, or p95 > +20% AND > +0.3 ms (p99/max reported, not gated; a
  scenario that spikes on purpose sets `gate_p95 = false` and gates p50 only:
  split_storm's p95 swings 1.5-2.4 ms between runs of one build).
  `log/history.csv` = trend, `log/results/*.json` = raw runs. Compare only
  same machine + same build type. Differences under ~5% p50 are noise.
- Columns: frame = step (the scenario's plugin calls) + engine (physics +
  factory tick + render); tick = factory physics tick only.
- In-engine: `BulletFactory2D.get_frame_stats()`, the `BlastBullets2D/*`
  monitors (`register_performance_monitors`), the editor profilers.

### 15.2 A/B

On your build run the scenarios, `git stash push -u -- src/`, rebuild, run
again, `git stash pop`, rebuild. Against an OLD commit:
`git worktree add --detach <dir> <commit>`, copy `godot-cpp/` (with `bin/`)
into it and point that worktree's `tools/config.json` `godotProjectFolder`
at ITS `test_project` (left as is, the old build installs over the main
project's `.so`). For quick numeric comparisons load two
`log/results/*.json` files and compare `scenarios[name].factory_tick_ms.p50`.

### 15.3 Lessons (measured on Ryzen 7 8840HS, debug build)

- 10k bullets in flight ≈ 0.26 ms factory tick (`volley_10k_flight`).
- The target scene (`multi_spawner_pooled_8x`: 8 auto-firing spawners with
  spin, homing, split and graze into one warm pool, ~10k live bullets):
  tick p50 ≈ 0.43 ms, frame p50 ≈ 0.87 ms / p99 ≈ 2 ms, `objects_growth` 0
  in steady state (every pool miss happens in the warmup).
- Tick code rules: no per-bullet engine-boundary crossings (hoist sin/cos,
  inverses, StringNames via `CachedStringNames2D`), O(1) amortized per
  bullet, no per-bullet allocation (reuse scratch, `reserve()`), batched
  buffer uploads.
- Per-bullet stores are expensive at 10k: a per-bullet scratch struct that
  zero-initialized three Vector2 made `trails_fx_2k` +13% and
  `volley_10k_flight` +7%. Create scratch once per tick, reset only what each
  bullet needs; make the per-tick context a `const` object (a mutable one
  is reloaded after every external call). The staged loop then measured
  level or faster than the monolithic one (tick p50: `trails_fx_2k` −1%,
  `volley_10k_flight` −6%).
- A liveness check (`survived_user_code` + `is_queued_for_deletion`) per bullet
  is two engine lookups: run it only after user code REALLY ran. The homing
  reach is only recorded inside the loop; checking after every homing bullet
  cost `pickup_convert_5k` +25% tick.
- Write-only per-bullet arrays cost a store per bullet per tick: delete
  them (the shape-origin cache was one).
- `std::deque` allocates on construction: two mallocs per bullet per cold
  spawn even with homing unused; `RingDeque2D` allocates nothing while empty.
- Duplicate seeding: a blank pre-seed that ran the full per-bullet speed
  setup before the real one cost ~5% of a cold spawn.
- Cold spawn was O(N²) (8k: 1.5 s) when every per-bullet `shape_set_data`
  re-updated all shapes; one shared shape per volley made it O(N) (8k: ~10 ms).
- Inlining `move_bullets` into the factory loop cost 20–25% on
  `trails_fx_2k`: it stays a separate call in its own TU.
  Same for the factory sweep itself: `native_physics_process` inlined into
  `_notification` cost `emitter_storm` / `spawner_warm_shot_5k` ~14% (the
  native callbacks are `_NO_INLINE_`).
- Asking every stage per bullet whether it has something to do was 163 of the 237
  instructions a plain bullet took: the loop without them made
  `volley_10k_flight` 0.60 -> 0.54 ms per frame, with culling 0.226 -> 0.150.
- A pose between two ticks of a turning bullet: `blend_small_turn2d` (no
  trigonometry up to 41 degrees per tick), 710 -> 180 us per 10k spinning bullets.
- A mesh written a few corners at a time: `MeshBuffer2D` hands out room to write
  into (`std::vector::insert` is a library call per corner group):
  `curvy_lasers_256` -16% instructions.
- A `Ref<>` returned by value per bullet costs a reference()/unreference()
  pair (trail and effect shards hand out raw `MultiMesh *`).
- Pattern layout: the pattern refactor (one `marker.affine_inverse()` per
  call instead of per point, shared layout lambdas) cut
  `spawner_warm_shot_5k` p50 ~23% and `spawner_aimed_regen_2k` ~13%.
- Spawner preview spin/move: 0 rebuilds, p99 ~50 ms → 3–5 ms.
- Live signals: `lifetime_signal_10k` adds ~0.25 ms per 10k-bullet expiry
  wave over `mass_expiry_10k` with an empty handler.
- godot-cpp `Vector2::dot()`, `length_squared()` and `is_finite()` are NOT
  inline (a PLT call each): the graze stage tripled its cost through three
  `.dot()` calls per bullet. Hot paths use component math (`a.x * b.x + ...`).
  Check with `objdump -dr -C src/bullet_volley/bullet_volley2d_tick.os`.
- Graze armed: `graze_10k_flight` ≈ +10% tick over `volley_10k_flight`
  (fast path inline in the loop, slow path `_NO_INLINE_`); a separate
  post-move pass measured slower. Graze off costs nothing (hoisted flag).
- Many graze targets: testing every target is ~1.6 ns per bullet-target pair
  (`graze_64_targets`, 10k bullets x 64 targets: 1.32 ms tick). Past 8 live
  targets the list keeps a test view sorted by x (once per sweep, shared by
  every volley) and each bullet binary-searches the slab within reach of
  its motion: ~0.36 ms. Reading few targets through a pointer cost
  `graze_10k_flight` +3% (one more load and branch per bullet): up to 8
  unsorted targets are copied inline into `GrazeTickTargets2D`. Volleys
  read larger lists IN PLACE (no per-volley copy, no per-volley liveness
  pass: the user-code epoch re-validates the shared list instead), and the
  swept distance is measured once per bullet for every zone.
- Flocking (§23): the pass costs ~2-5 ns per flockmate looked at plus
  ~75 ns per turned bullet (atan2, exp, sincos): `flock_2k_swarm` 1.25 ms,
  `flock_10k_flight` (dense, capped) 4.1 ms, `flock_5k_stacked` 2.0 ms tick
  (debug build, this machine running ~1.6x slower than the baseline). The
  candidate loop is bound by unpredictable range tests, not math: a
  branch-free scalar version and a 4-wide SIMD version (GCC vector
  extensions) were measured slower in loose swarms (cells hold ~1 bullet,
  runs too short) and only 25% faster in dense ones, so the loop stays
  branchy and scalar. What paid: dense per-flock cell arrays instead of hash
  probes, one routine with plain-local sums (accumulators as struct members
  were stored and reloaded around every candidate), and a bit-trick inverse
  sqrt (no div/sqrt latency, the same bits on every CPU). Copying ring
  flockmates into per-cell lists cost more than scanning them in place.
  `count_bullet_size` (edge gaps, on by default) costs ~8-14% of the pass
  with the same neighbors (one add and multiply per range test, one more
  float per flockmate). The sideways separation (bearing, capped push,
  lookahead) roughly doubles the work per separating pair: dense capped
  swarms tick +36% (`flock_10k_flight` 3.1 -> 4.2 ms), `flock_5k_stacked`
  +44%, a loose 2k swarm +6%. The loop is throughput-bound there: the
  lookahead is a per-bullet predicted position stored at gather (a pair's
  offset ahead is one subtraction; per-pair velocity math cost ~1.5 ns per
  check), the push has no branch (max with 0), and the side is summed as a
  scalar along the bullet's own perpendicular.
  Prototype in a standalone harness (the solver compiles against a tiny
  Godot shim) before touching the plugin: a full build per experiment is
  slow, and perf/valgrind are not installed here.
- Override shots (`spawner_override_shots`): a ClassDB walk + ~460 Variant reads per
  shot took 940 us; the native snapshot 25 us (one knob changed: 65 us). Cold volleys
  from a physics callback (`cold_volleys_in_physics`): 3083 ms -> 2.4 ms next tick once
  areas join the space fully posed. Laser looks on child canvas items
  (`laser_looks_256`): 0.268 -> 0.249 ms frame (one transform + rect per frame instead
  of a set / draw / reset triple).
- A feature that is ON but has nothing to do must be free: `idle_features_10k`
  (graze, homing, clash, zone, split, sound, bounce, gravity, lifetimes without
  a target, partner or hit) against `volley_10k_flight`. Count instructions
  (`perf stat -e instructions:u`), not time: a busy machine does not change them.
  Found that way, per bullet and tick (a plain flight is ~1570, engine
  included): a zone with a foreign mask 69 -> 1, homing with nobody there
  39..139 -> 1, a clash without a partner 0.44 ms per 10k bullets -> 0.
- Lasers: one `draw_polygon` per body segment (the engine triangulates each)
  made `curvy_lasers_256` (256 tracking snakes of ~36 segments) cost 4.7 ms
  per frame; one triangle array per laser: 0.65 ms. One `intersect_shape`
  per segment was 1.77 ms of tick; testing groups of 8 segments with one box
  first (exact: the box holds every segment's rectangle): 0.29 ms.
  `laser_beams_256` (sweeping beams, walls, graze, 24 pierce targets):
  0.34 ms tick. Prove a draw change in a real window (a throwaway
  `--script` probe outside the project that saves a screenshot, counting
  PHYSICS frames: a window renders far faster than 60 fps).
  Laser graze measured every target's exact polyline distance per beam
  per tick (`curvy_graze_300`: 256 snakes of ~36 segments, 300 targets,
  10.4 ms tick); the beam's box grown by the largest enabled ring first
  culls targets no zone can reach (exact, list order kept): 0.6 ms.
- Many tiny volleys: `emitter_storm` (256 emitters, ~1500 live 8-bullet
  child volleys) ticks ~1.7 ms, about 1 us per volley per tick on top of the
  per-bullet cost; a few big volleys (`volley_10k_flight`) are far cheaper
  per bullet. `colors_10k_flight` (stride 12) ticks like `volley_10k_flight`.

- Where the frame really goes: at 50k bullets in flight `move_bullets` is ~21%
  and Godot's 2D broadphase ~60% (it re-sorts every enabled shape every step).
  Collision culling (§34) attacks the 60%. Frame p50 off -> on, one build:
  `volley_10k_flight` 0.59 -> 0.21 ms, `multi_spawner_pooled_8x` 1.16 -> 0.56,
  `emitter_storm` 3.5 -> 2.05, `culling_battle_10k` (24 moving targets, walls)
  0.96 -> 0.67, `kitchen_sink` 0.50 -> 0.26; `bounce_box_2k` and
  `hit_handlers_2k` (something near every bullet) unchanged. Painting the maps
  (three queries and arithmetic) instead of asking box by box (~300 queries) took
  them from 0.8 to 0.15 ms in a 10k battle; Godot's own physics is ~0.1 ms there,
  so an own collision solver would win nothing.
- Never write one instance of a MultiMesh that `set_buffer` fills
  (`set_instance_transform_2d` / `set_instance_color`): the first such write
  after it makes Godot read the whole buffer back from the graphics card (both
  renderers, 4.5 and later: `_multimesh_make_local`), a stall per fresh volley.
  Volleys write `batch_buffer` (`draw_bullet`, `hide_bullet`) and
  `queue_upload()` once: after the sweep, or at the end of the frame outside
  it. `hit_handlers_2k` tick 0.45 -> 0.38 ms, headless.
- `move_to_front` on every pooled reuse costs O(volleys): Godot renumbers the
  siblings per move and sends one `canvas_item_set_draw_index` per volley per
  frame. `BulletFactory2D.newest_volleys_on_top` off skips it: `emitter_storm`
  with culling 2.05 -> 1.5 ms, `multi_spawner_pooled_8x` ~-8%.
- An area that joins the space inserts its enabled shapes into the broadphase
  AT ONCE (`area_set_space`); a shape enabled or moved later is queued until the
  step, or until any `body_test_motion` (`move_and_slide`). So a shape that must
  not be there is disabled BEFORE the join: pre-warming 40000 bullets went from
  166 to 17 ms, and three 20000-bullet rings on one spot from aborting Godot to
  2 ms frames (culling on).

## 16. Inspector groups and serialization locks

- Each spawner lays out its own inspector (locked by
  `spawner/test_spawner_inspector_layout.gd`): PatternSpawner2D binds the
  shared accessors but registers NO property; every concrete class calls
  `bind_spawner_group(cls, group, skip, sound_entry_class)` per shared group
  (`spawner_property_binder2d.hpp`) in its own order. BulletSpawner2D: Setup,
  Bullets, Patterns, Shape Burst, Shooting, Time, Spin, Randomization, Bullet Colors,
  Homing, Orbiting, Formation, Flocking, Splitting, Emitter Bullets, Escorts, Clash, Graze, Sound,
  Preview, Movement, Performance. LaserSpawner2D: Setup, Lasers, Patterns,
  Shooting, Time, Spin, Randomization, Laser Targeting, Clash, Graze, Sound,
  Preview, Movement, Performance (it leaves out the collision ring and the
  bullet scale knobs). A shared property carries the same group, type and
  hint on both (sound_effects excepted: each names its own sound class). Docs
  describe members on the concrete classes (`[member BulletSpawner2D.x]`,
  never `PatternSpawner2D.x`). Spawn data (`BulletVolleyData2D`): Bullets, Appearance,
  Movement Speed, Bullet Rotation, Wobble, Gravity, Bounce and Ricochet,
  Movement Pattern Paths, Homing, Collision, Attachments, Sprite Effects,
  Rendering and Material. No duplicate titles, no ungrouped property
  (`volley/test_volley_data_inspector.gd`).
- Patterns: `pattern_source` + `helper_bullets_amount`, then a
  `Transform` subgroup, one `ADD_SUBGROUP("Ring", "helper_ring_")` per shape
  (prefix stripped in the inspector), `Outline Layers` last. The inspector
  EJECTS a property whose name lacks the subgroup prefix
  (`test_every_prefixed_subgroup_member_carries_the_prefix`). Mind
  overlapping prefixes (`helper_star_polygon_` vs `helper_star_`).
- ADD_PROPERTY BEFORE its bind_method is SILENTLY dropped by ClassDB (the
  runner flags the `class_db.cpp` error). Moving a property = moving its
  bind + ADD_PROPERTY paragraph (pattern knobs: move the table row).
- A setter whose field `_validate_property` reads MUST call
  `notify_property_list_changed()`.
- Gating: helper_* per pattern mode; homing/orbiting/movement/preview knobs
  hide while their switch is off; spin speed only in Continuous;
  amplitude/frequency only in Oscillate; burst_*/telegraph_sec only when on.
- Enum ids are serialized: renumbering silently repoints saved scenes.
  `pattern_source` ids and pool-key shape ids (`Circle:3,Rectangle:4,Capsule:5`)
  are locked. Saved property ORDER follows the bind order (an inspector
  reorg reorders `.tscn` lines: harmless, expected in diffs).

## 17. Documentation generation

- Order: close the editor → build → `GODOTPP_NONINTERACTIVE=1 python3
  tools/generate_xml_docs.py` → review `git diff doc_classes/` → fill every
  empty `<description>` → build (docs compile into the binary) → regenerate:
  the diff must be empty apart from escaping (`>` becomes `&gt;`).
- The doctool KEEPS descriptions of existing members, ADDS new members with
  empty text, DROPS removed ones and re-sorts alphabetically. Write `<`/`>`
  as `&lt;`/`&gt;`.
- A regeneration with zero diff proves the bound API matches the docs (use
  it after big refactors).
- BBCode: `[Class]`, `[method C.m]`, `[member C.p]`, `[signal C.s]`,
  `[param x]`, `[constant C]`, `[enum C.E]`, `[code]`, `[codeblock]`, `[b]`, `[i]`.

## 18. tools/ catalog

- Editor and agent helpers (shared with the Godot++ template): `editor_configs.py`
  (+ `editor_tasks.json`: this repo's button list), `api_lookup.py`, `run_godot.py`,
  `link_godot.py`.
- `setup.py`: interactive menu (Godot paths/versions, project folder,
  rename, icons, docs, builds, profiles, LTO, export zip, tutorials).
- Versions: `godot_versions.py` (THE table, shared with the template: per Godot minor version the
  Emscripten of the official web templates (build-containers `Dockerfile.web`: 4.5 4.0.10, 4.6/4.7
  4.0.20, 4.8 6.0.12; NOT godot's `web_builds.yml` EM_VERSION, which is its CI), the Android NDK /
  SDK / build-tools and JDK of Godot's Android templates (`config.gradle`: 4.5 r28b, 4.6+ r29), the
  macOS / iOS minimums and the GUT release; sources in its docstring). `build-plugin.yml` reads it
  (`--github-output`), `apple_helpers.py`, `emscripten_versions.py` (emsdk lookup) and
  `change_godot_target_version.py` (prints the new target's row) too. A new Godot = one row
  (in both repos) + `python3 setup.py versions --readme`.
- Web: `compile_web_build.py` (refuses a mismatched emcc, `emscripten_versions.py`). The
  build uses the row of `config.json`'s Godot (4.5: the minimum): measured 2026-12-07, the
  4.0.10 release `.wasm` (threads on and off) loads and fires in headless Firefox under the
  official 4.7.2 (Emscripten 4.0.20) and 4.8-rc2 (6.0.12) web templates.
- Build: `compile_debug_build.py` / `compile_release_build.py` (both write
  the build stamp on success) / `clean_build.py` / `select_build_profile.py`
  / `edit_build_profile.py` / `change_lto_mode.py` / `toggle_editor_target.py`
  / `toggle_debug_symbols.py` / `toggle_reloadable.py`.
- Verification: `run_tests.py`, `run_release_tests.py` (builds template_release, swaps it in for the
  installed debug library, runs the suites, always restores it; restores compile_commands.json),
  `lint_tests.py`, `api_snapshot.py` (§7.4),
  `probe.py` (a GDScript snippet as a BlastTest body against the built
  plugin; `probe(label, value)` lines stream to
  `test_project/test_results/probe_output.txt`, the errors it caused are
  listed, the probe suite is always deleted; §2.2),
  `check_portability.py` (GCC -Wpedantic -Wnarrowing syntax pass over every
  src TU, std:: names without their own header include, non-ASCII literals
  outside String::utf8: the Windows-only failures, caught on Linux),
  `test_inventory.py` (save/diff every test name with its assert count:
  proves a suite merge or helper move lost nothing; §8.8),
  `format_code.py`, `run_benchmarks.py`, `compare_nodes_vs_plugin.gd` (the
  README's node-per-bullet comparison: `godot --headless --fixed-fps 60 --path
  test_project --script ../tools/compare_nodes_vs_plugin.gd -- <nodes|plugin> <n>`;
  keep the README table in step when it changes), `run_editor_smoke.py` (headless
  editor + @tool probes in `test_project/tests/editor_smoke/`, run on a
  throwaway COPY of the project; probes act only with `--blast-editor-smoke`),
  `run_sanitizer_tests.py` (ASan / UBSan objects from compile_commands.json
  under `test_project/test_results/sanitizers/`, swapped in for the installed
  library and always restored; ASan is preloaded with a shim that drops
  Godot's RTLD_DEEPBIND; leak gate off: a sanitizer runtime makes every file
  report Orphan StringNames; wall-clock budgets scale through
  `BLAST_TIME_BUDGET_SCALE` / `BlastTest.time_budget_ms`). Killed midway it
  cannot restore: the installed library stays instrumented (`nm -D -u <lib> |
  grep __asan`); copy `test_results/sanitizers/<name>/original.so` back. Under
  ASan 6 jobs take ~6 GB: pass `--jobs 6`, and run nothing big next to it.
- Showcase (`tools/showcase/`): `run.sh <out> <frame> <keys> <scenes...>` runs scenes in a real window and builds a contact sheet (`shot.gd`: screenshots at physics frames, held keys, an optional driver script with `step(tree, scene, frame)`; drivers in `drivers/`, `abuse.gd` restarts and changes scenes mid-fight); `check.sh [scenes]` verifies every property name written in a `.tscn` (`check_scenes.gd`: an unknown property in a hand-written scene is silent in Godot); A `--script` path is resolved against the PROJECT: pass an absolute path.
- Extra projects: `sync_project_folders.py` copies the built addon into every
  `extraProjectFolders` entry of `config.json` after each successful build
  (missing or non-Godot folders are skipped with one line); `manage_extra_folders.py`
  (setup.py menu) edits the list.
- Config: `select_godot_path.py`, `select_godot_project.py`,
  `change_godot_target_version.py`, `update_godot_cpp.py`,
  `config_manager.py` + `config.json` (machine state), `paths.py`.
- Plugin: `renaming.py`, `update_icons.py` (copies `icons/*.svg`, named exactly like the class,
  into the addon and writes the `[icons]` block of the .gdextension; it clears only those icons'
  import cache: re-import the project afterwards), `export_plugin.py`,
  `check_release_package.py` (the release workflow runs it on `addons/<name>` before zipping:
  every manifest path present, `reloadable = false`, no `template_debug`, no build leftovers, and
  every binary READ: architecture = its name, 64-bit Android 16 KB pages, macOS universal, Apple
  `@rpath` install names, macOS / iOS minimums of the manifest's Godot, iOS `MinimumOSVersion`,
  web side modules). Facts it caught (2026-12-07): the Linux arm32 build was arm64 (godot-cpp adds
  no arm32 flags: `scons_build_helpers.py` now cross compiles with `arm-linux-gnueabihf-`), the
  macOS build needed macOS 26 (the runner's SDK: `apple_helpers.py` `APPLE_MIN_FOR_GODOT` sets
  `macos_deployment_target` / `ios_min_version` from config.json's Godot), the iOS framework kept a
  relative install name (Godot's iOS export embeds a `.framework` as is, so dyld could not find it),
  `generate_xml_docs.py`, `gdextension_file_helper.py` (its target-project sync never creates a
  missing project: `tools/config.json` holds a developer's machine path, which a CI runner lacks), `apple_helpers.py`,
  `git_helpers.py`, `scons_helpers.py` + `scons_build_helpers.py`,
  `tutorials.py`.
- Shared with the Godot++ template, byte for byte (fix both): `SConstruct`,
  `scons_build_helpers.py`, `apple_helpers.py`, `check_release_package.py`, `ci_build.py` (CI
  builds: a summary instead of every compile line, the error lines and the full log artifact on
  failure, the SCons cache pruned to the files the build used, one cache per target and branch;
  `godot_versions.py`, `load_check.py` + `runtime_check/` + `export_templates.py` (the load check:
  `PluginLoadCheck_blastbullets2d` in `register_types.cpp` prints "Plugin successfully loaded on
  <OS>, <arch>, Godot <version>: blastbullets2d" in CI or with `-- --godotpp-load-check`; internal,
  no doc page), `.github/scripts/install_godot.py` + `godot_matrix.py` + `check_build.py`, and
  `.github/workflows/build-plugin.yml` (the runtime check runs in EVERY build job, never
  optional: the library the job built is exported for exactly its platform and architecture in a
  fresh project and run, on each Godot version `godot_matrix.py` picks: Linux x86_64 (+ xvfb
  window) / x86_32 / arm64 / arm32 (qemu-user), Windows x86_64 / x86_32 / arm64 (built natively on
  `windows-11-arm`), macOS arm64 + x86_64 (Rosetta), web in headless Chromium, each Android ABI in
  an emulator (arm32 and x86 on API 30: the x86_64 images of API 31+ have no 32-bit ABIs), iOS
  through xcodebuild; merge and release need every build job);
  `.github/workflows/retry-unstarted-jobs.yml` re-runs a run whose every failed job GitHub never
  started ("not acquired by Runner", no free macOS runner), twice at most, never a real failure),
  `export_test_project.py` (the test project zip: git-tracked files minus
  `tools/test_project_zip_exclude.txt` (suites, GUT, benchmarks, snapshots), the packaged addon in
  `addons/blastbullets2d/`, README + LICENSE; excluded editor plugins leave `project.godot`; a
  `res://` reference to a missing file fails the export; CI artifact `test_project_unzip_me`).
  `build-plugin.yml` also publishes a GitHub release: push a `v*` tag (draft) or set the `release_tag` input; both zips are attached. `threads` defaults to `yes` like godot-cpp (until 2026-12-07 it was `no`: every desktop build
  compiled godot-cpp without `THREADS_ENABLED`, its `Mutex` a no-op; snapshot IDENTICAL after the
  switch, the plugin itself takes no locks). SConstruct refuses a config.json `godotVersion` that
  disagrees with the manifest's `compatibility_minimum`. Apple framework assembly is `NoCache`: a
  cache hit skipped deleting the temp `.dylib`, which then shipped (caught by the package check).

## 19. Final report template

End every task with:
1. What changed (per area), with the commits.
2. Bugs found and fixed, each with the test that pins it, as one row per
   fix: `commit | E1 source | E2 reproduction | E3 siblings checked |
   E4 pins checked | E5/E6 notes` (§2.1). A refuted claim gets the output that
   refutes it.
3. Verification: suite (`ALL n TEST FILES PASSED`), `--self-test`, format
   check, snapshot diff (IDENTICAL or the listed intended deltas), benchmark
   gate + the notable deltas.
4. Big-O of the touched paths (per tick, per spawn, per call).
5. A ratings table (stability, performance, code clarity, test coverage,
   docs) with one line of justification each.
6. Open questions for the user (contract changes you did NOT make).

## 20. Graze (`GrazeZone2D`, volley stage, spawner group)

A bullet grazes ring k of a zone when its motion during one tick (segment
start -> end, swept: fast bullets never skip a ring) comes within ring k's
effective radius (`ring_<k+1>_radius` + bullet bounding radius when
`count_bullet_size`) of a zone target. Detection is math in the tick, never
physics (no layer/mask setup, deterministic under `debug_advance_time`).

### 20.1 Pieces

WHO grazes is decided in ONE place, never in the zone: the spawner's Graze
group (`graze_target_source` + knobs) for spawner volleys, the group passed
to `graze_set_zones(zones, target_group)` for factory volleys. A zone only
says HOW (rings, regraze, bullet size, preview color). Every zone of a volley
rings the same targets.

| Piece | Where | Notes |
|---|---|---|
| Zone config | `data/graze_zone2d.*` | 1..4 rings (fixed `ring_N_radius`: inspector-safe), `regraze` (Once 0 / After Exit 1, serialized), `count_bullet_size`, `preview_color`; every accepted change emits `changed`. No targeting or runtime preview property (the spawner's `graze_preview_during_runtime` is the only runtime ring preview) |
| Target filter | `core/node_scan2d.hpp`, `core/graze_targets2d.hpp` | `target_node_usable2d` (THE filter, homing too): `target_node_present2d` (Node2D in tree, not queued, finite, same World2D: the per-tick check between scans) + never a preview layer + never inside a factory (`node_in_bullet_factory2d`: one `is_ancestor_of` per `BulletFactory2D::factories_in_tree`, no ancestor walk); `collect_graze_targets2d`: group members (+ filter group), tree order, no cap; shared by every source AND the previews. Point targets (Mouse, Global Positions): id = `GRAZE_POINT_TARGET_BIT` (bit 63, never set for a Node) + index; never looked up in ObjectDB |
| Target lists | `factory/graze_detector2d.*` | `GrazeDetector2D`: the factory owns one (a list per group, every tick) for factory volleys; each spawner owns one (`std::shared_ptr`, shared with every volley it armed) and hands out the factory's list while it is Node Group + no filter + interval 0. `GrazeTargetList2D`: growable, stable slots (`slot_of` hash, free-slot reuse, per-slot change serials), one list per (factory, group) (a `BulletTargets2D` read by the bullets of two factories never rescans at their switches; idle lists of a factory go after 600 of its sweeps, a gone factory's at the next new list), membership rescanned per `update_interval` (factory `graze_clock`), positions once per sweep, re-validated within a sweep when the factory's user-code epoch moved, x-sorted test view past 8 targets |
| Arming + dispatch | `bullet_volley/bullet_volley2d_graze.cpp` | `graze_set_zones(zones, group)` (factory volleys; empty group refused), `graze_arm_from_spawner` (C++), `graze_target_list()`, `prepare_graze_tick` (reads the list in place; copies only <= 8 targets inline or a view without its owner spawner), `dispatch_graze_events` |
| Per-bullet stage | `bullet_volley2d_tick.cpp` | `step_graze`: the swept distance to the targets once per bullet (inline loop, or a binary-searched x slab), then each active zone's outer radius; `graze_visit` (`_NO_INLINE_` slow path) per zone |
| Spawner | `bullet_spawner/pattern_spawner2d_graze.cpp` (sources), `bullet_spawner2d.cpp` (arming) | Graze group: `graze_target_source` (Node Group / Node Path / Node Name / Node Children / Mouse / Global Positions, serialized 0..5) + `graze_node_group`, `graze_global_positions` and the other knobs (homing's name matching via `core/node_scan2d.hpp`), `graze_update_interval`, `refresh_graze_targets`, `resolve_graze_targets()`, arming in `shoot_once` before `pre_shoot` (with sound, flock, split; a `pre_shoot` handler's own arming sticks), ring preview (a RenderingServer canvas item on the spawner's canvas, `refresh_graze_preview`; never a node, never saved) |

### 20.2 Contract (pinned by the `*graze*` suites)

- Signals `bullet_grazed(target, volley, bullet_index, zone, ring_index)` and
  `bullet_graze_exited(target, volley, bullet_index, zone, deepest_ring_index)`,
  same payload on spawner and factory, live after the move (tick order §11.2).
  Bubbling: owner spawner first (while alive), then the factory ALWAYS.
- Rings touched in one tick fire largest radius first (equal radii by index).
  Once: each ring once per bullet life (per zone, shared by its targets).
  After Exit: leaving the zone re-arms its rings.
- A visit = inside the outermost ring of any zone target. It belongs to one
  target (anchor slot = target of its latest new graze). Exit fires once per
  visit that grazed, naming that target. Killed/cleared/expired/frozen
  bullets never exit; a wake starts a fresh visit; a vanished anchor moves
  the visit to another target the bullet is still inside, else ends it
  silently; a zone losing every target ends its visits silently. A target
  keeps its slot while others come and go; a new list (source switch, new
  group) re-anchors every open visit the same way.
- Targets: Node Group (default; `graze_node_group`, EMPTY by default: the
  developer names it), Node Path, Node Name, Node Children, all filtered by
  `graze_filter_group` and THE target filter, NO cap, tree order (ties),
  never the spawner, never a factory or its nodes; the scans never find
  anything under the spawner, Node Group / Node Path may name its
  children. Membership rescans every `graze_update_interval`
  (0 = every tick: a joining target counts next tick); between scans
  positions stay live and a freed/queued target drops at once.
- Point sources: Mouse (the factory's `get_global_mouse_position()`, at
  runtime only: the editor draws nothing) and Global Positions (every
  entry, finite by the setter). Read every sweep (no filter group, no
  interval), signals carry a null `target`, a visit follows its point's
  index, `resolve_graze_targets()` returns the points as Vector2.
  `refresh_graze_targets()` rescans now. Spawner settings are shared with
  its volleys (edits reach bullets in flight; orphans keep them and the
  nodes the paths last resolved); `release_life` drops them.
- Inside a sweep, a target freed or queued by ANY live handler of an
  earlier volley is never tested by a later one (its Once ring is never
  spent): `BulletFactory2D::note_user_code()` bumps the user-code epoch
  right before every live emit / timer callback in the tick and the lists
  re-validate when it moved. A NEW emit or callback site in the tick MUST
  call `note_user_code()` (`test_volley_graze_handlers` pins two sites).
- Dispatch drops events whose bullet epoch moved, whose zones generation
  changed, or whose node target is freed/queued (points never die); stops when the volley is freed
  or queued; a pause lets the batch finish; an early tick return keeps the
  queue for the next tick; `release_life` clears it.
- The owner spawner never grazes its own bullets. Volleys hold zone Refs and
  read them every tick (live edits reach bullets in flight); `release_life`
  unrefs them (weakref-tested).

### 20.3 State and limits

`graze_state`: one `uint16_t` per bullet per zone slot (`uint16_t`, not
`uint8_t`: char stores alias everything and would force reloads in the
loop). Bits 0-3 rings grazed, 4 inside, 5-6 deepest ring of the visit,
7 visit fired; `graze_anchor` (`uint32_t`, same indexing) is the visit's
target slot. Targets: no cap. Structural limits: 4 zones per volley, 4
rings per zone (`BulletVolley2D::MAX_GRAZE_ZONES`,
`GrazeZone2D::MAX_RINGS`). Per-bullet cost grows with the LIVE
targets only; past `GrazeTargetList2D::slab_min_targets` (8) a bullet tests
only the x-slab around its motion (`debug_set_graze_slab_min_targets`
forces either path; `test_volley_graze_slab` proves them equal).

### 20.4 Adding a zone option

A zone option is about HOW a graze is measured (who grazes belongs to the
spawner's Graze group: §20.5). Field + validated setter (emit_changed,
"GrazeZone2D: <prop> ..., keeping the old value.") + bind in
`graze_zone2d.cpp`; read it in
`prepare_graze_tick` into `GrazeTickZone2D` (never read the Resource per
bullet); cover it in `test_volley_graze_core` (mutation-checked); the data
setter sweep picks the setter up automatically; regenerate docs (§17).

### 20.5 Adding a graze target source

Append the id to `GrazeDetector2D::Source` AND `BulletSpawner2D::GrazeTargetSource`
(serialized: never renumber) + the hint string; knobs = member + validated
setter that ends in `apply_graze_detector_config()` (+ `notify_property_list_changed()`
when it gates), a `Config` field filled in `graze_detector_config()`, gating
in `_validate_property`, an empty-setting line in `_get_configuration_warnings`;
the scan is one `case` in `GrazeDetector2D::scan` (nodes go through
`graze_add_target2d` = THE target filter, never the spawner; a point source
emits `GRAZE_POINT_TARGET_BIT | index` ids and belongs in
`GrazeDetector2D::uses_points()`); add the source to the matrices:
`test_spawner_target_filter` (node sources), `test_spawner_graze_sources`
(the per-source contract) or `test_spawner_graze_point_sources`, then docs
(§17).

## 21. Sound (`SoundMix2D`, `BulletSoundData2D`, `LaserSoundData2D`, mixer, spawner Sound group)

### 21.1 Pieces

| Piece | Where | Notes |
|---|---|---|
| Mix part | `data/sound_mix2d.*`, `sound_mix_{declarations,accessors,binds}2d.inc` | `SoundMix2D`: HOW a sound plays (streams + stream mode, mix, spatial, audibility, limits, fades, ducking, priority, `follow`), a plain C++ base every sound resource inherits next to `Resource`; the `.inc` files generate its declarations, validated accessors (texts name `SOUND_DATA_NAME`) and binds in each class (hooks `SOUND_MIX_TRIGGER_BINDS()` / `SOUND_MIX_LIMIT_BINDS()` keep the inspector order). The mixer reads only `SoundMix2D` (`sound_resource()`, `sound_trigger()`, `sound_mix_of2d(obj)`) |
| Entry resources | `data/bullet_sound_data2d.*`, `data/laser_sound_data2d.*` | WHEN it plays: `BulletSoundData2D` (14 SOUND_ON_* ids; On Hit = a survived hit, On Destroy = the killing one, On Any Hit (13) = both, fired before the disable like On Destroy, ring/zone filters, volley-amount gate, `follow_bullet`); `LaserSoundData2D` (14 LASER_SOUND_ON_* ids: Shot 0, Telegraph 1, Charge 2, Fire 3, Active 4, Hit 5, Pierce Start 6, Pierce End 7, Wall Hit 8, Graze 9, Graze Exit 10, Finish 11, Ended Early 12, Despawn 13; ring/zone filters, `follow_beam`, `follow_point` Tip/Muzzle; the mix enums bound on it too). Both serialized: never renumber |
| Laser arming | `laser/laser_volley2d.cpp`, `_tick.cpp` | `sound_set_effects` / `sound_arm` take `LaserSoundData2D` only; `sound_fire(trigger, pos, beam, ring, zone)` at every event site (before the event's signal); On Active once per live beam per hitting tick at `sound_beam_point`; `charge_sounded` / `ended_early` reset in `begin_life`; a followed voice rides `beam_point` while `beam_sounds` (SoundFollowKind2D LASER_TIP / LASER_MUZZLE) |
| Volley arming | `bullet_volley/bullet_volley2d_sound.cpp` | `sound_set_effects` (factory volleys), `sound_arm_from_spawner` (spawner volleys); trigger sites call `sound_fire`, On Flight calls `sound_fire_flight` from the tick |
| Factory hatch | `factory/bullet_factory2d_sound.cpp` | `sound_offer` (volleys and spawner), `play_sound` (manual), debug readouts |
| Mixer | `factory/sound_mixer2d.*` | Channels per resource (shared by every spawner using it), bounded per-sweep candidates (nearest wins), voice pool (one AudioStreamPlayer2D per voice, polyphony 1), `flush` at the end of the factory sweep |
| Spawner | `bullet_spawner/pattern_spawner2d_sound.cpp` (entries, listeners), `bullet_spawner2d.cpp` / `laser_spawner2d.cpp` (arming) | Sound group: `sound_effects`, `sound_volume_db`, listener source (`TargetSource2D`, THE target filter), On Shot / On Telegraph. Each spawner type names its entry class through hooks (`sound_entry_class`, `sound_entry_of`, `spawner_sound_trigger(SpawnerSoundEvent2D)`, `shot_noun` for the warnings) and `bind_spawner_group(..., sound_entry_class)` types the array hint: a spawner refuses the other class |
| Cosmetic RNG | `core/cosmetic_rng2d.hpp` | PCG32 for mix and effect-layer rolls only; gameplay keeps Godot's global RNG |

### 21.2 Contract

- Zero cost until armed: a trigger site tests one mask bit; an unarmed volley makes no offers.
- Audibility (distance, camera view) is judged at offer AND again at `flush` against the listener as it stands then, so a listener moved by a handler mid-sweep silences that sweep. The per-sweep offer cache is only an optimization of the offer-time check.
- Offers never play inside the sweep: `flush` plays the winners after every volley, effect and timer of the sweep (at most one tick of latency).
- The entries of one sweep start in the order they were first heard, never in the channel map's order (it follows object ids: the last free voice went to another sound in another run).
- A channel's `min_interval_sec` and `max_voices` are shared by every spawner and volley using the resource. Nearest wins each sweep.
- Fading voices hold their pool slot but never count toward `max_voices` and are never restarted. A full pool steals the oldest fading voice first, then starts the oldest live voice's fade (that one play waits one sweep).
- `pitch_scale` / `pitch_min` / `pitch_max` stop at 1000: Godot's audio mixer never finishes a looping stream at ~1e8x speed (plain AudioStreamPlayer2D nodes too), a typo like 1e9 froze the game for tens of seconds (pinned in `test_sound_data_contract`).
- `follow_bullet`: one live voice per bullet and entry; the voice rides the bullet and fades when the bullet ends. `follow_beam` (lasers): one voice per beam and entry, riding its tip or muzzle; it fades when the beam is spent or the laser ends.
- Every laser event offers its trigger once (`sound/test_sound_laser.gd` compares offers with the signals); On Finish and On Ended Early exclude each other; the offer log names the class (`sound_class`) and the event `position`, and the MixLedger counts laser offers as `laser_offer:<id>`.
- Cosmetic rolls (volume, pitch, pan, chance, stream picks, effect starts) draw from `CosmeticRng2D`. Tests reseed it with `BulletFactory2D.debug_seed_cosmetic_rng`.

### 21.3 Cost and open work

- Per tick, On Flight offers once per live bullet. A followed bullet also scans the voices of its entry (O(voices)) per offer. Measured with `sound_flight_10k` (10k bullets, followed hum): tick p50 2.03 ms before the per-sweep offer cache, 1.26 ms after (plain 10k flight is about 0.28 ms). `sound_hit_storm` (On Hit on every wall hit) is unchanged at about 0.15 ms tick.
- Ducking ranks the busy voices once per sweep (one sort, O(V log V)); equal priorities never dip each other. Duck timing: a duck applies on the sweep after its voices start.
- Offers still do per-bullet work (channel lookup, candidate copy, follow dedup over the entry's voices). The per-sweep cache removed the engine calls; the rest is the next target if the flight cost matters.

### 21.4 Tests

`test_project/tests/sound/` (17 suites, `test_sound_laser` for the laser triggers, `test_sound_rng_isolation` among them; `test_sound_reentrancy` pins user code inside the sweep). Mixer rules live in `test_sound_mixer_unit`, flight and hum rules in `test_sound_flight`, spatial and camera in `test_sound_spatial_limits` and `test_sound_camera`.

## 22. World controls (time scale, despawn bounds, randomization, pickups)

### 22.1 Time scale

- One bullet-world clock: `BulletFactory2D.time_scale` (default 1, 0 = frozen, still processing).
  A volley ticks on `delta * factory.volley_time_factor(volley)` = factory scale x its owner
  spawner's `time_scale` (only while that spawner lives and `time_scale_affects_volleys` is on;
  orphans, factory-spawned and pooled volleys use the factory scale alone). Custom timers use the
  same factor. One-shot effects (`age_fx_effects`) use the factory scale only.
- A spawner's own clock (`BulletSpawner2D::get_process_time_scale`) = hitch-clamped delta (0.5 s)
  x spawner scale x factory scale, clamped to 0.5 s again after the scale; every countdown, spin
  and the Path2D movement run on it. Scale 0 freezes everything and resumes with the exact
  remaining time; large scales stay bounded by that second clamp (one frame never runs a
  month-long scaled step) plus the existing caps (8 shot pulls per frame, 64 movement legs).
- Real time on purpose: `graze_clock` (target rescans), sound fades/intervals/`min_interval_sec`.
  Opt-in: `BulletSoundData2D.pitch_follows_time_scale` (pitch x scale, paused below 0.01; a pause
  is re-asserted every sweep because Godot drops one requested before the playback registers).
- Attachments: `BulletAttachment2D` multiplies `speed_scale` of descendant particles, animated
  sprites and animation players (originals in node meta, restored exactly at 1.0) and calls
  `on_time_scale_changed`; the factory pushes the volley's factor once per change
  (`apply_attachment_time_scale`), released attachments go back to 1.0.
- Physics interpolation needs nothing: prev/cur are copied once per tick, so any scale is smooth
  (`volley/test_volley_time_scale_interpolation`).

### 22.2 Randomization (spawner, applied at shot time)

- Group "Randomization": scale (Off/Uniform/Per Axis), rotation and position jitter, speed
  multiplier, `bullet_random_seed`. Randomized by the same rules but shown in their own groups:
  `spin_random_start_phase` (Spin) and the timing ranges `shoot_interval_max_sec` /
  `burst_interval_max_sec` / `telegraph_max_sec` (Shooting).
- Rules: min/max pairs are never validated against each other (normalized at use: scene loading
  sets min before max); every knob off draws nothing from the global RNG; seeded rolls are a pure
  SplitMix64 hash of (seed, shots fired, channel, bullet index) so channels never share numbers;
  unseeded rolls use Godot's global RNG; the pattern, preview, bake cache and
  `collect_spawn_transforms()` never see the rolls (they run in `shoot_once` after the collect).
  The speed multiplier is applied once after the spawn (`BulletVolley2D::apply_speed_factors`);
  nothing changed in the tick.
- Roll order per bullet (`ShotRandomizer2D::apply`): turn, then scale along the bullet's own
  (turned) axes, then jitter. Scaling first and turning inside the scaled frame skewed the basis
  (the volley then silently recomposed it). `BulletPatterns2D.randomize_transforms(transforms,
  settings, seed, shot_index)` is the same roller for scripts (the spawner's setting names and rules;
  seeded = exactly the spawner's shot `shot_index`).

### 22.3 Pickups

- `BulletPickupData2D` (look, burst, magnet, collection, optional collision) is converted into
  one `BulletVolleyData2D` (cached, dropped on `changed`). Entry points all end in
  `BulletFactory2D::convert_to_pickups_impl`: validate (pickup, busy latch, target) -> snapshot the
  sources (read-only) -> spawn one pickup volley per `pattern_max_bullets()` chunk -> only then
  disable the sources under the busy latch (a refused spawn never costs a bullet) -> signal.
- A pickup volley carries `pickup_data` and `pickup_time_scale_owner_id` (both cleared in
  `release_life`, so a pooled volley is plain again). `motion_mode`: Burst And Magnet (initial
  velocity + `linear_drag`; at `magnet_delay_sec` the tick hook `maybe_begin_pickup_magnet` ends the
  drag and sets acceleration/max speed), Keep Bullet Motion (each pickup keeps the source's speed,
  top speed, acceleration: `PickupSeed`), Custom (the developer's `speed_data`/`curves_data`; only
  the heading comes from the source). Steering is the normal homing after `magnet_delay_sec`
  (`homing_take_control_of_texture_rotation` must be on or nothing turns). Collection = the homing
  reach event routed to `collect_pickup_bullet`, or a touch with `collect_on_collision` (hook in
  `handle_bullet_collision`, before bounce/counters): signal, then `collect_callback`, then
  sound/effect, then the bullet leaves. Pickup volleys use `bullet_max_collision_count = 0`: a
  touch never kills one. Poses that overflow float32 fall back to the source pose
  (`pose_is_usable`). Pickups are owned by the factory and never converted again.
- `magnet_radius` > 0: a pickup waits until its target is near, then follows for good
  (`pickup_pulled`, one byte per pickup, empty without a radius; `pull_near_pickups` once per tick
  while anyone waits). The range is the volley's `homing_lose_range_px` (a pulled pickup ignores
  it; a script sets it to 0 to pull all). `drift_velocity` is the volley's inherited velocity, so
  every motion rule and the aim know it. `keep_upright` = still rotation data.
- The homing reach test is SWEPT: `try_to_emit_bullet_homing_target_reached_signal` gets the
  pre-move origin and the move, and tests the closest point of the segment (a fast bullet or
  pickup cannot fly through the threshold circle in one tick).
- Despawn bounds: a culled bullet fires `EFFECT_ON_DESPAWN` / `SOUND_ON_DESPAWN` and the factory
  signal `bullets_despawned` (positions captured only while connected); `BulletVolleyData2D.
  ignore_despawn_bounds` and `BulletPickupData2D.obey_despawn_bounds` opt out; a spawner whose
  muzzle (global position + spawn offset) is outside does not shoot or telegraph
  (`volley_skipped` "outside_despawn_bounds", opt-out `shoot_outside_despawn_bounds`).
  `clear_active_bullets` announces each volley through `bullets_cleared` like the area clears.
  Pre-warm pickup pools with `populate_pickup_pool(pickup, bullet_count, n)` (pool keys use the
  bullet count, which the pickup data alone does not have).
- Despawn bounds preview: a canvas item on the factory's canvas (`CanvasDrawItem2D`, never a node),
  created lazily outside `_ready` (the factory skips `_ready` in the editor); editor always,
  runtime only with `despawn_bounds_preview_during_runtime`.
- Tests: `factory/test_factory_pickups*` (looks, motion, targets, hardening, stability fuzz),
  `factory/test_factory_despawn_triggers`, `data/test_pickup_data_resource`,
  `spawner/test_spawner_time_scale`, `spawner/test_spawner_randomization`,
  `volley/test_volley_attachment_time_scale`, `sound/test_sound_time_scale`,
  `factory/test_factory_despawn_preview` (+ the `despawn_preview` editor smoke probe).

## 23. Flocking (`BulletFlock2D`, flock pass, spawner group)

Boids: every tick each flocking bullet steers by
`V = alignment * A + cohesion * C + separation * S` (radians per second),
measured where every flockmate stood BEFORE the sweep moved anyone (A = mean
flight heading of the flockmates within `neighbor_range`, C = mean offset to
them / `neighbor_range`, S = the summed pushes of the flockmates in
`separation_range` scaled to sqrt(strongest push x mean push), each pair
measured `separation_lookahead_sec` ahead along its own flight, push =
1 - gap / range capped at 2). A bullet keeps its speed, so V is a sideways
force: the heading turns at cross(heading, V) per second (never past V,
eased by `turn_smoothing_sec` turn inertia, capped by
`max_turn_rate_degrees`, faded in over the volley's first `blend_in_sec`).
Separation outranks homing: the pass also writes each bullet's crowding
(its strongest single push, 0..1) and `step_flock` gives back that share of
the tick's homing turn (`BulletStep2D::pre_homing`) before turning; a bullet with a heading is pushed
perpendicular to it, away from the side each flockmate is on (by the
bearing: full past 30 deg off the heading line, proportional inside; a
flockmate exactly on the line or stacked takes the bullet's golden-ratio fan
side). Measured with `tests/common/motion_probe.gd`: the old
target-heading turn (`1 - e^(-|V| dt)` of the angle) flipped crowded
bullets 180 deg per tick; the MEAN push alone was too weak to hold any gap
against homing (a homing swarm piled up as if there were no flock); the
strongest push alone made whole stacks turn in lockstep; strong pushes
without turn inertia chattered left-right at the cap.

### 23.1 Pieces

| Piece | Where | Notes |
|---|---|---|
| Rules | `data/bullet_flock2d.*` | weights (per second), ranges (edge gaps while `count_bullet_size`, the default: radius = half the quad's mean side x the bullet's scale; the grid cell then grows by the flock's largest bullet pair, decided in `solve()` after every volley is gathered), turn cap, `face_heading`, `max_neighbors` (0 = all), `update_interval` (s, 0 = every tick), `view_angle_degrees` (360 = all around), enum `Scope` (Per Spawner 0 / Shared 1 / Per Volley 2, serialized); every accepted change emits `changed` |
| Who flies together | `FlockConfig2D` (`factory/flock_solver2d.hpp`) | {flock, scope, enabled, captured owner id, serial}; the spawner owns one `std::shared_ptr` shared with every volley it armed (edits reach bullets in flight, orphans keep it); `flock_join` gives a volley its own |
| Arming | `bullet_volley/bullet_volley2d_flock.cpp` | `flock_set_config` is THE choke point (keeps `BulletFactory2D::flock_armed_volleys` exact): spawner arming, join, leave, `release_life`, PREDELETE (`force_delete` skips `release_life`) |
| Pass | `factory/bullet_factory2d_flock.cpp`, `factory/flock_solver2d.*` | in `tick_volleys` right after `snapshot_active_volleys`, skipped while nothing is armed or `time_scale` is 0; flock key = (resource id, scope kind, owner id / 0 / volley id); slots `base..base+amount` per volley, zeroed per pass; cell = max(range)/2, 5x5 block, own cell first then the 8- and 16-rings, starts rotating per bullet; per-flock ordinals make each flock bit-identical to flying alone |
| Turn | `step_flock` in `bullet_volley2d_tick.cpp` | after `step_homing`, before the curves; the volley reads its slice through `FlockView2D` {base, sweep, life, serial} (never a pointer) and only when all match; skipped for locked orbits and zero headings; after a turn the basis is ALIGNED to the new heading (absolute, unit rotation: a relative turn drifted when homing snapped the heading) when `face_heading` (unless rotation data spins the sprite) or when the rotation owns the heading (`adjust_direction_based_on_rotation`, or homing in transform mode: `update_homing` re-derives the heading from the basis) |
| Interval | `FlockSteerCache2D` in `BulletVolley2D::flock_cache` | `update_interval > 0`: each bullet recomputes when the factory's flock clock (bullet time) crosses its golden-ratio phase; between refreshes its slot is filled from the cache; written back after the solve; dropped with every membership change and every rules edit (`BulletFlock2D::rules_serial`, bumped with `changed`); an invalid entry (new, reused, woken) computes at once |
| Spawner | `bullet_spawner/bullet_spawner2d_flock.cpp` | Flocking group after Orbiting: `flock_enabled`, `flock`, `flock_scope` (hidden while off); an empty `flock` = `BulletFactory2D.get_default_flock()` (`effective_flock()`, also `flock_join(null)`); armed in `shoot_once` next to graze/sound, before `pre_shoot` (the first signal); `apply_to_live_volleys(LIVE_FLOCK)` arms owned volleys fired while off (or taken over by a script); setup warning for snapping homing |
| Presets | `data/bullet_flock2d.cpp` (`FLOCK_PRESETS`) | `Preset` enum (Custom 0, Swarm 1 = the defaults, Fly Together 2, Keep Distance 3, Tight Group 4); `apply_preset` / `get_matching_preset` back the editor-only `preset` property (never saved, so the setter walks skip it), `create_preset` is static; a preset writes the steering knobs only |
| Readouts | `bullet_volley2d_flock.cpp`, `bullet_spawner2d_explain.cpp` | `debug_get_bullet_flock_info(i)` (steering, neighbors, blend, radius via `flock_bullet_radius2d`, heading, facing); `BulletSpawner2D.debug_explain_features()` (one sentence per steering group + the setup warnings) |

### 23.2 Contract (pinned by the `*flock*` suites)

- Separate flocks never see each other; zero weights, out-of-range
  flockmates and a calm aligned flock are bit-identical to no flock.
- Frozen bullets and bullets beyond 2^30 cells are not flockmates; a
  negative speed flies along -direction (its flight heading counts).
- A handler mid-sweep that frees, leaves, joins, toggles or edits never
  steers with stale data (serial/life mismatch = no turn this tick);
  resource edits apply from the next pass.
- Spawner: turning flocking off stops it for bullets in flight (on resumes
  them); bullets fired while it was off never flock; `adopt_live_volley`
  leaves flocking alone.
- `debug_assert_no_dangling` fails when the armed count disagrees with the
  volleys holding a config, or a pooled volley still flocks.
- Field of view: flockmates outside the cone around the FLIGHT heading are
  ignored by every rule and the cap; stacked ones are always seen; a bullet
  without a heading sees all around. The cone test runs only below 360.
- A factory frees every tracked volley at teardown when a script moved one
  out of its subtree (its teardown would otherwise call into freed memory).

- Defaults (separation 10, alignment 1, cohesion 1.5, neighbor_range 150,
  separation_range 24, edge gaps, lookahead 0.2 s, turn cap 270 deg/s,
  turn inertia 0.1 s, blend-in 0.3 s, 32 neighbors); a homing swarm of 16 px
  bullets keeps 89% of them apart around one target point
  (`test_a_homing_swarm_keeps_its_distance`) were picked with MotionProbe sweeps (16 and
  128 px, random scale 1-2, 3-shot bursts, homing, wobble): no 180 deg
  flips, about 1-2.5 turn-side flips per bullet per second in crowds (a
  homing crowd at its target buzzes at about 5), sprites on the heading,
  clear gaps wherever the geometry allows. Fewer neighbors (16, 12) measured
  noisier (the sampled set changes per tick). Pinned by
  `volley/test_volley_flock_motion.gd`. The rule tests use
  `H.make_flock(...)` (count_bullet_size, blend-in, lookahead and the turn
  cap OFF) to pin the formulas alone.
- Bullet size per bullet everywhere: the flock radius (`flock_bullet_radius2d`), graze rings (`graze_visit` narrows the volley's largest radius, measured at arming, to the bullet's own scale; the fast reject keeps the largest) and the opt-in homing reach (`homing_reach_counts_bullet_size`: shape bound x own scale). Pinned through the real spawner path by `integration/test_feature_mix_matrix.gd`.
- Texture rotation is cosmetic for every feature that faces or steers by
  the basis (the basis carries heading + offset): pinned by
  `volley/test_volley_texture_rotation_paths.gd` (homing once turned by
  MINUS the offset and flew off course).

### 23.3 Adding a rule

A field + validated setter on `BulletFlock2D` (standard wording, emit
`changed`); read it ONCE per flock in `FlockSolver2D::group_for` into
`Group`; add its term in `solve()` (inside the candidate test if it needs
pairs, keeping the sums plain locals); a mutation-checked test in
`volley/test_volley_flock_rules.gd`; the snapshot `flock` section; docs (§17).

## 24. Splitting (`BulletSplitData2D`, capture, flush, spawner group)

A dying bullet bursts into `count` children: ONE new volley of exactly
`count` bullets per parent (one pool key, perfect reuse). `stages[d]`
(`BulletSplitStage2D`) splits generation d; the chain ends at the last stage
(or `max_depth` with `repeat_last_stage`).

| Piece | Where | Notes |
|---|---|---|
| Resources | `data/bullet_split_stage2d.*`, `data/bullet_split_data2d.*` | triggers (deaths: killing hit, lifetime, despawn, clear; non-lethal: bounce, survived hit, homing reached, graze; plus the `split_after_sec` timer; despawn, clear and the non-lethal ones off by default), `parent_survives` + `max_splits_per_bullet` (per-life `split_counts`; deaths always take the parent), count/chance/seed, direction (Fan 0 / Ring 1 / Random In Spread 2), speed (Multiply Parent 0 / Fixed 1 / From Spawn Data 2; Ramp/Random), offset, scale, `child_data`, keep flags, `fire_death_effects`; enum ids serialized; `EFFECT_ON_SPLIT` 8 / `SOUND_ON_SPLIT` 12 appended |
| Shared types | `factory/split_queue2d.hpp` | `SplitConfig2D` (chain + switch, shared like `FlockConfig2D`), `SplitArming2D` (graze/sound/flock snapshot, one per arming change of a life), `SplitRequest2D` (POD: never a volley pointer), `SplitCause2D` (signal ids, serialized), seeded rolls = SplitMix64 of (seed, generation, parent index, child, channel) |
| Capture | `bullet_volley/bullet_volley2d_split.cpp` | `split_capture` runs no user code and is called BEFORE every disable (the last disable pools the volley): lethal hit (after the handler), `disable_bullets_bulk(..., split_cause)` (lifetime, despawn, clears, timer, manual), `clear_bullet`; the non-lethal triggers go through `split_on_event` AFTER their handler (bounce and survived hit in `handle_bullet_collision`, homing reached and graze in their dispatchers) and re-check liveness after it (the parent's disable runs attachment callbacks). `split_arm` is THE choke point (`release_life` disarms). Pickup conversion, reset and free pass no cause |
| Flush | `factory/bullet_factory2d_split.cpp` | `_physics_process` after the timers, before the sound flush; works on a swapped-out batch (splits recorded meanwhile wait: one generation per sweep, never an endless chain); nothing drops the batch under it (only structural calls drop queued splits and emitter shots, refused inside its handlers); `split_max_children_per_sweep` carries over in order; `split_max_pending` (default 100000, 0 = no cap) bounds the queue: `split_has_room()` in `split_capture` drops a new split past it (one warning per overflow, `dropped_total`); children of the parent's data spawn from `split_child_template` (per-bullet arrays removed, cached per source until `changed`) and get the parent bullet's own spin/gravity/curves/wobble; `child_data` is used exactly |
| Spawner | `bullet_spawner/bullet_spawner2d_split.cpp` | Splitting group after Flocking; armed in `shoot_once` next to flock, before `pre_shoot` (the first signal), with the shot's spawn data; `split_configure_child_homing` re-aims children like a fresh shot |

Contract (the `*split*` suites, `integration/test_*_free_matrix`): exact
count at the death pose in the same sweep, first move next sweep; heal /
lifetime extension vetoes; routing like hits (spawner, factory, silent
orphan); pooled volleys never keep a chain (`debug_assert_no_dangling`);
reset/free drop queued splits; a handler freeing anything mid-flush is
survived. ASan found two use-after-frees while this was built (a member read
after the `life_time_over` handler; a drop after free_active's callbacks):
read nothing of `this` after user code before the liveness check.

## 25. Feature mixing (`MixLedger`, `FeatureMix`, cover suites)

Every feature crossed with every other one through the real spawner path,
checked by an oracle instead of hand-picked expectations.

| Piece | Where | Notes |
|---|---|---|
| Debug logs | `factory/bullet_factory2d_effects.cpp`, `_sound.cpp` | `debug_set_bullet_event_log_enabled` (every life start, wake and disable with its cause: hit, lifetime, despawn, clear, split, split_manual, pickup, collect, manual), `debug_set_sound_offer_log_enabled` (every `sound_offer` BEFORE audibility and limits), the effect log (now with `life`). One bool check each while off. A new disable path passes its cause to `disable_bullet_core` / `disable_bullets_bulk` |
| Oracle | `tests/common/mix_ledger.gd` | Bullet life intervals from the event log; rules: one death per life, every offer / effect names a live bullet of its life (closed that frame at the latest), death triggers match the death cause, signals see live bullets (it connects FIRST: attach before any test handler), `bullets_cleared` / `bullets_despawned` name bullets that left that way in the life they name; at most one ricochet a tick, and one more per shield that turned the bullet in it (`watch_zone`). `per_frame_limits` off where `debug_advance_time` ticks inside a physics frame |
| Catalog | `tests/common/feature_mix.gd` | 62 features (`FEATURES`), each = setup in `_configure`, timeline actions in `_act` (teleports 9-27, freeze 12/22, clear 24, pickups 36, orphan 50, park wake 100), proof in `_evidence` (`emitter`: the bullets fire a template whose bullets fire short lasers through a LaserSpawner2D). A run checks the ledger, books, finiteness and what is drawn every frame, then winds down (every bullet out, every volley pooled / parked / freed, every laser finished and pooled, no emitter shot queued); `run_twice` repeats it on the warm pool (no new volleys, the same deaths) |
| Suites | `integration/test_feature_mix_solo.gd`, `test_feature_mix_cover_{a,b,c}.gd`, `test_mix_{teleport,interpolation,animation,speed_curves,trigger_ledger}.gd` | Solo: each feature alone + evidence. Cover: a seeded greedy covering array (every pair, 8 features a mix) + the kitchen sink, sliced over 3 files. The `test_mix_*` suites pin the exact contracts of the named crosses |

Knobs: `MIX_SEEDS=<n>` soaks n cover seeds (~10 s per seed per file),
`MIX_ONLY=<seed>:<index>` reruns one mix, `MIX_SKIP=<f,g>` bisects. To find
where two runs part ways set `record_trace = true` on both and diff the
traces (a divergence is usually something keyed by instance id; mixes also
fix `homing_retarget_phase`).

Add a feature: a `FEATURES` entry (+ `NEEDS`), its setup, actions and
evidence; run the solo suite (the evidence must hold alone), then the cover
with `MIX_SEEDS=30`. A legit documented warning goes into `WARNING_OK` with
its reason.

Facts learned building it (each pinned):
- A volley dressed in flight (`set_look`) returns to the pool in the format it
  was fired in (`fired_in_look`): the `look` feature once made every plain shot
  after it miss the pool.
- A bullet changed by hand (teleport, wake, a spawner's muzzle shift) is in
  `multimesh.buffer` after the volley's next upload: the end of the sweep, or
  of the frame outside one (`BulletVolley2D::queue_upload`).
- A tick moves at the speed it sampled from the curves at its start; the
  curve clock advances after the move (`test_mix_speed_curves`).
- A Godot `Curve.add_point` without tangents eases in and out: use
  `TANGENT_LINEAR` points where a test computes speeds.
- Static bodies are hit only with `monitorable` on (documented).
- A manual split leaves like a clear (On Clear), a split by a non-lethal
  trigger silently (the children replace the parent).


## 26. Spawner architecture (PatternSpawner2D, BulletSpawner2D, LaserSpawner2D)

`PatternSpawner2D` (abstract, `bullet_spawner/pattern_spawner2d*`) owns WHERE
and WHEN to fire: pattern sources and preview, the Transform subgroup,
cadence (auto fire, budgets, bursts, telegraph, pattern lists,
`shoot_once_with`, `shoot_from`), spin, Path2D movement and `teleport`, time
scale, `process_callback`, placement randomization, countdowns, and the Graze
and Sound target settings. A derived spawner decides WHAT a shot fires through
the hooks (`shot_preflight`, `shot_prepare`, `fire_shot`, `needs_process_owned`
/ `process_owned`, `on_predelete_owned`, `on_teleported_owned` (every teleport:
riding lasers snap, carry shifts the rest), `append_*_warnings`, `payload_key`,
`preview_beam_length`, ...). `fire_shot` counts the shot (`volleys_fired`) and
emits the class's own fired signal; the skeleton then plays On Shot and
handles budgets and caps.

The base is assembled from parts (plain C++ members, each with its settings,
runtime state and pure logic; the host keeps the node, the tree and every
emit, and re-checks the parts' serials after user code):

| Part | Member | Holds |
|---|---|---|
| `ShotCadence2D` (`shot_cadence2d.*`) | `cadence` | WHEN: auto fire, interval ranges + reload jitter (its own RNG), budgets, `max_shots_per_frame`, bursts, telegraph, the pattern-list sequencer, `volleys_fired` (`count_shot()`, `next_shot_number()`) and the serials |
| `SpawnerSpin2D` (`spawner_spin2d.hpp`) | `spin` | the Spin group, the angle and the oscillation clock (`advance`, `reset`, `start_at_phase`) |
| `SpawnerMovement2D` (`spawner_movement2d.hpp`) | `movement` | the Movement group, the playback state, `epoch`, leg timing and easing |
| `SpawnerPreview2D` (`spawner_preview2d.hpp`) | `preview` | the preview look, the watched sources, the preview nodes (ids next to pointers) and the rebuild bookkeeping |
| `ShotRandomizer2D` (`patterns/shot_randomizer2d.hpp`) | `placement` | the placement rolls (also `BulletPatterns2D.randomize_transforms`) |
| `TargetSource2D` (`targets/target_source2d.*`) | graze / sound sources | WHO a feature finds, one detector shared with the volleys |

Bound accessors stay on the spawner (their error texts name `get_class()`)
and forward to the part; a part's enums carry the serialized ids, pinned by
a `static_assert` against the bound enum. A derived spawner fires through the
part's API (`cadence.count_shot()`), never its counters.

- Base errors name `get_class()` (BulletSpawner2D texts stay byte-identical).
- Register a derived class AFTER `PatternSpawner2D` in `register_types.cpp`
  (an extension class with a not-yet-registered parent makes every class
  after it fail to bind).
- `emit_on2d(Object*)` casts to `PatternSpawner2D` (the emit guard lives on
  the base), so every spawner type emits through its guard.
- Weapon presets (`weapon_presets2d.*`): a weapon is a function that makes a
  Dictionary of ordinary properties, resources new each time; `arm_with_weapon`
  takes out what is the user's (`keep_own_wiring`: masks, targets, custom data,
  draw order) and hands the rest to the setters. Its colors go over the finished
  Dictionary (`paint_bullets`, `paint_laser`): a weapon with a new kind of picture
  adds it there. A new weapon = the next enum id + a row at the END of its table;
  `spawner/test_spawner_weapons` walks all of them. The menu property is
  editor-only, like the presets of the resources.
- A shot that burns until it is put out (`LaserSpawner2D.keep_burning`): the base
  asks `fires_burning_shots()` / `has_burning_shot()`; while one burns no shot is
  due and no burst begins. The spawner puts it out in every way it can stop
  shooting (off, turret, new data, `on_exit_tree_owned`, `on_disabled_owned`,
  `on_predelete_owned`): a laser without an end must never be left alone.
- A virtual declared in the base and never defined links fine and crashes
  at extension LOAD: after every build `nm -D -u -C <library> | grep -i
  blastbullets2d::` must print nothing.

## 27. Lasers (`LaserData2D`, `LaserVolley2D`, factory lasers, `LaserSpawner2D`)

A laser is its own system (its data, runtime, signals and spawner), sharing
only what bullets share too (factory sweep, pause, time scale, graze target
lists, the sound mixer, the target filter, the emit guard).

| Piece | Where | Notes |
|---|---|---|
| Data | `data/laser_data2d.*` | type (Beam / Bolt / Curvy), size, phases (charge, grow, active (0 = until ended), fade), aim (Pattern / Track / Lock On), follow, sweep (+ arc), speed and wave, walls (`wall_mask`, `reflections`), hits (`collision_mask`, bodies / areas, `pierce_limit`, `hit_interval_sec`, `max_hits_per_beam`), looks (modulate, color ramp, body frames stretch / tile + scroll, `body_width_scale` (drawn only), `body_material`; five `LaserSpriteLook2D` slots `charge_look` / `muzzle_look` / `tip_look` / `pierce_look` / `wall_impact_look` (`data/laser_sprite_look2d.*`: frames + animation name, speed_scale, offset / rotation / scale turned with the beam while `align_to_beam`, modulate, z_index / z_as_relative, material, visible); a look's `changed` is passed on (connected once while any slot holds it); old saved names migrate in `_set`), presets (editor-only `preset`); gating per type / aim / walls / body mode |
| Runtime | `laser/laser_volley2d*.cpp` | one node per shot, a `Beam` per slot; `begin_life` / `release_life` (pooled by beam count); the tick: phases (zero-length phases pass in one tick, one `laser_phase_changed` per phase, `end_laser` announced at the next tick start) -> geometry (anchor frame = `PatternSpawner2D::get_shot_frame()` while following, aim, sweep, extension, a wall ray per segment) -> contacts (a rectangle `intersect_shape` per segment; a polyline tests groups of 8 segments with one box (their points' bounds + the half width) first and queries a group's segments only when that box touches something, walls (bodies on `wall_mask`) never targets, nearest first, `pierce_limit` cuts a beam / spends a bolt) -> graze -> wall reports -> finish. Bolts and curvy lasers share a head + trail model (the body is the newest `length` px of the head's path, tail to head); a head that cannot reflect off a wall, used up its pierce limit or left the despawn bounds is spent; all spent = finished |
| Signals | factory + `LaserSpawner2D` | `laser_phase_changed`, `laser_pierce_started` (always followed by its first `laser_hit`), `laser_hit` (repeats every `hit_interval_sec`, no burst after a hitch), `laser_pierce_ended` (only after a start; a freed target ends silently), `laser_wall_hit` (once per block), `laser_finished` (then pooled), `laser_grazed` / `laser_graze_exited` (owner spawner first, then the factory always), `laser_despawned` (a bolt or curvy head left the despawn bounds; not with `ignore_despawn_bounds`, which also lets the spawner fire from outside). A spawner laser signals on its spawner, a factory laser on the factory, never both |
| Lightning | `data/laser_lightning2d.*` (+ `lightning_properties2d.inc`, a property table), `data/lightning_texture2d.*`, `laser/lightning_arc2d.*`, `laser/laser_mesh2d.*` | `LaserData2D.lightning` (`LaserLightning2D`): the picture of a laser as an arc, never its hits. `LightningArc2D` builds two meshes per drawing: `glow` (halos, flares, untextured) and `arcs` (arcs and forks, then the cores). Everything random is a hash of (seed, beam, roll, bend): one moment is one arc, also between ticks; the seed comes from the cosmetic RNG, the clock is the laser's. The arc is pinned at both ends and at corners (over 10 degrees, 60 on a flown path). Its own canvas item under the laser's (`LightningLayer2D`). Ready-made textures are drawn once per resource. A new knob: a field in `LightningSettings2D`, a row in the `.inc`, a value in every shape preset (`shape_settings` + `same_shape`); sizes go through `sized()` (the renderer never gets a broken vertex: `LIGHTNING_SEEDS=<n>`) |
| Where a beam ends | `laser/laser_volley2d_chain.cpp` | `end_at_targets` (every hitting tick): `pierce_limit` cuts the beam at its last target (`Beam::cut_at`), `chain_jumps` at the first or the locked one, then `jump_on` adds the jumps as points of the beam (`Beam::chain`: ids and last places), so hits, graze, clashes, zones and drawing need no special case. A jump goes to the nearest target in a circle query; who followed a target last tick stays the next one while in range (no flicker). `keep_end` holds the end in a tick without hits (fading, ended by a handler). `strikes` (`strike_at`, `BulletFactory2D::strike_lightning`): Lock On without a length, the last place of a target that is gone. Nothing of it runs without a pierce limit, a chain or a strike |
| Draw | `laser_volley2d_render.cpp` | every body of a laser is ONE triangle array (`canvas_item_add_triangle_array`: a strip of left/right pairs per beam, mitered up to 90 degree turns, split at sharper ones, 8 color-ramp pieces over the length; `debug_get_body_mesh(fraction)` reports it), the point looks on their own clocks, each slot on its own RenderingServer canvas item (child of the laser's item, z / material per look, all five created together the first time a life has a look, freed in PREDELETE, cleared at every `_draw`) through `collect_look_marks` (shared by `_draw` and `debug_get_look_draws`); interpolation lerps muzzle / angle / length for a straight beam (a sweep stays on its muzzle), point by point for a polyline; `debug_get_draw_state(fraction)` reports exactly what `_draw` uses |
| Body looks | `look/laser_body_look2d.*` (+ `laser_body_look_properties2d.inc`), `look/laser_body_shader2d.*`, `laser/laser_body_strip2d.*` | `LaserData2D.body_look` (`LaserBodyLook2D`): the body painted by one shader (flames, ice, water, neon) in place of `body_frames` / `body_material`; the picture only, never hits. `LaserBodyStrip2D` builds the strip and its flares, lengths count in beam widths; one shader for all looks, one material per look (shared, live edits); the clock is the factory's. `debug_get_body_look(fraction)` reports the mesh |
| Events | `laser_volley2d_tick.cpp` (`fire_event`), `data/laser_effect_data2d.*`, `factory/bullet_factory2d_effects.cpp` (`fx_play_laser_effect`) | every laser event site calls `fire_event(event, pos, beam, ring, zone)` BEFORE the event's signal (no user code inside): the sounds (`sound_fire`) and the data's `effects` (`LaserEffectData2D`: trigger = the laser sound ids 2..13, at Event / Muzzle / Tip / Body (somewhere along the beam), `align_to_beam`; `effect` = a layer, `burst` = a `LookBurst2D` of `burst_size` px in `burst_color`, thrown after the lasers: `flush_laser_effects`). Laser-wide events (charge, fire, finish, ended early) play effects once per beam; effects go through the manual one-shot bakes (no cap: idle bakes of dropped layers are pruned in `age_fx_effects`), a layer that cannot play is latched per bake version (`fx_failed_laser_layers`, cleared on a full reset); the effect log rows carry `laser` / `beam` and the MixLedger counts them as `laser_effect:<id>` |
| Debugger | `debugger/laser_debug_layer2d.hpp` (the box data), `factory/bullet_factory2d_world.cpp` | while `is_debugger_enabled`, `refresh_laser_debug_layer` (after `tick_lasers`, no user code) collects `append_debug_boxes` of every listed laser into a canvas item on the factory's canvas (`CanvasDrawItem2D`, never a node); the boxes come from `laser_query_box2d` / `laser_query_half_width2d` (`laser/laser_geometry2d.hpp`), THE helpers of the contact query, so the overlay is what is tested; `debug_get_laser_debug_boxes` reads it |
| Factory | `factory/bullet_factory2d_lasers.cpp`, `_world.cpp` | `spawn_laser` (script) / `spawn_laser_span` (C++), `tick_lasers` after the volley timers (each laser with its own time factor), `redraw_lasers` in the interpolation pass, `clear_active_lasers`, `end_lasers_in_circle` / `_rect` (bombs: the body, half its width included, touches the area; no user code, legal in handlers), `populate_lasers_pool` / `free_lasers_pool` (+ `_deferred`; idle only), `reset()` frees lasers, teardown detaches them; `debug_check_lasers` in `debug_assert_no_dangling` |
| Handles | `laser_volley2d.cpp` | a pooled (or never fired) laser refuses EVERY write with one stale-handle error (`reject_stale_handle`, ClassDB-swept by `laser/test_laser_pooled_handle.gd`); the pool strips what a script added (`core/node_baseline2d.hpp`, shared with volleys: groups, metadata, node settings) and `custom_data`; graze dispatch stops when a handler re-arms or clears the zones (`graze_generation`); a vanished graze target hands its visit to another one inside; `set_beam_angle` restarts the draw history; bullet volleys are never laser targets (their areas carry no instance) |
| One laser's own look | `laser_volley2d.cpp` | `width_scale` (hits, graze and drawing; never the warning line) and `lightning_color` (arc, forks, glow; the core keeps its color), script-only, back to the default at the next life (`forget_own_settings`); `strike_lightning(from, to, data, color, width_scale)` sets both |
| Spawner | `bullet_spawner/laser_spawner2d.*` | Lasers (`laser_data`, `orphaned_lasers` Fade Out / Keep Firing / Hand To Factory / Remove, `max_live_lasers`, `keep_burning`: §26), Laser Targeting (None / Node Group (nearest per beam) / Node Path / Mouse (every frame) / Global Position / Node Name / Node Children (the homing and graze scans, THE target filter), filter group, retarget interval); arms graze and sound at the shot, `apply_to_live_lasers(LIVE_GRAZE / LIVE_SOUND / LIVE_HOMING)` re-applies them to lasers in flight (armed alike = untouched); a teleport moves riding beams (and, with carry, the others); `shot_inherited_velocity()` (shared with bullets) hands the spawner's motion to bolt and curvy heads (`Beam::drift`, bounced at reflections), beams ignore it; a `shoot_from` shot never follows the template; the preview draws each slot as its beam (arrows at `LaserData2D.length`, redrawn on every `changed`: `debug_get_preview_arrows`, editor probe `laser_preview_smoke.tscn`) |

Engine facts behind it (pinned in `integration/test_engine_facts.gd` and the
laser suites): `intersect_ray` / `intersect_shape` work inside the factory
tick; a body added to the tree is found by queries after one physics step
(tests `await idle(2)` after building targets); exact binary ticks (1/16 s)
make phase and interval tests land on their ticks (six 1/60 s steps sum to
0.0999...).

## 28. Emitter bullets (`BulletEmitterData2D`, emit queue, flush)

A flying bullet fires a template spawner's whole pattern (any
`PatternSpawner2D`: bullets or lasers) on its own schedule.

- `EmitterConfig2D` (`factory/emit_queue2d.hpp`): {data, template id, enabled},
  owned by the spawner and shared with its volleys (edits, a new template and
  the switch reach bullets in flight; orphans keep it); `emitter_set` gives a
  factory volley its own. `emitter_arm` is THE choke point (`release_life`
  disarms).
- The volley pass (`emitter_tick`, after the split timer): an O(1) gate on
  the earliest due time (and `BulletEmitterData2D::rules_epoch`, so a raised
  `max_shots` re-opens it); per live bullet at most one shot per tick, the
  schedule moves on after a hitch (no burst); a parked volley's clock holds;
  a wake re-enters the gate (`emitter_on_wake`). A shot is an `EmitRequest2D`
  (plain data: template id, pose with the aim, spin, velocity).
- `flush_emits` (after `flush_splits`): templates by id (freed ones skipped),
  `emit_shot_from` = `shoot_from` with the auto-fire error latch (a broken
  template reports once), `emitter_max_shots_per_sweep` carries over in
  order, `emitter_max_pending` drops with one warning; reset / free / teardown
  / orphan Clear-Remove drop queued shots.
- A spawner's template chain is walked (no depth cap, a visited set) before
  arming: a way back to the spawner is refused with one error.

## 29. Runtime control, colors, per-bullet lifetimes, scale-in, interpolation

- Code API without a spawner (`integration/test_code_api_parity.gd`): `BulletTargets2D`
  (`targets/bullet_targets2d.*`: from_group / from_node / from_children / from_name /
  from_positions / from_mouse, one spawner-less `GrazeDetector2D` shared by everything it arms;
  node and children sources name their nodes through `set_fixed_nodes`) goes wherever a target
  group went (`read_targets_argument2d`: graze_set_zones, sound_set_effects on volleys and lasers)
  and into `LaserVolley2D.track` (nearest target per beam per interval; the spawner's retargets skip
  a tracking laser). Volley and laser `time_scale`, `all_bullets_scale_speed` /
  `all_bullets_scale_life_time`, `detach_from_spawner`, `LaserSpawner2D.adopt_live_laser`, the
  factory listings by owner, `BulletPatterns2D.randomize_transforms` and
  `BulletVolley2D.homing_follow` (shared or per-bullet nearest target on the volley's clock, a queue
  replaced only when its front changes; the spawner's implicit updates (retargets, LIVE_HOMING, the wake arming) skip it, its explicit `home_live_volleys_to` / `clear_live_volleys_homing` end it) complete it.
- `BulletSpawner2D.apply_to_live_volleys(LiveVolleyGroup flags)` re-applies
  homing / graze / sound / flock / split / emitter to what it already fired;
  `home_live_volleys_to`, `aim_live_volleys_at`, `turn_live_volleys`, `set/scale_live_volleys_speed`.
  `LaserSpawner2D.apply_to_live_lasers` re-applies graze / sound / homing to its
  flying lasers through a (laser, id) snapshot with a spawner re-check after
  every resource PREDELETE.
- Per-bullet colors: `BulletVolleyData2D.use_bullet_colors` / `bullet_colors`
  (+ tile) switch the MultiMesh to 12 floats per instance (colors live in the
  batch buffer after the transform; transform passes write only their 8
  floats; the drained zero-fill keeps the colors). The format is part of the
  pool key (`VolleyPoolKey2D.use_bullet_colors`, `populate_bullets_pool` with
  a colors key pre-warms colored volleys). The spawner's Bullet Colors group
  hands one color per bullet to `spawn_volley_span` next to the transforms
  (spawn data untouched).
- Per-bullet lifetimes: `all_bullet_life_times` (+ tile), `set_bullet_life_time_left`,
  the spawner's `bullet_life_time_scale_min/max`. Deadlines run on a per-life
  `life_age` clock; one compare per tick until one is due.
- Scale-in: `scale_in_sec` / `scale_in_from`: spawned shrunk in
  `set_up_bullet_instances`, `step_scale_in` before `move_bullets` multiplies
  every basis by the growth (the own shape basis with `rotate_only_textures`).
  Graze's size bound (`graze_bullet_scale`) grows with it and with every
  setter that grows a bullet (`note_bullet_basis_grew`). Inside the window
  `set_bullet_scale` / `set_bullet_transform` set the FULL-GROWN size (drawn
  at the growth so far; readers report the drawn size), and split children
  and pickups are born full size (`full_grown2d`).
- Interpolation: `BulletFactory2D.physics_interpolation` Off / On / Follow
  Project (default); lasers redraw every frame while it is active.
- Shot timing (`BulletFactory2D::first_tick_lead`): a TIMED shot (spawner
  cadence: auto fire, burst steps, list entries, the telegraphed shot;
  emitter shots) knows how late it is (`set_shot_overshoot` from the timer,
  `EmitRequest2D::overshoot_sec`, emitter shots also posed back along the
  bullet's velocity) and what it fired gets `first_tick_lead` added to its
  FIRST tick: in a physics frame before the sweep `overshoot - step`, after
  it `overshoot`, in an idle frame `overshoot - fraction * step`. A positive
  lead passed under the time factor in force at the shot
  (`first_tick_lead_factor`, `BulletFactory2D::first_tick_delta`): a
  time-scale change before the first tick (a hit-stop) keeps the spacing. Streams
  sit exactly speed x interval apart at any interval (they were 10/10/15 px
  at 0.04 s, 300 px/s). `shoot_late(late_sec)` gives a
  script's own timer the same. Other manual and script spawns get no lead (deterministic
  for code that steps the factory). Measure stream spacing at an idle point
  after every volley's first tick (`spawner/test_spawner_cadence.gd`
  `_stream_gaps`): mid-frame, the newest volley has not had its first tick.
- `process_callback` Auto (the default): Physics while the factory
  interpolates, Idle otherwise, switched live from the running callback.
- Spawner factory fallback: an empty `bullet_factory_path` (nothing assigned)
  fires into the first factory in the tree that shares the spawner's
  World2D (one warning when several do); the cache resets on every
  ENTER_TREE (a reparent may change the world) and is re-checked against the
  spawner's world on every lookup (a factory moved to another world is left
  behind: `test_spawner_tree`). Tests that need a spawner
  without a factory put it in its own world (`BlastTest.add_in_own_world` /
  `move_to_own_world`).
- `orphaned_volleys` defaults to Hand To Factory: a dying NPC's bullets keep
  hitting (their hits reach the factory's signals; a live NPC spawner without
  handlers falls through to them too, §12.4).
- GDScript facts that bit the tests: a lambda captures locals by value
  (collect through an Array); a preview rebuild can run user code (the aimed
  target's `get_velocity`): re-check every node after it.

## 30. Sprite animations (`src/sprite/`)

Every system that plays a [SpriteFrames] goes through this module: bullet
volleys (spawn and `play_sprite_animation`), pickups (they spawn a volley),
effect layers (trails, one-shots, `spawn_layer_effect`), the laser body and
the five `LaserSpriteLook2D` slots (each names its animation). A new consumer uses it too; never read `get_frame_texture` and hand
the texture to a draw yourself.

| Piece | Where | Notes |
|---|---|---|
| Name rule | `resolve_sprite_animation2d` | pure: NULL_FRAMES / NO_ANIMATIONS / NO_FRAMES_ANYWHERE / RESOLVED / FELL_BACK. Empty or "default" = "default" when it has frames, else the first animation with frames (silent: the empty "default" of a fresh SpriteFrames never hides frames); a missing or empty explicit name falls back to the first animation with frames (the caller errors). Callers print their own class-prefixed texts (`BulletVolley2D:`, `EffectLayerData2D:`, `LaserData2D.<property>:`; pickups warn) |
| Timing rule | `sprite_anim_fps2d`, `sprite_frame_sec2d` | speed 0 = held (frame 0, never finishes; a one-shot effect has no playable time and is refused), NaN/INF/negative = 1 fps + one error; a non-finite duration = 0 s + one error (SpriteFrames stores NaN and INF as given) |
| Bake loop | `bake_sprite_animation2d` | THE frame loop: timing, null frames (refuse), every frame through `FrameTextureCache2D` (DRAWABLE, or WHITENED for `override_frame_color`); a `SpriteAnimBakeReport2D` carries what went wrong for the caller's texts. One `FrameImageReader2D` per bake |
| `SpriteAnim2D` | `sprite_anim2d.hpp` | frames, secs, ends (prefix sums), total, loop, held; `frame_at_looped` / `frame_for_local` (O(log F), the trail tick inlines them), `frame_at` / `texture_at` (lasers: loop or hold the last frame) |
| Size rule | `frame_draw_size2d` | `Texture2D::get_size()` (region + margin; zero region = the atlas) for the bullet quad, effect shards, pickups, laser point frames |
| Reader | `frame_image2d.*` | `FrameImageReader2D::read`: RGBA8 pixels as Godot draws the frame: rounded region (zero size = whole atlas per axis) at `margin.position` inside a `region + margin` box (cut at the box), nested atlases (depth 16), compressed images decompressed, mipmaps regenerated when the sheet had them; null when unreadable (non-finite / outside / overflowing region, non-finite or empty or > 16384 px box, undecodable format). A sheet is decoded once per reader (per bake) |
| Cache | `frame_texture_cache2d.*` | owned by `BulletFactory2D` (`frame_cache`; volleys reach it through `frame_cache()`, effect layers through their caller, lasers through `factory`). DRAWABLE: a plain texture is itself (no entry, identity kept); an AtlasTexture is baked into an ImageTexture of what it draws, because a mesh draw (MultiMesh, triangle array) hands the engine `get_rid()` and an AtlasTexture's RID is its whole atlas drawn with 0..1 UVs. WHITENED: `whiten_image_copy` of the drawn pixels. Keyed by source instance id, validated by `frame_signature2d` (atlas ids, regions, margins, base size: an edited region rebuilds), null entry = unreadable, bakes of freed sources dropped as the cache grows (`prune_freed`: a sweep past a mark that doubles what is left, so a session of level reloads keeps only live art), wholesale clear past 4096 per kind, full `reset()` clears. Readouts: `debug_get_frame_cache_stats()`, `debug_read_frame(texture, whiten)` |

Contract (pinned by `integration/test_sprite_frames_contract.gd`, one table
of consumers; whiten cases in `volley/test_volley_fx_layers.gd`):
- A consumer row covers every rule at once: add a new system as a row of
  `CONSUMERS` (+ `PREFIXES`, `_build`, `_drawn`).
- An unreadable atlas frame draws the original texture with one warning per
  SpriteFrames and frame (`WarnOnce2D`, code 27: the data, not the spawn).
  Lasers bake per shot and latch every report per SpriteFrames and property
  (code 26).
- Bakes run at spawn / play / pool reuse; the tick never touches SpriteFrames.
  Per spawn: one resolve, one cast + one signature (atlas frames) + one hash
  lookup per frame. A miss costs one GPU readback per sheet per bake (and per
  region an O(region) blit): `populate_bullets_pool` takes it before the first
  shot.
- A texture repainted in place (same size) keeps its cached copy until a full
  `reset()`; a region, margin, atlas or size edit rebuilds on the next bake.
- Effect layers cache their bake on the layer (`bake_cache`, keyed by
  animation; setters invalidate, `set_trigger` too: a held trail draws, a held
  one-shot cannot). Edits inside the SpriteFrames itself are not seen by a
  cached layer bake (call `set_effect_layers` / reassign the frames).

## 31. Rules for automated bug hunters (other models, scans, audits)

Read this before a bug-hunt or audit run, whatever model you are. Past
scans by other models reported many "bugs" that were Godot behaving as
designed or contracts pinned on purpose; each cost an audit. A finding is
worth something only when it is REPRODUCED.

### 31.1 Report format (mandatory)

- **Confirmed** = you ran it. Each confirmed finding has: the `file:line`
  of the cause, a GDScript reproduction through the PUBLIC API (a
  `tools/probe.py` snippet; `debug_*` readouts may observe, never cause),
  the exact output you got, and the output the contract expects with its
  source (§2.1 E1: a §14 row, a test `file:line`, `doc_classes/`, or Godot's
  own output from a probe). No run, no "confirmed".
- **Suspected** = a static reading you could not reproduce. List it
  separately with what you tried. Never count it as a bug.
- **Refuted** = you checked a suspicion and it is fine: say how (one line).
  Refutations are useful: they stop the next scan from re-reporting it.
- Before reporting, `rg` the tests for the behavior: if a test pins what you
  call a bug, it is a contract (§0.13): report it as a QUESTION, not a bug.

### 31.2 Godot facts scans got wrong (each verified)

| Fact | Source |
|---|---|
| A `call_deferred` made from a physics callback still runs INSIDE the physics frame, but outside the query flush (structural factory calls are ACCEPTED there since the runtime model, §12.3) | `integration/test_engine_facts.gd` `test_call_deferred_from_physics_flushes_inside_the_physics_frame` |
| `area_entered` / `body_entered` arrive before `_physics_process` of that frame, inside the physics query flush, where the server refuses `area_set_shape_disabled` / `area_set_monitorable` | `test_engine_facts.gd` `test_overlap_callbacks_arrive_before_physics_process`, §14 (physics flush) |
| A 2D `NOTIFICATION_TRANSFORM_CHANGED` is DEFERRED (not sent inside `set_global_transform`) | `test_engine_facts.gd` `test_a_2d_transform_notification_is_deferred` |
| Signals are synchronous: the handler runs before `emit_signal` returns. In DEBUG builds Godot refuses `free()` of an object while it emits ("locked"); in RELEASE builds it deletes it (the plugin's emit guard exists for that) | §12.4, `integration/test_release_free_matrix.gd` |
| Godot `Vector<T>::push_back(v[i])` (self-append) is safe: Godot copies the value before growing | Godot source (GH-31736); refuted 2026-11-12 |
| A typed-array property refuses an Array of the wrong element type before the plugin setter sees it (`BulletSplitData2D.stages = [Node2D]` leaves it empty, engine error) | probed 2026-11-13 |
| GDScript `Vector2` is float32: `Vector2(1e30, 0).length_squared()` is INF, so `normalized()` of a finite huge vector returns (0, 0) | probed 2026-11-13; §14 (`safe_normalized2d`) |
| GDScript `int` is 64-bit; a bound C++ `int` parameter wraps 2^32 + 1 to 1 before the setter runs (Godot's own int properties do the same) | §14 (sanitizer rules) |
| `ObjectDB::get_instance(id)` is the only safe liveness test; reading a member (even `get_instance_id()`) of a pointer that may be freed is already use-after-free | §12.4, §14 |
| `Object::get`, `Object::call`, `PackedScene::instantiate`, `set_visible` and resource drops (`Ref` reaching zero runs a script's PREDELETE) are USER CODE: they may free anything | §12.4 |
| A body or area added to the tree is found by physics queries only after one physics step | §27 engine facts |
| The headless dummy renderer stores `multimesh.buffer` but `get_instance_transform_2d()` returns identity, and never culls | §8.1, §14 |
| Headless audio frees stopped playbacks in real time | §14 (steady state memory) |
| `Curve.add_point` without tangents eases in and out | §25 |
| The editor's scene tree refreshes configuration warnings deferred (0.5 s): an update order inside one frame is not a bug | refuted 2026-11-12 |
| Freeing a node inside its OWN `add_child`, a sibling from a parent's `tree_exiting`, or an emitter of a GODOT signal (not the plugin's) inside that emit crashes inside Godot itself, also with plain nodes: not a plugin bug | §14 (documented boundaries) |
| Tests run on SIMULATED time (`--fixed-fps 60`): `Engine.time_scale` does not change the delta, every frame is exactly 1/60 s | §7.1, §7.3 |
| Godot's shape queries (`intersect_shape` with `collide_with_areas`) find an Area2D whether it is `monitorable` or not | probed 2026-11-13 |
| `Resource.duplicate(false)` SHARES Array properties with the source (`is_same(a.arr, copy.arr)`: clearing the copy's array empties the source's; Packed arrays are copy-on-write and safe) | probed 2026-11-14 |
| `Performance.OBJECT_RESOURCE_COUNT` counts only CACHED (path-loaded) resources: a Resource made at runtime shows up in `OBJECT_COUNT` only | probed 2026-11-14 |
| A project's FIRST editor import (no `.godot/`: a fresh clone) sometimes aborts the editor ("double free or corruption", or a crash at exit): Godot's `ClassDB::class_get_default_property_value` fills an unlocked cache from the threaded import workers (WAV imports saving resources). Without this plugin 2 of 40 fresh launches crashed; with it 4-7 of 30-40 (the late extension load adds a script reload); with `editor/import/use_multiple_threads=false` 0 of 50. `test_project/project.godot` imports single-threaded for that reason | probed 2026-11-24 (core dumps symbolized with Godot's debuginfod build) |
| The first `godot --headless --import` of a project that has never loaded a GDExtension (a fresh user project with only the addon) aborts at SHUTDOWN, after the import finished: `Main::cleanup` flushes the deferred `EditorHelp::_gen_extensions_docs` after the doc data was freed (`DocTools::generate`, null `DocData`). 8 of 8 with this plugin, 4 of 4 with godot-cpp's own `test/` extension, 0 without an extension; the next import exits 0; `test_project` (it enables editor plugins) is not affected. Documented under Install in README.md | probed 2026-11-25 (core symbolized with Godot's debuginfod build) |
| AtlasTexture size with a fractional margin: 4.5 truncates region + margin as ONE sum (region 3.6x2.4 + margin 1.6x1.8 = 5x4), 4.6+ truncates each part (4x3); 4.5 sizes a sub-pixel region axis 0 px (its own `get_image()` errors), 4.6+ uses the whole atlas axis | probed on 4.5.2 / 4.6.3 / 4.7.2 / 4.8-rc1 (2026-12-01): the bake asks `get_width()` |
| Godot 4.5 / 4.6 never release an instance shader parameter value of a canvas item before the item is freed (`set_instance_shader_parameter(name, null)` and `RenderingServer.canvas_item_set_instance_shader_parameter` keep the Ref; plain Node2D too); 4.7 releases it | probed 2026-12-01; `pooling/test_pool_reuse_neutrality` asserts the release from 4.7 |
| Godot 4.8 ships the macOS editor per architecture (`macos.arm64` / `macos.x86_64`), no universal zip; 4.8 adds new texture import options (`.import` files gain `compress/high_quality_mode`, `mipmaps/preserve_alpha_test_coverage` on the first 4.8 import) | godot-builds 4.8-rc1 assets, worktree import 2026-12-01 |
| GUT must match the Godot version: the vendored 9.7.1 needs 4.7+ (it references 4.6+/4.7 classes: every file is a SCRIPT error on 4.5 / 4.6); 9.6.1 runs on 4.6; 9.5.0 on 4.5 lacks `is_push_warning` (BlastTest needs it) and handles `assert_push_error` / `inst_to_dict` differently (`test_spawner_preset_burst`, `test_volley_crash_proof` fail with 9.5 on Godot 4.7 as well) | §7.5 |
| `instance_from_id(-1)` / `is_instance_id_valid(-1)` print Godot's own `slot >= slot_max` error: a garbage id passed to a plugin call prints it too | probed 2026-11-13 |
| A freed object passed where a bound method takes a `RID` crashes Godot itself (`PhysicsServer2D.callv("space_is_active", [freed])`, plain nodes, 4.8): never do it in a test | probed 2026-12-27 |
| An iOS framework's `CFBundleIdentifier` may hold only A-Z a-z 0-9 - . (Xcode refuses the app otherwise); Godot's macOS export reads a framework's plist from `Resources/Info.plist` only; Godot exports `[dependencies]` paths again after `[libraries]` (a self-listed plugin is in the iOS app twice) | proven with an exported macOS game and an iOS `xcodebuild` on CI, 2026-12-08 (`tools/apple_helpers.py`, `check_release_package.py`) |
| A kinematic or rigid body is tested against areas where the physics step FOUND it and moved afterwards (tested place = place after the step - (velocity - constant velocity) x step); areas and static bodies are tested where they are | source 4.5 to 4.8 + twin soak, 2026-12-25 (`CollisionCull2D::step_motion`) |
| `get_tree().paused = true` switches the 2D physics server off: no step, and what the last step found is held back until the first physics frame after the pause. A held hit is lost when the two part AND any object joins, leaves or frees something in the physics space meanwhile (Godot then checks all its pairs) | plain nodes on 4.5.2 / 4.8, 2026-12-25 |
| Unpausing in the MIDDLE of a physics frame after a body moved prints `Condition "p_elem->_root" is true` (self_list.h): Godot queues the body's state twice | plain nodes on 4.5.2 / 4.7.2 / 4.8, 2026-12-25 |
| An area's overlap with a target whose collision layer changes while they touch is noticed only once the two have parted; a static body moved into an area at rest only once the area moves | twin soak + source, 2026-12-25 |
| Godot 4.5 and 4.6 forget a `position` a script writes to a `RigidBody2D` (it stays where it was, plain nodes too); 4.7 moves it. Tests write `PhysicsServer2D.BODY_STATE_TRANSFORM` as well | plain nodes on 4.5.2 / 4.6.3 / 4.7.2 / 4.8, 2026-12-25 |
| A `CharacterBody2D` / `AnimatableBody2D` that leaves the tree, is moved outside it and comes back is tested for ONE step where it left: areas there report it (a phantom hit on a pooled enemy that respawns elsewhere). `RigidBody2D`, `StaticBody2D` and `Area2D` are not. An Area2D hurtbox on a pooled enemy avoids it | plain nodes on 4.5.2 / 4.7.2 / 4.8, 2026-12-25 |
| Static bodies are reported to a `monitorable` area only; moving bodies (kinematic, rigid) to every area | `volley/test_volley_continuous_collision` |
| Godot 4.5 to 4.7 abort at exit when a GDScript built at runtime still holds a static lambda (fixed in 4.8) | plain nodes, 2026-12-25 |
| A headless run may crash (signal 11) in the AUDIO thread, in `AudioServer::_driver_process` copying `AudioStreamPlaybackBusDetails`: Godot frees a playback's old bus volumes two main-thread frames after it replaced them, and with `--fixed-fps` two frames pass in microseconds. Rare (once in hundreds of suite runs on a busy machine); a game would have to stall its audio thread for two whole frames. A crash whose stack names anything of the plugin is NOT this one | 32 moving plain AudioStreamPlayer2D, no plugin: 2 of 240 runs on 4.8, the same addresses as the suite's crash, 2026-12-27 |
| Godot 4.7's iOS `libgodot.a` links only with the iOS 26 SDK (Xcode 26): Xcode 16 fails on `MTLTensorDomain` / `CADynamicRange*` | 2026-12-08 |

When your claim is "Godot does X", run Godot's OWN API through
`tools/probe.py` (never the plugin's reimplementation) and paste the output.

### 31.3 Behaviors that are contracts, not bugs (do not report)

Everything in §14's table and bullet lists. The ones scans flagged most:
`disable_bullet` FREEZES (not kills); clearing a curve freezes the last
sample; a rejected range applies nothing; setters reject bad input with
"..., keeping the old value." (that is the contract, not a missing
clamp); a same-value config write keeps the auto-fire latch; no hidden caps
(a missing cap is intended, a new cap is a contract change);
`orphaned_volleys` defaults to Hand To Factory; a spawner without
`bullet_factory_path` uses the first factory in its world; routing falls
through to the factory when the spawner has nothing connected; graze always
bubbles to the factory; the volley pool is exact-bucket by bullet count and
shape (no capacity buckets: accepted design); real time on purpose for
`graze_clock` and sound fades; a pooled volley or laser is a stale handle
that refuses writes.

### 31.4 How to hunt well

1. Pick one area (a §-section) and read its code fully, with callers.
2. Write down candidate failure scenarios: user code inside a loop (a
   handler that frees, resets, re-arms, spawns), pool reuse across lives
   (state that survives `release_life`), every branch of a mode switch,
   extremes (NaN, INF, 1e30, 0, negative, 20001), pause / time scale 0,
   tree exit and re-entry, the laser twin of a bullet path.
3. Probe each with `tools/probe.py` (time it with
   `Time.get_ticks_msec()` for freezes). Only what misbehaves goes to
   Confirmed.
4. Never edit `src/` or the tests of the main checkout during a scan;
   reproduce in your own copy.

### 31.5 Probe traps that produced false "bugs"

Each of these made a scanner report a bug that was its own probe's
mistake. Check your snippet against the list before you call anything
Confirmed.

| Trap | What is really going on |
|---|---|
| Reading a value right after `await physics(n)` and expecting n ticks | `physics(n)` resumes INSIDE frame n before the factory ticked: n-1 ticks. Use `await idle(n)` (exactly n ticks) or `factory.debug_advance_time(1.0 / 60.0)` (§7.3) |
| A structural call (`reset`, `free_*`, `populate_*`, shape change) "silently did nothing" | It ran inside a plugin callback or the physics query flush and was REJECTED loudly (read the probe's ERROR lines). Call it at an idle point or use its `*_deferred` twin (§12.3) |
| "The spawner fired nothing / fired at the origin" | `make_spawner` / `set_shooting_enabled(false)` keep it silent on purpose; a spawner not in the tree, without a factory in its world, or outside the despawn bounds skips the shot (`volley_skipped(reason)` says why: watch it) |
| "The hit went to the wrong node" | Routing: the spawner first, the factory when the spawner has NOTHING connected to that signal (§12.4). Connect both sides and print which one fired |
| "Two runs differ" | Unseeded randomness: seed Godot's RNG (`seed(1)`), the spawner (`bullet_random_seed`, `*_seed` knobs) and the cosmetic RNG (`factory.debug_seed_cosmetic_rng(1)`) |
| `assert x == y` on positions | float32 everywhere (GDScript `Vector2` included): compare with a tolerance; bit-exact equality is a contract only where §4.2 says so |
| "Memory leak" from an Object count that grew | Count only after a drain: let every bullet leave, `await idle(10)`, and wait for headless audio (it frees playbacks in REAL time). Pools keep volleys ON PURPOSE (`debug_get_bullets_pool_amount`, `free_bullets_pool`). A leak is a count that keeps growing over repeated identical warm cycles, or the runner's `LEAK` verdict |
| "No error was printed" | The probe lists every error AND warning it caused at the end; `expect_no_errors()` ignores warnings. Read the whole output |
| "The setter ignored my value" | It refused it with "..., keeping the old value." (the contract), or you misspelled the property (`obj.set("typo", v)` is silent: assert `"name" in obj` first) |
| "free() did nothing: the object is still valid in my handler" | The runtime model: inside a plugin callback a `free()` of a plugin object acts like `queue_free()` (valid, queued, gone at the end of the frame; §12.3) |
| "Bullets froze" | `disable_bullet` freezes (contract), `time_scale = 0` freezes (contract), `set_is_factory_processing_bullets(false)` pauses the factory |
| A bug "only in the editor" | Reproduce it with `tools/run_editor_smoke.py`, never by opening the real project with a scene argument (§14) |
| "A cap is missing" / "this loop is unbounded" | No hidden caps is a contract (§31.3). Report only a MEASURED freeze (`Time.get_ticks_msec()` around the call, > 1 s for an input a game could plausibly pass) |
| "It crashed" | Rule out your snippet first: a GDScript error (`SCRIPT ERROR` in the output) aborts the probe, it is not a plugin crash. A plugin crash shows a C++ backtrace or a signal (SIGSEGV / SIGABRT) |

### 31.6 Reading C++ for lifetime bugs (the review that finds real ones)

The real crashes found in this codebase were nearly all one shape: a
pointer, reference, iterator or index kept across a call that can change
what it points into. Read every loop and every member function with these
questions (like a Rust borrow checker would):

1. **What can run between taking the reference and using it?** A signal
   emit, an attachment / timer callback, `Object::get` / `call`, a `Ref<>`
   drop (script PREDELETE), `set_visible`, `add_child` / `remove_child`,
   `instantiate()`, `queue_free` handlers. Any of them may free `this`, the
   factory, the spawner, a volley, a target, or call a structural method.
2. **Does it hold into a container that the code in (1) can grow, shrink or
   swap-remove?** `std::vector` / `LocalVector` / `Vector` element references
   and iterators die on push_back / erase / resize; `all_volleys` is
   swap-removed by `free()`; a `HashMap` rehashes on insert. The safe
   patterns: snapshot (pointer, instance id) pairs first, index by id and
   re-validate through `ObjectDB::get_instance(id) == ptr`, or re-read the
   container size every iteration.
3. **Is `this` touched after the user code?** After user code a volley
   checks `survived_user_code(self_id)`, a factory operation
   `watch_life().died()`, a spawner its own id. Writing a member of a freed
   object (an RAII destructor too) is a use-after-free that no assert sees:
   prove it with `tools/run_sanitizer_tests.py --sanitizer address --suite <x>`
   on a test that does it.
4. **Is a `Ref<>` dropped before the last write?** Move it into a local
   that dies at the end of the function (`split_arm`, `flock_set_config`).
5. **Integer math:** a cast of an out-of-range float to int is UB; `a + b`
   of two int32 can overflow; an enum without a fixed type holding a script
   int is UB. UBSan (`--sanitizer undefined`) reports them with file:line.

A lifetime finding is Confirmed only with an ASan / UBSan report or a crash
from a public-API reproduction. A probe that frees something inside a
plugin signal, callback or Resource drop is the typical reproduction (see
`integration/test_callback_free_matrix.gd` for the shapes).

### 31.7 Questions already open with the user (do not report again)

These were found by earlier scans and are waiting for a contract decision.
Re-reporting them costs an audit; add to them only with a NEW angle.
Pre-count handler budget or cap (`pre_shoot` + `fire_n_volleys` /
`reset_shooting`); the Loop endpoint dwell side; the movement progress
readout overshoot; `max_shots_per_frame` with tiny intervals; the precise
bounce taking the first child shape; one bounce per bullet per tick
swallowing a second target; the bounce ledger kept on a re-arm; precise
bounce ignoring `collision_shape_offset`; 64-bit int wrap in hand-written
int setters; `is_life_time_infinite(false)` with max 0; a pooled volley's
silent getters and its `time_scale` readout; `debug_assert_no_dangling`
after a same-frame `queue_free`; emitter `max_shots` counting failed chance
rolls; homing reach while gated; laser graze not swept;
`debugger_max_providers` vs the laser overlay; the +-400000 world box.
From the November 17 scan (open on purpose): `fire_n_volleys` from a
`volley_fired` handler leaving the timer at 0 (a salvo's first two shots one
frame apart), On Telegraph sound skipped when a telegraph handler re-arms a
budget, a fresh separating overlap still reflecting into a wall (the
"first contact bounces" contract), a consumed bounce's hit handler reading
the nudged pose (documented), a zero-length Lock On beam, `is_texture_rotation_permanent`
hitboxes of split children, Fill Inside with a large `fill_margin` costing
seconds, a timer split refused by `split_max_pending`; pattern layouts: equal custom layer scales stacking rings, `helper_ring_random_rotation` ignored by Fill Inside, `helper_outline_layer_twist` invisible in Even Per Layer (each changes saved geometry).
From the November 18 scans, latent (not reproduced): an attachment re-set from
`on_bullet_disable` filed in the new scene's pool bucket. Decided by the user's
"good developer experience for 2D shooters" rule (2026-11-18, now §14 rows):
the nesting text, simultaneous lists in handlers, reversing eased legs, the
max_neighbors wording, in-place path edits (travel), the oscillate phase, bulk
homing skipping disabled bullets, live orbit centers and follow-mode switches,
the Round Robin spread, a consumed shape-mode bounce (one contact, one hit),
and `helper_bullets_amount` refusing 0.

## 32. The showcase (asset kit, examples, games, launcher)

`test_project/main.tscn` is the launcher: every entry is a
`launcher/launcher_card.tscn` instance (title, line, scene) in a section grid;
a card whose scene is missing hides. Esc in an example, a game or the test lab
returns to it. `stress/stress_test.tscn` is the stress scene (instances of
`stress/ring_spawner.tscn` sharing `stress_bullets.tres`, load ramp, overdrive
gun, live `get_frame_stats()`, collision shapes, interpolation and VSync
toggles). The showcase is written like a regular Godot project: an enemy,
boss, creep, tower, level or UI piece is a scene set up in the inspector, and
scripts only hold behavior (composition over code-built nodes). Before committing showcase scripts run
`tools/showcase/gdscript_warnings.sh` (Godot shows GDScript warnings only in
the editor: the script turns them into errors through a temporary
`override.cfg`); it must print `0 GDScript warning(s)`.

| Piece | Where | Notes |
|---|---|---|
| Assets | `shared/kit/{frames,effects,sounds,ui,fonts}`, `shared/{art,background,sound,live_inspector}/` | finished art, sounds, music and the shared resources (SpriteFrames, effect layers, sound entries, the UI theme); edit them in the editor. Read a windowed screenshot before keeping a look change |
| Examples | `examples/NN_*.tscn` + `examples/common/` + `examples/actors/` | every example extends `common/example.gd` (HUD, R / Esc, `damage_of`); `common/components/` holds `HealthComponent`, `HurtboxComponent` (a hit handler calls `target.hit(damage)` on any `HurtboxComponent`) and the health bar; `common/ui/` the HUD pieces and cards; `actors/` the example-only actors (the shmup boss); `player.tscn` has four weapon spawners under `Weapons` (the script only decides which may shoot); `fx.gd` / `juice.gd` play effects, shake and hit-stop through the factory (`FX.factory_of(node)` finds a node's factory wherever both sit; `Juice.hit_stop` is `BulletFactory2D.hit_stop`). 23 examples (`16_bullet_clash`: shots and a beam cancel orbs; `17_formation`: blades that fly out and come back; `18_zones`: a shield, a parry, a black hole; `19_lightning`: chain lightning, strikes, every look live; `20_fireworks`: rockets that burst into shapes; `21_escorts`: ice shards with splinters that shoot and hunt; `23_arsenal`: `actors/any_gun.tscn` goes through every ready-made weapon). The CI runs `gdscript_warnings.sh` and `check.sh` (both fail on a finding). `integration/test_examples_run.gd` runs every top-level scene (it needs a `BulletFactory2D` child and bullets or lasers within 4 s) and plays the lessons |
| Games | `examples/games/{neon_bastion,starfall,void_runner}` + `games/common/` | `game.gd` (title card, pause, score, win / lose); `games/common/shooter/`: `shooter_game.gd` (one hit handler, lives, bombs, graze, gems), `enemy.gd` (fly / follow / die, aimed guns find the player), `boss.gd` + `boss_phase.gd` (each child of `Phases` is a phase, each child of a phase one attack: a spawner or a node of spawners), `level.gd` / `stage.gd` / `wave.gd` / `enemy_spawn.gd` / `formation.gd` (a level is a node tree; a stage starts when the previous one is clear), enemy scenes under `enemies/`, bosses under `<game>/bosses/`. Neon Bastion: `creeps/`, `towers/`, `board/` (pads, road, range ring), `waves/` (wave and creep-group nodes), `ui/build_menu.tscn`. Suites: `integration/test_game_neon_bastion.gd`, `test_game_shooters.gd` |
| Test lab | `test_lab/` | `test_lab.tscn` (sidebar UI `benchmark_ui.tscn`, player, enemy spawners, attachments, effects, data): nodes get the factory, player and spawners as exported references, enemies are handed them by their spawner, attachments follow the Z Index control through the `lab_attachments` group. No global registry. The enemy ship and turret show the code path (`spawn_volley`) with inspector-set data (`ship_bullets.tres`, `turret_bullets.tres`, duplicated per enemy: the lab edits the mask). `test_examples_run` presses every sidebar control |

Facts learned building it:
- HDR 2D is on (`rendering/viewport/hdr_2d`): a modulate above 1 blooms in
  `examples/common/world_environment.tscn`. A large bright Control (a wall, a
  filled preview) blooms over the whole screen: keep big surfaces under 1.
- A hit spark for bullets that die on their first hit is `EFFECT_ON_ANY_HIT`
  (and `SOUND_ON_ANY_HIT`); On Hit never fires for them.
- A weapon or tower takes its hits from its OWN spawner's signals
  (`weapon.area_entered`, split children included; `laser_hit` on a
  LaserSpawner2D): no custom data needed for per-tower damage. A tower that can
  be sold sets `orphaned_volleys` to Clear.
- A homing target path may name a node whose spawner is its child (the Halo
  tower orbits the tower itself: Homing Node Path + Orbiting).
- GDScript: a typed read of a freed object (`var o: Object = arr.back()`) is a script error,
  every frame: read it untyped and test `is_instance_valid` (the live inspector spammed it when
  the spawner it showed died). The inspector's panel is `live_inspector.tscn`; only the property
  rows are built in code (from `get_property_list()`). A gameplay marathon (every launcher scene,
  random input, deaths through `die()`, scene swaps inside hit handlers) found it; freeing nodes a
  game script holds (a boss's phase node) is a harness mistake, not a bug.
- GDScript: `const S := BulletSpawner2D` is not a constant expression, a
  script function named `_set` clashes with `Object._set`, a Control has no
  `global_rotation` (a top-level Node2D holds a level health bar).
- Godot leaks the old playback when a PLAYING `AudioStreamPlayer(2D)` is
  restarted one frame before the process quits (probed with plain nodes: 3
  leaked instances; `stop()` or `queue_free()` leak nothing): an exit-time leak
  line that names an `AudioStreamPlayback` after a look check is that, not the
  plugin.
- The scratch folder of a session does not survive a reboot: helpers that
  matter live in `tools/showcase/`.
- Smoothness: `example.gd` and the launcher switch
  `SceneTree.physics_interpolation` on (restored on exit; the factory follows
  it through Follow Project). Everything that moves does it in
  `_physics_process` or a `TWEEN_PROCESS_PHYSICS` tween, a node placed by a
  script calls `reset_physics_interpolation()`, and a Camera2D runs with
  `process_callback` Physics (Godot warns otherwise).
- A `SceneTree.create_timer` callback that captures a node outlives a scene
  change ("Lambda capture at index 0 was freed"): delayed effects use a tween
  owned by the factory, which dies with it.
- Bullets never collide with bullets (a volley's area is not reported to
  another volley; probed with two volleys on each other's layer, monitorable
  on: 0 hits, 0 bounces).

## 33. Clashes, hit-stop and spawner settings

### 33.1 Clashes (`BulletClash2D`)

Bullets touching bullets (other volleys, other spawners, with
`with_same_volley` their own volley) and laser beams. One resource is ONE
side, like a physics body: `clash_layer` = what it is, `clash_mask` = what
it reacts to, `response` = what happens to IT (Bounce 0 / Destroy 1 /
Report 2, serialized). Lasers are clash bodies only (beams never react; only
while the beam can hit, never charging or fading).

| Piece | Where | Notes |
|---|---|---|
| Resource | `data/bullet_clash2d.*` | layer, mask, response, `durability` (separate clashes before Destroy), `bounce_strength`, `radius_scale`, `with_same_volley` (off), `with_same_spawner` (on); every accepted change emits `changed` |
| Shared config | `factory/clash_config2d.hpp` | `ClashConfig2D {clash, enabled}`: a spawner's `std::shared_ptr` shared with what it fired (edits and the switch reach flying bullets) |
| Volley | `bullet_volley/bullet_volley2d_clash.cpp` | `clash_set_config` is THE choke point (keeps `clash_armed_volleys` exact; `release_life` and teardown disarm); `clash_join/leave/get_clash/is_clashing/bullet_get_clash_count`; `clash_bounce` (reflects through `commit_reflection`, the bounce's own commit; already separating = push only; On Bounce triggers), `clash_hit` (durability, death cause `"clash"` in the event log, On Hit / On Destroy / On Any Hit triggers, a split on the kill) |
| Laser | `laser/laser_volley2d.cpp` | `clash_join/leave/get_clash/is_clashing`; `clash_beam` hands out the hitting beams' polylines |
| Limit | `BulletFactory2D.clash_max_contacts` | `ClashSolver2D::is_full`: the search between bullets ends there (`debug_get_clash_stats().full`); beams still look at every bullet |
| Solver | `factory/clash_solver2d.*` | plain math, no engine call: who met whom during the tick. A bullet is a circle that flew from its place at the sweep start (`BulletWay2D clash_way`, noted while armed; a teleport moves the start) to where it is. Paths are cut into pieces (2 x the largest radius, at least 16 px, longer when there would be more than ~4 per bullet; past 128 pieces: against everyone) and hashed into cells; a pair counts only in the two pieces it is in at its first touch, so it is found once. Overlapping at the end = touching then (t = 1, the pose test this pass always had); met and parted, or past each other already when a fresh overlap is seen (a bounce would push it out the far side) = at the first touch. On each other at the start and parted: a clash (point-blank), except within one volley or one spawner. `settle` sorts by time and drops what never came about (one of the two was destroyed or had bounced before). Two groups (volleys) are tested only when one side can react to the other. Beams: one segment at a time with the part of the tick it stands for (`Beam::each_line_in_time`) |
| Pass | `factory/bullet_factory2d_clash.cpp` | after `tick_lasers`, before `flush_splits`; nothing armed = return at once; armed volleys that nobody could clash with (`ClashCensus2D`: no layer on their mask, no mask on their layer) are not gathered (10000 armed bullets without a partner cost 0.44 ms a tick before). `clash_gather` (volleys), `clash_meet` (lasers), then bounces and used-up bullets at the place they clashed, then the signals and Destroy in the order of time (user code: every entry re-checked by id; a handler that takes a bullet out spares what it would have met later). Destroy, Report and the signal fire on a FRESH contact; Bounce pushes while a pair overlaps (deepest contact per bullet) |
| Signal | factory + `BulletSpawner2D` | `bullet_clashed(volley, bullet_index, other, other_index, position)`, live before the response kills; routed like hits (spawner first, factory when the spawner has nothing connected); handlers may free anything (each entry re-checked by id) |
| Spawner | `bullet_spawner/pattern_spawner2d_clash.cpp` | Clash group (`clash_enabled`, `clash`) on both spawners, before Graze; `LIVE_CLASH` (64) in `apply_to_live_volleys` / `apply_to_live_lasers` |

Pinned by `clash/test_clash_fast.gd` (everything between two ticks; two fuzzes against pair-by-pair math, `CLASH_SEEDS`, `CLASH_FROM`) and `clash/test_clash.gd` (bounce, destroy, durability, long overlap
once, layer/mask asymmetry, same volley/spawner switches, lasers cut and
deflect, splits, routing, fall-through, pool neutrality, books). Cost
(`clash_5k_bounce`: 5k bullets, ~450 contacts): ~0.8 ms pass, tick p50
~1.0 ms; `clash_laser_cut_2k` (16 sweeping beams): ~0.1 ms pass. The first
version binary-searched every neighbour cell per bullet: 2.0 ms; one
cell map + forward neighbours halved it.

### 33.2 Hit-stop (`BulletFactory2D.hit_stop`)

`hit_stop(duration_sec, time_scale = 0)`: `time_scale` drops for
`duration_sec` of REAL time (counted at the sweep start from the raw delta),
then the scale it had comes back. Overlaps keep the longer duration and the
smaller scale; a script write of `time_scale` takes over (the hit-stop
ends); `cancel_hit_stop` restores at once. Spawners on the factory slow too.
Frozen ticks steer nothing: wobble, additive direction curves (offset per
1/60 s of bullet time, `MoveTick2D::curve_add_scale`) and the bounce sprite
pursuit hold at delta 0 (`volley/test_volley_clock_audit.gd`,
`factory/test_factory_hit_stop.gd`).

### 33.3 Spawner settings (`apply_settings` / `restore_settings`)

`PatternSpawner2D.apply_settings(dict, restore_first = false)` sets plugin
properties by name through their setters (ClassDB list of the class and its
plugin bases: never a script property), refusing unknown names (with a
did-you-mean) and wrong types one by one (int -> float, String <->
StringName/NodePath, null and the hinted class for objects). The first
change of a name records its old value (containers copied);
`restore_settings` writes them back and forgets them. The pattern preview
rebuilds once per call. Pinned by `spawner/test_spawner_apply_settings.gd`;
the gallery (`13_pattern_gallery`) and the boss (`06_boss_phases`) use it.

## 34. Collision culling (`BulletFactory2D.collision_culling_*`)

Bullets with nothing on their mask nearby are ASLEEP: their shape is disabled,
so Godot's broadphase never sorts it. On by default since 2026-12-29 (it was an
opt-in while the twin soaks ran), from 1000 live bullets on. It never changes a hit.

| Piece | Where | Notes |
|---|---|---|
| Maps | `factory/collision_cull2d.*` | `begin_sweep` (before anything moves, no user code) measures one map per collision mask (8 at most, the last one shared): cells of 128 px over where the bullets were, marked when something on the mask is within the margin + the largest bullet |
| Painting | `paint` / `paint_piece`, `factory/shape_footprint2d.*` | the normal way (0.15 ms where asking took 0.8): two `intersect_shape` over the area of all maps (bodies, areas; awake bullet areas excluded) list the shapes on any mask, `ShapeFootprint2D` reads each one's `shape_get_data` and marks the cells it is near. A `collide_shape` on every layer counts what stands there: contacts + awake bullets must stay under the 2048 shapes Godot looks at per query, else (or past 512 shapes / 8192 corners) the maps are ASKED and painting rests 120 sweeps, twice as long each time. An area with more than 1024 awake bullets is cut into up to 8 pieces |
| Asking | `ask` / `something_in` | the fallback: box queries, coarse boxes first, quarters where something is; at most 512, the rest counts as marked. Boxes over 320 px that found nothing also count what stands there on every layer. Goes through `BulletCrowd2D` |
| Proof | `debug_set_collision_culling_verify` | on for every test (BlastTest): asks Godot again about every clear cell, an answer is an internal error |
| Per bullet | `place_culled_shape` (tick), `put_shape_to_sleep` / `wake_shape` | one table lookup on the hitbox center; a sleeping bullet writes nothing to the server, a waking one writes its pose and enables |
| New bullets | `cull_newborn_shapes` (end of `set_up_bullet_instances`, before the area joins) | asleep until their first tick when a sweep still comes before the next step (`judges_before_step`); spawned after the sweep of a physics frame they are judged at once, by the sweep's map or one measured for them |
| Wakes | `place_culled_shape` (only a sweep wakes by map), `note_shape_placed` / `note_placed` | a sleeping bullet that is teleported, scaled, re-masked or stopped by `continuous_collision` sleeps on: the next map covers its new place, its sweep wakes it, and `look_after_step` reports what it touches until then. (Woken on the spot, its shape joined the space at any moment, also while Godot held hits back over a pause: one such bullet lost another one's hit, seed 11588.) Being looked for (`shapes_are_sought`), `enable_bullet`, the switch, leaving the tree and a physics step no sweep came before wake at once. A tree pause wakes nobody (see Pauses) |
| Look and deliver | `look_after_step`, `deliver_late`, `is_known` | the first process or physics frame after a step, before anything moved: measures the next sweep's maps and lists what sleeping bullets touched in that step (a target that jumped, appeared, was enabled). They are reported at the start of the next physics frame, right after Godot reported its own, and the pair Godot finds a step later (the bullet is awake now) is swallowed once. A contact that only the bullet's sleep ended (`parted`: Godot's REMOVED arrives right before) or that was reported a step ago (`known`) is no new hit. A moving body counts where the step tested it: its place minus what it moved since (`step_motion`) |
| Pauses | `note_physics_frame`, `is_holding`, `turning_body` | a paused tree switches Godot's 2D physics off and holds back what the last step found. A shape that joins or leaves the space then makes Godot drop the held hit of any pair that has parted, so nothing sleeps or wakes until the reports are out. A game may keep physics on (`PhysicsServer2D.set_active`): Godot does not tell, so a body without a shape, there only while paused, shows whether steps run (the first paused frame counts as resting: a target that jumped in the step before it is reported a frame later) |
| Never culled | `shapes_are_sought()` | monitorable volleys on a layer: other areas look for them with masks we do not know. Bullets reaching over 128 px |
| Pay-off | `pays()` | counted (bullets asleep against queries and switches), never timed: the same game culls the same way on every machine. 16 sweeps judged, then 240 at rest if it lost |

Contract: the same hits and bounces, in the same order and the same physics
frames (at any physics rate, several steps in one drawn frame included), as
a plain factory (`integration/test_collision_culling.gd`, a seeded twin
comparison; `CULL_SEEDS=<n>` soaks from seed `CULL_FROM`, `CULL_ONLY=<a,b>`
reruns seeds). Where the two differ, plain Godot lost or delayed a hit (§31.2:
held hits, a layer changed under an overlap, static bodies moved into a resting
area) or reported a phantom one (a body that comes back into the tree elsewhere); the test leaves those cases out.

Shape facts the painter relies on (4.5 to 4.8 alike): a capsule's `get_data` is
(height, radius) while its `set_data` reads (radius, height); a segment's Rect2
is (a, b); Godot tests a SKEWED rectangle or capsule along the wrong axes and
reports hits out to its bounding box, so those are painted as boxes; a
separation ray inside a query's box is never reported (only one that enters
it): a ray farther than the margin from its body's other shapes is not seen.
`BLAST_COLLISION_CULLING=1` culls every bullet of a test run, however few, `=0`
none (benchmarks: `=0` is plain Godot): run the FULL suite with 1 after touching
any of this.

A new place that writes a bullet's shape (`area_set_shape_transform`,
`area_set_shape_disabled`) goes through `sync_shape_transform_from_instance` /
`note_shape_placed` or `write_shape_disabled`; `debug_check_invariants` compares
the books after every test.

**Why the simulation is not on the GPU** (asked and measured): bullet math is a
fifth of the frame. Hits, graze, homing targets, signals and every script
readout need the positions on the CPU in the same tick, so a compute pass would
wait for a readback, and compute shaders do not exist in the Compatibility
renderer (web, old phones). The GPU already does what it is best at: one
instanced draw per volley. SIMD was measured in flocking (§15.3) and lost.

## 35. Formations (`BulletFormation2D`, `src/formation/`)

Slots around a node that bullets fly into, ride in, leave (`launch`) and come
back to. Orbiting (§11, homing) is steering; a formation gives every bullet a
place of its own.

| Piece | Where | Notes |
|---|---|---|
| Settings and layouts | `formation/formation_layout2d.*` | `FormationSettings2D` (every knob, defaults), pure math from settings to spots (Ring / Line / Wings / Grid / Trail / Custom: ids serialized), `FormationTrail2D` (the path the center flew, by distance). Runtime, preview and `get_slot_transform` share it |
| Who sits where | `formation/formation_state2d.*` | `FormationState2D`, a `std::shared_ptr` of the node and of every volley with members: the slot table, joins (`SlotFinder`: first free / nearest in O(log n) amortized), launches (order, aim, one by one, automatic), recall, places per frame (`before` / `now`), due events. Holds raw volley pointers ONLY between `begin_sync` and the end of the same call: the table is rebuilt from the bullets' own seats (`FormationSeat2D` per bullet) by `BulletFactory2D::formation_sync` before every use, so nothing goes stale |
| Bullets | `bullet_volley/bullet_volley2d_formation.cpp`, `step_held` / `step_launched` in the tick | `formation_hold_bullet` (fly in / return), `formation_launch_bullet`, `formation_release_bullet` keep `formation_members` exact; `release_life` drops the seats, a wake re-checks the slot at once, a killed or frozen bullet simply is not reported (its slot is free) |
| Pass | `factory/bullet_factory2d_formation.cpp` | `run_formation_pass` after the flock pass: pose of the node, slots advance by the slowest time factor among the volleys with held bullets, waiting bullets get slots, launches; `dispatch_formation_events` after the volleys moved (user code: ids and epochs re-checked) |
| Node | `formation/bullet_formation2d.*`, `formation_properties2d.inc` | ONE row per inspector property (declaration, validated setter, bind). Free inside user code acts like `queue_free()` (§12.3); freed, its bullets fly on. The preview is a canvas item |
| Spawner | `bullet_spawner/bullet_spawner2d_formation.cpp` | `formation_path`, `formation_fill_only` (a shot is cut to the free slots, `volley_skipped("formation_full")`), armed before `pre_shoot` |

A held bullet: `delta = min(travel_speed dt, way) + slot shift x swing`, then
exactly the slot. No absolute drift adds up, a moved slot (settings, close
ranks) is one more way to fly. New knob = a field in `FormationSettings2D` + a
row in the `.inc` + docs; new layout = the next enum id + a case in
`formation_layout2d`. Tests: `test_project/tests/formation/`
(`FORMATION_SEEDS=<n>` and `TWIN_SEEDS=<n>` soak), the `formation` feature of
FeatureMix, the chaos fuzz. Cost (`formation_2k_orbit`): ~0.1 us per held
bullet and tick; nothing for volleys without members (one hoisted pointer).

## 36. Zones (`BulletZone2D`, `src/zone/`) and property tables

Areas that answer the bullets they touch. Plain math in the factory, no
physics; nothing armed = one empty loop per sweep.

| Piece | Where | Notes |
|---|---|---|
| Geometry | `zone/zone_shape2d.*` | `ZoneShape2D`: circle, ring (a hole is a side of its own), an arc of either or a rectangle in the zone's frame, double precision: `side_of`, `first_touch` (a disc's way against the shape, exact), `way_out` |
| Plain data | `zone/zone_look2d.*` | `ZoneLook2D` (now, before and the path between: a turning rectangle in 0.02 rad steps), `ZoneMarks2D` (per volley: who is in the zone and from which side), `ZoneTouch2D`, `ZoneCatch2D`, `ZoneField2D` |
| Bullets | `bullet_volley/bullet_volley2d_zone.cpp` | `zone_note_origins` before the move (`zone_note_jump` after a teleport), `zone_look` after it, `zone_mirror` (the bounce's own `commit_reflection`), `zone_turn` (`turn_bullet`: the whole flight, fall and drift included), `zone_place`; `step_zone_field` in the tick |
| Pass | `factory/bullet_factory2d_zone.cpp` | `prepare_zones` (fields, origins) before the volleys, `run_zone_pass` once volleys and lasers moved, before clashes, splits and emitter shots; `answer_zone`: marks, signals, then the answer, `used_up` last. Volleys and zones are read again by id after user code; `note_refused` latches a setup error until a setting changes |
| Node | `zone/bullet_zone2d.*`, `zone_properties2d.inc` | one `Sight` per factory (where it was, whom it knows); free inside user code acts like `queue_free()` (§12.3); the preview is a canvas item |

- The "deeper than one step can explain" test (a bullet let in before the
  zone became a shield) counts the zone's shift, growth AND turn: without the
  turn a long shield that spins let slow bullets in.
- Arcs (`arc_degrees` < 360; `ZoneShape2D::arc_*`): a bullet can get around
  their ends, so its side is taken anew from where it stood a step ago
  (`met_side`), and a way out must prove that it leads out of the WHOLE arc
  (`offer`): out of one end of the gap may be into the other. Between two ends
  that close in, a bullet moves farther than the zone did (`WayOut::leverage`).
  A bullet without a size (`count_bullet_size` off) stands ON the edge it was
  put on, give or take float32: its side comes from the edge (`Nearest`), never
  from the difference of two equal places. A way out deeper than the zone moved
  is tried on the other open side before the bullet counts as let in.
- Reflections come after the volley's buffer went out: a turned bullet goes out
  with one more upload at the end of the sweep.
- `reset_physics_interpolation()` reaches a node only while the project's
  physics interpolation is on: `reset_sweep()` always works.
- Lasers: `LaserVolley2D::touches_zone` tests the beams along the zone's
  stops; a laser that fades already is left alone.

Cost (`zones_10k_flight`: 6 moving zones, ~3700 of 10000 bullets inside one):
~0.38 ms on top of a 0.28 ms tick. A volley whose bounds are out of a zone's
reach is skipped whole, then every bullet by one distance, only then exactly.
A volley no zone may take (`can_hit_mask`) is not even measured
(`any_zone_may_take`; `debug_get_zone_stats().bullets`), a far one costs ~28
instructions per bullet (`zone_measure`: bounds only, four numbers at a time).

Tests: `test_project/tests/zone/` (`ZONE_SEEDS`, `SHIELD_SEEDS` soak), the
`zone` feature of FeatureMix, the chaos fuzz, `zones_10k_flight`.

**Property tables** (`core/property_table2d.hpp` + `property_table_*2d.inc`):
a plugin node lists its inspector properties in ONE `.inc` file
(`ROW_BOOL`, `ROW_REAL`, `ROW_INT`, `ROW_ENUM`, `ROW_OWN` for a hand-written
setter, `ROW_GROUP`: name, hint, check, refusal text) that expands into
declarations, checked setters ("<Class>: <prop> ..., keeping the old value.",
same value = no-op) and binds; `core/node_preview2d.hpp` holds the preview
switches such a node shares. Formations and zones use them; a new node does too.

## 37. Turrets (`BulletTurret2D`, `src/turret/`)

"Find a target, turn to it, shoot while on it" for any spawner under the node.

| Piece | Where | Notes |
|---|---|---|
| Node | `turret/bullet_turret2d.*`, `turret_properties2d.inc` | `run_frame`: is the target still there and in reach (every frame), search (every `search_interval_sec`, at once when it is gone), measure its speed, turn, report. Runs in the same callback as its first gun (`steps_in_physics`), before it (a parent processes first), on its gun's time |
| Whom | `search`, `call_roll`, `in_range`, `sees` | the focus first, then `TargetSource`. A group is walked once per frame for all turrets (`roll_calls`, static, dropped with the last turret: it holds StringNames). THE target filter, never itself, its ancestors or its parts. `pick_property` is user code (`read_values`: guarded, everything re-read by id after it) |
| Math | `turret/turret_math2d.hpp` | `seconds_to_meet2d` (lead, counts the barrel's length), `turn_in_arc2d` (never through the part the arc leaves out). Angles are the node's own `rotation`, measured in its parent's frame: any turned, scaled or mirrored parent |
| Guns | `PatternSpawner2D::find_turret` / `held_by_turret` / `get_turret_target` | `ShotCadence2D::held` keeps a due shot loaded; the check costs one id lookup per due shot, nothing without a turret |
| Same target | `HOMING_SOURCE_TURRET`, `LASER_TARGET_TURRET` | no target: they fly straight, no warning; no turret above: one warning |

The speed of a target is measured per PHYSICS frame, whatever moves it, and
averaged; until it is known a leading turret is not on target (a first shot
without it would miss). Picking the same target again keeps the measurement.
Tests: `test_project/tests/turret/`. A new pick = the next enum id + a case in
`search`.

## 38. Looks (`BulletLook2D`, `src/look/`)

A bullet drawn entirely by ONE shader from a few numbers per bullet and tick:
body, tail, particles, circling shapes, all in the volley's one draw call. The
CPU never knows a particle. Everything else (hits, homing, splits...) is the
plain bullet.

| Piece | Where | Notes |
|---|---|---|
| Resources | `look/bullet_look2d.*`, `look_layer2d.*`, `look_burst2d.*` + `look_*_properties2d.inc` | `BulletLook2D` (layers, bursts, coloring, `size`, `afterglow`), layers `LookBody2D` / `LookTail2D` / `LookParticles2D` / `LookSatellites2D`, `LookBurst2D` (triggers = `EffectLayerData2D` ids as bits, `every_sec`, sound). A serial goes up with every edit, a layer's included; `refresh()` (every spawn) notices arrays edited in place. A layer hands the shader its numbers through `plan()` |
| Presets | `look/look_presets2d.*`, `look_presets_elements2d.cpp`, `look_presets_things2d.cpp` | ordinary layers and bursts, never code paths of their own (`LookPresets2D::make` names the family of an id); `get_matching_preset` compares the resources |
| Pictures | `look/look_pictures2d.inc` (ONE row per picture: enum, bind, inspector name, where it comes from), `look_shapes2d.*` (the ATLAS tiles, painted by code: plain C++, one `case` per tile) | a new shape = a row + a `case` in `spot_at`; a new shader picture = a row (`CODE`) + a `BB_P<id>` part in `PICTURES` |
| Shader | `look/look_shader2d.*` (code per `LookFeatures2D`: only the pictures and kinds a look has are compiled), `look_library2d.*` (one `Shader` per feature set, the shared shape atlas and noise, one per process while used) | the contract of the per-instance numbers is at the top of `look_shader2d.cpp`, written by `look_instance2d.hpp` |
| Own code | `look/look_own_code2d.*`, `settle_shader` in `look_paint2d.cpp` | the user's `ShaderInclude`s (`look_picture` per layer, `look_color` / `look_move` per look): kept apart by `#define`s, uniforms of one name shared, every global of ours starts with `bb_` / `BB_`, every local of ours is renamed behind them. A shader without uniforms did not compile (headless too): the piece at fault is found alone, reported once, remembered (`give_up_on`) and left out |
| Paint | `look/look_paint2d.*` | plans + coloring -> one `ArrayMesh` (all quads) and one `ShaderMaterial`; both objects survive every edit, so whatever draws with them follows live |
| Factory | `look/look_renderer2d.*`, `factory/bullet_factory2d_look.cpp` | `LookStage2D` per look (and turn of the texture), shared by its volleys; `LookGhosts2D` (`look_ghosts2d.*`): bursts and afterglow, blocks of up to 1024 in one MultiMesh, written once and aged by the shader; a clock of their own (bullet time); stages nobody used for 1200 sweeps are dropped |
| Paths | `look/look_paths2d.*` | `LookPaths2D`, one per `LookStage2D` that leaves something behind (a tail, particles with `follow` < 1): where every bullet really flew, 32 places on even moments of its own clock, a row per bullet in a texture array. A layer is one moment of all rows, so a tick uploads a layer or two. What a gone bullet left in the air (afterglow) takes its row over. `place_at` is the CPU twin of the shader's `bb_place` |
| Volley | `look/volley_look2d.hpp`, `bullet_volley/bullet_volley2d_look.cpp` | 36 bytes per bullet; `worn` (null = no look) is all a plain volley ever tests |

Rules and facts:
- Per bullet the shader gets: its axes as long as `texture_size`, its place, the
  way of its last tick (in the two floats of a 2D instance Godot fills but never
  reads: `MODEL_MATRIX[2].xy`, both renderers, 4.5 to 4.8), its path (a code of
  28 bits in two half floats, read with `packHalf2x16`) or, for a look that
  leaves nothing behind, its eased velocity, its clock (starts over at 32 s:
  `is_old`) and its dice (one of `LOOK_SEEDS2D` = 512).
  Never `INSTANCE_ID`: a y-sorted bullet has another number in
  every row (§40). The Compatibility renderer keeps INSTANCE_CUSTOM as HALF
  floats: whole numbers up to 2048 only, so clock and dice share the last two
  numbers (`look_instance2d.hpp` packs them).
- What a bullet leaves behind lies on the way it FLEW, never on one worked out
  from its velocity: guessed from an even turn, the smoke of a homing missile
  hung in the air in a wide wrong curve and swung around with every correction.
  Newest sample: the shader counts a sample only once the bullet's clock is
  surely past it (`floor(end - 0.08)`); one frame with an unwritten one smears
  the tail across the screen. A teleport starts a new path (`jump`): nothing is
  drawn between the two places. `tools/showcase/trail_pixels.gd` proves it in a
  window (every painted trail pixel lies on the flown way, both renderers).
- A velocity becomes a wake only through `wake_of2d` (60000 px/s at most, same
  direction): half floats end at 65504 and the squares of absurd speeds leave float32.
- Interpolation is one uniform per look and frame (`back`); only bullets whose
  axes changed in the tick are written again per frame (`look->turned`).
- Colors: a layer's gradient is baked with the look's color, hue shift and
  saturation (CPU, once per edit); the bullet's own color, the look's gradient
  and random hues are the shader's. `Dye` (`look_paint2d.cpp`) says how a layer
  takes the color of its bullet: its hue replaced (light and dark stay, so a hot
  core stays white), multiplied (textures, gray layers) or not at all
  (`keep_colors`).
- `shader_parameters` have a serial of their own: setting one per frame paints
  nothing again.
- `BulletLook2D::refresh()` (hears arrays edited in place) runs `changed`
  handlers: user code. `BulletFactory2D::look_listen` runs it under the guard
  at the START of everything that dresses bullets (spawn, pool fill,
  `enable_volley`, `set_look`, `play_burst`), before anything is half built.
  Heard in the middle of a spawn, a handler freeing the factory crashed the
  volley's own `add_child`. Letting go of an unused look (`upkeep`) runs its
  script's farewell under the guard. Ticking, throwing and ghosts run none.
- Warm-up (`factory/warm_up2d.*`, `bullet_factory2d_warm_up.cpp`): a renderer
  finishes a shader at its first DRAW (35 to 50 ms per look in Compatibility),
  so `DrawWarmUp2D` draws every new shader once as nothing, with a material of
  its own, one per frame once the level runs. Spawners queue it when they come
  in or get other data (`queue_warm_up`, `collect_warm_up`), scripts call
  `BulletFactory2D.warm_up(resource)`. A new way to draw something (a shader, a
  resource with frames) = a line in `WarmUpList2D::add`. The shaders themselves
  live in `LookLibrary2D` until the plugin is unloaded: 13 to 24 ms per look
  after every reset or level change otherwise.
- `fire_event(trigger, ...)` stands BEFORE the disable at every event site: the
  last bullet's disable ends the life. A new trigger site needs it next to
  `sound_fire`.
- The format (custom data) is part of the pool key (`use_look`).
- A dressed volley's `mesh` and `material` are the look's; the bullet's texture
  is there as `PICTURE_BULLET_TEXTURE`. Without art and size a bullet is as big
  as its hitbox.
- Look at it: `tools/showcase/looks.sh` draws every preset in a window and saves the sheets;
  `laser_looks.gd` and `weapons.gd` next to it do it for beams and weapons.

Tests: `test_project/tests/look/` (`test_look_shaders`: every picture in every
layer compiles, own code; `test_look_paths`: the remembered way against the
flown one), the `look` feature of FeatureMix, the chaos
fuzz, the API storm. New layer property = a row in its `.inc`, a number in
`plan()`, its use in the shader. A class of Godot's used for the first time must
be in `build_profiles/build_profile.json` (its header is generated from it).

## 39. Escorts (`BulletEscort2D`, `src/escort/`)

Bullets that have a place around another BULLET (its leader): circling, hunting,
coming back. A formation (§35) is the same idea around a node.

| Piece | Where | Notes |
|---|---|---|
| Settings | `escort/bullet_escort2d.*`, `escort_settings2d.hpp`, `escort_properties2d.inc` | a Resource, read live by every volley that flies by it; one row per property |
| Plain data | `escort/escort_ride2d.*` | `EscortRide2D` of a volley (null = no escorts, all a plain volley ever tests): one `EscortSeat2D` per bullet (leader + its epoch, place, phase), the tick's shared numbers, `escort_place2d` (spin, flat and tilted rings, breathing) |
| Flight | `BulletVolley2D::step_escort` (tick) | like a formation's `step_held`: `goal - origin`, exactly, so nothing adds up; `approach_goal` on the way; on its own (dive, launch, leader gone) it is an ordinary bullet again |
| Order | `BulletFactory2D::put_escorts_after_leaders` | leaders tick first (sorted by depth, only while an escort exists): an escort stands on the place of THIS tick |
| Joining, API | `bullet_volley/bullet_volley2d_escort.cpp` | `escort_bullets(leaders, escort, leader_bullets, places)`, `leave_escort`, `bullet_break_off`, `bullet_return_to_leader`, readouts; `escort_attach` is THE choke point (`escort_note_armed`), `release_life` drops the ride |
| Whom they hunt | the factory's graze target list of `hunt_group` | THE target filter, shared with every volley hunting the same group; each escort looks every `hunt_search_sec`, spread over it |
| Signals | factory + `BulletSpawner2D` | `escort_broke_away`, `escort_returned`, `escort_leader_lost`: queued in the tick, live right after the move, routed like hits |
| Spawner | `bullet_spawner/bullet_spawner2d_escort.cpp` | `escorts_enabled`, `escorts`, `escorts_spawner_path`: after a shot (`on_shot_fired`, the LAST step of `shoot_once`) the second spawner fires its pattern around every bullet: generated around a bullet flying right, turned as a whole, one volley for all leaders (more past the bullet limit). `shoot_escorts(leaders, escort)` does it by hand |

- A leader is known by (volley id, its life, bullet, bullet epoch), never by a
  pointer kept over a tick. Its death is final: a woken leader is a new one.
- `fires_back_here` walks emitter AND escort links: a circle is refused.
- A teleported leader adds to `led_jumps`: its escorts jump by the same amount,
  without a way (nothing on it is hit, trails start over).
- Riding escorts ignore the despawn bounds (they leave with their leader).
- n escorts per bullet of a shot of m are n * m bullets, each with escorts of its own again: chains
  multiply. The chaos fuzz bounds itself, a game's own numbers are its choice.

Tests: `test_project/tests/escort/`, the `escort` feature of FeatureMix, the
chaos fuzz, the `escort` snapshot, `escorts_2k_hunt` (2000 escorts of 400
bullets hunting 24 targets: 0.29 ms tick, `formation_2k_orbit` 0.20).

## 40. Y-Sorting (`BulletFactory2D.y_sort_bullets`, `src/ysort/`)

Godot sorts CHILDREN of a node with Y Sort Enabled by the y of their origin. A
volley is one canvas item, so while the switch is on everything the factory
draws is drawn a second way: as rows, canvas items below the sorted node.

| Piece | Where | Notes |
|---|---|---|
| Rows | `ysort/y_sort_stage2d.*` | `YSortStage2D`: `begin`, `add` (quads out of a MultiMesh buffer) / `add_mesh` (triangles) / `seat` (a node of its own), `show`. One row = one look x one height of `y_sort_step` = one item. `YSortLook2D` is everything Godot would draw differently (mesh, texture, material, z, light mask, `YSortKind2D`...): bullets that agree in it share rows, whoever fired them |
| Seats | `YSortSeat2D` | an attachment is a node: its canvas item is hung below an item in the row, the node notices nothing. Not while it `stands_elsewhere` (top level, below another CanvasItem) |
| Lines | `ysort/y_sort_cuts2d.hpp` | `YSortCuts2D`: where a line crosses row edges. `LaserMesh2D::join` puts a section into a FINISHED strip there, so a cut beam is the same picture (cutting before mitering folded bends over themselves) |
| Bullets | `bullet_volley/bullet_volley2d_ysort.cpp` | own item hidden (`y_sort_hide_item2d`), nothing uploaded; hands over its batch buffer, trails, attachments |
| Lasers | `laser_volley2d_render.cpp` | the same mesh builders with `cuts`; the warning line is a strip of the plugin too (`build_warning_mesh`) |
| When | `factory/bullet_factory2d_ysort.cpp` | `touch_y_sort()` wherever something to see changes; drawn ONCE per frame from `RenderingServer.frame_pre_draw`, connected only while sorting; again when the sorted node moved. Headless Godot draws no frames: the `debug_get_y_sort_*` readouts draw |

Rules and facts:
- A row stands at its LOWER edge: a bullet is never under something at its own
  height (at the middle an enemy hid half of the bullets on top of it).
- Inside a row: kinds in the order of `YSortKind2D`, then looks by age, then
  newer volleys and lasers on top (`y_sort_age`, a number per life: a pooled
  volley that is fired again is new).
- A bullet's row is where it is DRAWN: interpolated, and for a dressed one its
  shader's step back (`YSortSource2D::back`).
- Rows own what they draw with (Refs): Godot prints an error for a material
  freed before the next drawing. The last Ref may be a script's farewell, so it
  goes in a deferred, guarded call (`say_y_sort_farewells`).
- A MultiMesh that had data never gets a null mesh (Godot's RD renderer
  complains; headless does not show it).
- Tests look at the END of a frame: under interpolation bullets glide in
  `_process`, and `await idle()` resumes before it
  (`await get_tree().create_timer(0.0).timeout` after it).
- `v.multimesh.buffer` is old while sorting (nobody draws it).
- A new thing the factory draws needs: a kind, its `y_sort_offset`, `add` or
  `add_mesh`, `touch_y_sort`, a place in `tools/showcase/y_sort_pixels.gd`.

Look at it in a window: `tools/showcase/y_sort_pixels.gd` compares the painted
pixels with the order Godot must paint (`tests/common/y_sort_probe.gd`) and the
sorted picture with the plain one, per renderer, with and without HDR and pixel
snapping. It found what no headless test can see (looks that rolled new dice in
every row, a warning line without its soft edge).

Cost: off 0 (instruction counts unchanged), `y_sort_10k_flight` +0.28 ms a
frame, `y_sort_volleys_800` (850 volleys, 40 lasers, effects) +1.3 ms.
Tests: `factory/test_factory_y_sort`, `test_factory_y_sort_crowd` (enemies and
bullets on top of each other; `Y_SORT_SEEDS=<n>` soaks), the `y_sort` feature of
FeatureMix, the chaos fuzz, the `y_sort` snapshot, example 22.

## 41. The bullet debugger (`BulletFactory2D.is_debugger_enabled`, `src/debugger/`)

Shows what the physics sees and what happened to every bullet. It only looks:
no hit, random number, signal or volley changes while it is on
(`factory/test_factory_debugger` `test_it_changes_nothing`), and nothing of it
runs while it is off (`debugger_hears_bullets`, one bool where bullets leave).

| Piece | Where | Notes |
|---|---|---|
| Settings | `debugger/debugger_settings2d.hpp`, `debugger_properties2d.inc` | the factory's Debugger group (a property table, §36); every change hands the debugger all of them (`apply`) |
| Node | `debugger/bullet_volley_debugger2d.*` | knows volleys by id only; one MultiMesh of hitboxes per volley, three canvas items over them (lines, marks, card). A canvas item, never a node, per drawing; `PROCESS_MODE_ALWAYS`, so a paused game can be looked at. It moves along when the factory changes its canvas |
| Hitboxes | `debugger/hitbox_outline2d.*`, `BulletVolley2D::get_hitbox_poses` | the poses last written to the physics server (`all_cached_shape_transforms`), flying ones and those that are out in two colors. `debugger_draw_inactive` (on by default) also shows the pool: a contract, the user wants it. A volley that rests is drawn once (`settled`). A see-through color drowns in white over a glowing (HDR) bullet: the mesh has a rim of two more layers on top, a laser's box is drawn twice |
| Marks | `debugger/bullet_marks2d.*` | the hitbox at the moment of a hit, bounce, clash, laser hit or leaving; aged in bullet time (a pause or `time_scale` 0 keeps them). Same words close together share one label |
| Card | `debugger/bullet_inspector2d.*`, `BulletVolley2D::debug_describe_bullet` | the bullet at the mouse, or the one a script follows; its way with a cross per tick; two seconds longer than its bullet |
| Writing | `debugger/debug_pen2d.*`, `debugger/node_words2d.hpp` | text in window pixels whatever the camera does; a node is called "Goblin/Hurtbox": its scene, then its part |
| What happened | `factory/bullet_factory2d_debugger.cpp` | `debugger_mark(...)` for a touch, `debug_bullet_leaves(...)` at every disable (its cause is the event log's: a new cause needs a row in `WORDS`) |

- A new place where bullets touch something calls `mark_touch` / `clash_mark`
  after the count and before the signal (a handler may free everything).
- With physics interpolation the sprites glide up to one tick behind the
  hitboxes. That is right: do not "fix" the hitboxes.
- `debug_get_debugger_meshes()` and `debug_get_debugger_layers()` read back what
  is drawn (headless Godot draws nothing).
- In a real window `Input.parse_input_event` does not move the mouse Godot
  reads: scripts use `root.warp_mouse(at)` (headless: `mouse_to(pos)`); pictures of
  the showcase need `img.linear_to_srgb()` (HDR 2D).
- A Godot class used for the first time needs a row in
  `build_profiles/build_profile.json`, with the classes of its methods' arguments
  (`Font.draw_string` was missing until `TextServer` was there).

Tests: `factory/test_factory_debugger`, `laser/test_laser_debugger`, the
`debugger` feature of FeatureMix, the chaos fuzz (switched, reconfigured and
freed in the middle of battles). Cost while on: `debugger_10k_flight`.

## 42. Combat (`src/combat/`: hurtboxes, damage, statuses, explosions)

What happens to whoever is hit, without a script, including statuses on flying
bullets (`src/combat/volley_statuses2d.hpp`, `src/bullet_volley/bullet_volley2d_status.cpp`).

| Piece | Where | Notes |
|---|---|---|
| What a hit does | `combat/hit_payload2d.*`, `hit_payload_properties2d.inc` | `HitPayload2D`: damage, statuses, explosion + trigger bits, `damage_scale`. One set of properties for `BulletVolleyData2D` and `LaserData2D` (group Combat); a volley holds its own copy (`hits`, changed in flight, forgotten by the pool), a laser reads its data live. `deal_to` runs AFTER the hit signal's handler, `explode` stands in `fire_event` (both classes) |
| Whom | `combat/bullet_hurtbox2d.*`, `hurtbox_properties2d.inc` | `BulletHurtbox2D` (an Area2D): health, flash, touching, death, health bar (canvas items). Every way to lose health ends in `hurt`. Its circle is a shape owner without a node; CollisionShape2D children replace it. `draws_itself`, `run_character`, `on_hurt` / `on_died` / `on_revived` are there for characters built on it |
| Statuses | `combat/bullet_status2d.*`, `status_properties2d.inc`, `status_presets2d.*`, `status_surfaces2d.inc` | the resource, 18 presets; a new surface = a row in `status_surfaces2d.inc` + `bb_surface_<id>` in `status_shader2d.cpp` |
| Who has which | `combat/status_stack2d.*` | `StatusStack2D`: plain data and time, no user code: `add`, `advance` (gives back damage, bursts, ended ones), products of the scales |
| How it looks | `combat/status_paint2d.*`, `status_shader2d.*`, `status_carrier2d.*` | one `ShaderMaterial` per carrier, up to 8 surfaces, put on the pictures below the body. A picture with a material of its own is left alone (one warning). `slow_guns` sets `PatternSpawner2D::status_fire_rate` |
| Explosions | `combat/bullet_explosion2d.*`, `explosion_properties2d.inc`, `explosion_presets2d.*`, `look/look_presets_explosions2d.cpp` | the resource, 20 presets made of `LookBurst2D`s (`delay_sec`, `offset`, `scatter` in explosion sizes) |
| Pass | `factory/bullet_factory2d_combat.cpp`, `combat/combat_queue2d.hpp` | `set_off` throws the picture at once (no physics, no hits), everything else waits in `CombatQueue2D` for `flush_combat` (after the clash pass, before splits). What goes off in it waits for the next sweep: no endless chain. `find_targets_in_circle`: exact distances through `ShapeFootprint2D`, nearest first, then the older id |
| Any node | `BulletFactory2D.give_status` | `WornStatuses2D` per node; its damage is only told (`status_damage`) |
| Flying bullets | `combat/volley_statuses2d.hpp`, `bullet_volley/bullet_volley2d_status.cpp` | `std::unique_ptr<VolleyStatuses2D>` on `BulletVolley2D` (null = one pointer test per tick, `flies_straight` skips it). Per-bullet `StatusStack2D` in `entries` + O(1) `slot` index + `pace` float array; linear compaction in `advance_statuses`. Given via `BulletVolley2D` API, `BulletFactory2D.give_status_in_circle`, `BulletExplosion2D.BULLETS_GET_STATUSES`, `BulletZone2D.bullet_status`, and `BulletClash2D.gives_statuses` (bullets and beams) |
| Camera | `core/camera_shake2d.hpp` | adds to `Camera2D.offset` and takes back exactly what it added |

Rules and facts:
- `fire_event(trigger, ...)` is THE place of a bullet's looks, bursts and
  explosion; it stands before the disable (§38).
- An explosion's picture may roll dice, its fragments may not (they fly the same
  way in every run).
- A beam, bolt, chain or explosion passes an area whose `monitorable` is off,
  like bullets do: that is how the dead are flown through. `settle_monitorable`
  is deferred (the server may be handing out hits).
- `NodePreview2D` switches transform notifications off only if it switched them
  on: an Area2D needs its own, without them its body stays where it was.
- `TEXTURE` can't be handed to a function in a canvas shader (the headless
  renderer prints `custom_samplers`): sample it in `fragment()`.
- A status preset may hold explosions, an explosion preset statuses: no preset
  explosion may give a status whose end explosion gives it again.
- Whoever hurts is told by id: a spawner, a hurtbox or null, never a volley.
- Flying-bullet statuses: `advance_statuses` runs before `move_bullets` (plain
  data, refreshes `pace` before advancing so the expiry tick moves at the old
  pace), `sync_status_paces` right after `move_bullets`, and
  `dispatch_status_events` after escort dispatch. Pace 0 skips steering/forces/spin
  (after formation/escort check) while keeping hits, graze, clashes, expiry, and
  culling; non-zero pace scales movement, homing, flock, acceleration, drag,
  orbit, rotation, and CCD (whole-volley clocks such as shared curves and wobble
  stay on `curves_elapsed_time`). Emitter bullets scale by `fire_rate_scale` (0
  holds without catch-up); `damage_per_sec`/`damage_taken_scale` are no-ops.
- Timed endings run `bullet_status_ended` -> `end_explosion` -> `bullet_end`
  (Fly On, Destroy cause `"status"`, Split stage 0); a handler that disables,
  wakes, or re-applies the same status vetoes the explosion and `bullet_end`.
  Unannounced statuses (`ActiveStatus2D::announced == false`) never emit `ended`
  (both bullets and hurtboxes). `death_explosion` fires on hit/clash kills only.
  Leaving, `disable_bullet`, and pooling drop statuses silently; split/pickup/emitted
  children inherit none. All last `Ref<BulletStatus2D>` drops in givers run under
  `GuardedStatusDrop2D`.

Not built yet: drawing status shells around flying bullets (`bullet_shell_scale`,
y-sorting of shells), and FeatureMix, chaos fuzz, snapshot flights, and
benchmarks for combat.

Tests: `test_project/tests/combat/`, `integration/test_release_free_matrix`
(freeing from every signal). Look at it: `tools/showcase/statuses.gd` draws
every status or explosion as a sheet.
