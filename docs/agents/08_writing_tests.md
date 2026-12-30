# 8. Writing tests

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
  `_handler` (inside the sweep: only what is legal there). Every list the test
  keeps is emptied in `before_each`: a seed that plays differently after another
  one is a harness bug (`upgrades` once handed over the last gun's). In DEBUG builds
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
