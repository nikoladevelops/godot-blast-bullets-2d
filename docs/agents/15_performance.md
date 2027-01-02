# 15. Benchmarks and performance lessons

### 15.1 Running

```sh
python3 tools/run_benchmarks.py                     # 61 headless scenarios x5 (median)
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
  pair (one-shot effect shards hand out raw `MultiMesh *`).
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
- Flocking (§23). The grid stores each sorted field contiguously. For a
  sized flock with a heading, no view cone and neighbor range at least as
  large as the positive separation range, four candidates can share the
  range and sideways push math. Leave short runs and the last one to three
  places under the cap to the scalar loop. Keep both Newton steps and add
  each lane in visit order, including a coincident pair resetting crowd to
  one. GCC and Clang use native four-wide vectors where available. Other
  builds use the scalar loop. Dense grids have an empty two-cell border
  for the two rings. Sparse grids still use exact hash lookups.

  Ryzen 7 8840HS, GCC -O2, 2027-01-02. One-thread cycles per check cover
  `solve` from grid construction through steering, replaying every 25th
  active frame captured from each scene (user hardware counters, serial
  worker shim, no engine gather or cache writeback). Pass times are Godot
  headless `pass_usec`, median of five 300-frame medians on a shared machine.
  The two columns measure different work. Before = 17c8898a.

  | Scene | Ideal cycles/check | Before | After | Pass before → after (µs) |
  |---|---:|---:|---:|---:|
  | `flock_10k_flight` | ~8 | 46.17 | 26.22 | 646 → 530 |
  | `flock_5k_stacked` | ~8 | 49.68 | 23.50 | 364 → 288 |
  | `flock_2k_swarm` | ~8 | 37.86 | 37.04 | 231 → 153 |
  | `flock_homing_bursts` | ~8 | 51.26 | 28.22 | 258.5 → 144 |
  | `flock_10k_interval` | ~8 | 53.13 | 31.31 | 567.5 → 487 |

  Eight cycles is a full-push arithmetic estimate (about 45 float operations
  in four lanes), excluding traversal, reduction and scheduling. At 4.2 GHz
  and 327,819 checks that is 0.62 ms on one core, roughly 0.1 ms on eight.
  Flight still takes 3.3× the estimated cycles and 5.3× that pass time.
  The sorted fields alone are 32 bytes per candidate, about 10 MiB of
  logical reads in flight, mostly reused within cells. Grid construction
  alone took ~0.6 million cycles in the original serial replay. The remaining
  scalar work includes ordered sums, rotated run tails and the grid sort.
  Only 38% of swarm members were in runs of eight or more, versus 97% in
  flight. Moving just the range test to vectors or copying all ring members
  to a flat list did poorly in earlier trials.

  `ParallelWork2D` requests one helper per 256 bullets due. At 512 the
  updated swarm took 242 µs, with only three helpers. Give each element one
  writer, make shared sums atomic and keep engine and user calls out of the
  job. The caller never waits for a worker that has not started.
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
- In `emitter_storm`, one direction load took 19% of `move_bullets` samples. Prefetching seven arrays
  two volleys ahead saved only 2.6% of frame p50 (1.272 to 1.239 ms, best of five alternating runs).
  Frame p95 rose from 1.519 to 1.563 ms. We dropped the change because it missed the 8% target.
- Animated bullets (`volley_10k_animated`: 100 volleys x 100, 8 frames @ 12 fps,
  20 volleys flipping per tick): tick p50 ~0.126 ms vs 0.123 ms for an identical
  100x100 static control (+0.003 ms, ~2.4% of tick) and 0.101 ms for
  `volley_10k_flight` (10x1000). Bullet sprite animation already runs once per
  volley per tick (`advance_sprite_animation` -> `show_animation_frame`, zero
  per-bullet work); only `EFFECT_TRAIL_FOLLOW` trails (`write_trail_from_global`)
  still evaluate animation frame/spin/ramp/fade and write transforms per bullet.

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
- Trail layers the same way (`bullet_volley2d_trails.cpp`): one pass per layer
  after the move loop, one upload per changed shard, sine and cosine of a facing
  kept until it turns. Tick p50 `volley_10k_trail` 0.66 -> 0.21 ms,
  `volley_10k_trail_dressed` (offset, scale, spin, ramp, fade) 1.24 -> 0.24,
  `trails_fx_2k` 0.15 -> 0.05; `volley_10k_flight` (no trail) stays at 0.10.
  Still one `Gradient.sample` per bullet: a `color_ramp` with `random_start_frame`.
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
- On a phone (Mali-G57, arm64 release) a physics query costs 3 to 5 us, most of it
  the Dictionaries of the answer. Continuous collision asks once per group of
  bullets and works the rest out (`RoundBox2D`): `ccd_fast_shots_2k` spikes 67 -> 16 ms.
- `get_viewport()` takes a lock: asked twice per flying sound it was a quarter of all
  instructions of the app in `sound_flight_10k`. What an offer needs of the engine goes
  through `OfferCache`.
- Lightning: what counts is the data handed to the renderer. Flares are instances
  of one disc mesh from 12 per laser on, the way across a line is worked out once:
  bolts -16 to -23%, chains -12% instructions of the whole app.
- A phone changes its clock all the time: compare `simpleperf stat` instructions,
  not milliseconds of a light scene, and never a scene run alone with one from a scan
  (the same library: `volley_10k_flight` 1.4 ms in a scan, 0.5 ms in a short run).
- Web builds are made without LTO (01-2027): 7.7 instead of 15.6 MB (1.9 instead of 2.8 MB
  compressed), and over eight scenes, four rounds each in Chromium, no difference beyond the
  noise of 5 %. `-msimd128` (Godot's own templates use it) brought nothing measurable either, so
  it stays off.

### 15.4 Where four cores would help (2027-01-02)

On the Ryzen 7 8840HS, Godot 4.8 headless debug, none of these jobs justified
a worker pass. Times are ms per frame. The last column estimates the **whole
frame** with perfect division of the math across four cores and one dispatch
per frame, even where the work is spread across many volleys.

| Scenario | Frame p50 now | Math estimate | Four cores | Decision |
|---|---:|---:|---:|---|
| `spin_10k_interpolated` | 0.571 | 0.228 | 0.415 | Below 0.3 ms |
| Storm, one laser × 64 bolts | 0.542 | 0.203 | 0.405 | Below 0.3 ms |
| Storm, 64 lasers × one bolt | 0.573 | 0.208 | 0.432 | Below 0.3 ms even combined |
| `curvy_lasers_256`, body meshes | 0.895 | 0.267 | 0.710 | Below 0.3 ms even combined |
| `curvy_graze_300`, body meshes | 1.249 | 0.260 | 1.069 | Below 0.3 ms |
| `curvy_graze_300`, polyline distances | 1.249 | 0.160 | 1.144 | About 8% of frame saved |
| `clash_5k_bounce`, pair checks | 1.012 | 0.133 | 0.927 | About 8% saved |
| `y_sort_volleys_800`, row inputs | 3.870 | 0.286 | 3.671 | About 5% saved |

- Five runs per case at fixed 60 fps, normal warmup and measurement lengths.
  Storm uses the phone job's 300 px blue bolts sweeping at 40°/s through 90°.
  Used `perf stat` and sampled user cycles with DWARF stacks at 2800 Hz.
  Multiply each run's frame p50 by its sample share between first and last
  observed factory tick or draw, then take the median. These are estimates,
  including warmup and some bookkeeping, not timed isolated kernels.
- Count plugin leaves under interpolation, lightning construction and body
  meshing, including local vector math. Exclude engine calls and draw submission.
  For graze count `distance_to_polyline2d` alone. Even adding all of
  `update_graze`'s own instructions gives about 0.295 ms. Clash counts
  `meet_groups` and `meet_close` including some contact work. The 0.461 ms
  inclusive `meet_bodies` also builds and traverses the grid. Row inputs
  count `add_mesh`, `add` and finite checks, including writes. Even counting
  shared row lookup and all other plugin leaves there (0.411 ms total) saves
  under 8% of the frame.
- Four-core estimate = frame − 0.75 × math + 0.015 ms. In a separate build
  timing 3,000 rounds of `ParallelWork2D::run` with three helpers and 400 µs
  between rounds, empty dispatch took 4/12/39 µs (p50/p95/p99). Forcing the
  first four pieces to meet at a barrier (2 ms timeout) took 15/754/1671 µs.
  This measures participation plus synchronization. Production never waits
  for helpers to start. The table models median participation, not tail gains.
  Recheck on the target device before extrapolating these laptop results.
- Preparing looks (`warm_up`, Radeon 780M, no shader caches, all 59 presets, ms in OpenGL / Vulkan
  Mobile): 57 shaders 6,400 / 4,750; 42 shaders (`LookFeatures2D::in_code`) 5,400 / 4,050, the same
  pictures to the last pixel and the same ms per frame. Tried and not shipped: every kind of layer in
  one shader 3,750 / 2,780 but 3 % more graphics time, all pictures too 1,550 / 1,370 but 10 % more:
  measure it on a phone first. Godot's own part is 4 ms of processor per shader, ours is 1 to 2 % of it.

### Warm spawn and expiry at 5,000 bullets per frame

Ryzen 7 8840HS, headless debug, fixed 60 Hz. Median of three
`factory_warm_spawn_5k` runs. Each run has 40 warm-up and 200 measured
frames. `perf stat` counts the whole process including setup and shutdown.
The 0.50 ms estimate covers a single cohort (2 MB at 20 GB/s plus two
40 ns shape calls per bullet). A frame also ticks 18 older volleys.

| Measurement | Estimate | Before | Borrow speed entries | + Shape setup |
|---|---:|---:|---:| ---: |
| Frame p50 / p95 (ms) | 0.50 / — | 3.312 / 4.551 | 2.992 / 4.129 | 2.675 / 3.763 |
| Script spawn p50 (ms) | — | 1.453 | 1.175 | 1.070 |
| Instructions / run (billions) | — | 10.732 | 10.096 | 9.774 |
| Cycles / run (billions) | — | 4.496 | 3.997 | 3.901 |
| Movement setup cycles / newborn | — | 593 | 308 | 317 |

The speed array holds 5,000 distinct resources. Its type check and ownership
let setup borrow each slot while copying the speed, maximum and acceleration.
The pool retains no speed references. Main-thread cycle counters around
individual functions also showed that all 19 shape releases happen at
shutdown. No shape is recreated on a matching pool hit.

Newborn culling already disables sleeping shapes. Leaving them alone when
enabling the volley removes 5,000 duplicate server writes in this scene.
At zero collision offset setup can also skip extracting the rotation.
Spawn took 5.54 million cycles per volley, its first tick 0.72 million,
and expiry 0.75 million. The remaining 17 continuing ticks account for
most of the gap between a single cohort and the full frame.
