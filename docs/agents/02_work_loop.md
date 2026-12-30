# 2. The work loop (this is how the expert works)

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
