# 23. Flocking (`BulletFlock2D`, flock pass, spawner group)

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
