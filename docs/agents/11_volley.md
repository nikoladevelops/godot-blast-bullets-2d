# 11. Volley (`src/bullet_volley/`, class `BulletVolley2D`)

One volley = one spawn call = N bullets in one MultiMesh + one physics area.
Per-bullet state is struct-of-arrays (`all_cached_*`, `all_bounce_*`, ...).

### 11.1 File map

```
bullet_volley2d.hpp            the class: fields grouped per feature + declarations
bullet_volley2d_internal.hpp   inline helpers shared by several volley TUs
bullet_volley2d.cpp            lifecycle: spawn, enable_volley (pool reuse), begin/release life, enable/disable/clear bullet
bullet_volley2d_tick.cpp       tick() + move_bullets (THE per-bullet loop) and its stages (hot path)
bullet_volley2d_render.cpp     physics interpolation pass
bullet_volley2d_trails.cpp     trail layers drawn: one pass after the move loop, one float buffer per shard, one upload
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
attachment, reached test) → `step_graze` (only while a zone has a
live target; §20) → `step_speed` (next tick's speed).
A bullet a formation holds (§35) skips every steering stage: `step_held` ->
`step_place` -> `step_graze`; `step_launched` counts a launched one's way back.
The loop is compiled twice (`move_all`): a volley that nothing steers, spins,
holds or pushes (`MoveTick2D::flies_straight`) runs only place, graze and speed.
A new stage must be part of that test, or it never runs for a plain volley.
`given_curves` / `given_patterns` / `given_attachments` say whether any bullet of
this life ever got one (`debug_check_invariants` finds a write that forgot them).
After the loop `write_trails` writes every trail (`bullet_volley2d_trails.cpp`):
what a layer says is read once per pass (`TrailLook2D`), frame, spin and tint
once per volley unless `random_start_frame` gives each bullet its own phase
(`own_phases`). A trail changed between two ticks goes through `write_trail_instances`
/ `hide_trail_instances`, which queue one upload (`queue_trail_upload`).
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
