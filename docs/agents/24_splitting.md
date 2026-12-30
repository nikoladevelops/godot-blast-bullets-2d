# 24. Splitting (`BulletSplitData2D`, capture, flush, spawner group)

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
