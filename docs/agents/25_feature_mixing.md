# 25. Feature mixing (`MixLedger`, `FeatureMix`, cover suites)

Every feature crossed with every other one through the real spawner path,
checked by an oracle instead of hand-picked expectations.

| Piece | Where | Notes |
|---|---|---|
| Debug logs | `factory/bullet_factory2d_effects.cpp`, `_sound.cpp` | `debug_set_bullet_event_log_enabled` (every life start, wake and disable with its cause: hit, lifetime, despawn, clear, split, split_manual, pickup, collect, manual), `debug_set_sound_offer_log_enabled` (every `sound_offer` BEFORE audibility and limits), the effect log (now with `life`). One bool check each while off. A new disable path passes its cause to `disable_bullet_core` / `disable_bullets_bulk` |
| Oracle | `tests/common/mix_ledger.gd` | Bullet life intervals from the event log; rules: one death per life, every offer / effect names a live bullet of its life (closed that frame at the latest), death triggers match the death cause, signals see live bullets (it connects FIRST: attach before any test handler), `bullets_cleared` / `bullets_despawned` name bullets that left that way in the life they name; at most one ricochet a tick, and one more per shield that turned the bullet in it (`watch_zone`). `per_frame_limits` off where `debug_advance_time` ticks inside a physics frame |
| Catalog | `tests/common/feature_mix.gd` | 63 features (`FEATURES`), each = setup in `_configure`, timeline actions in `_act` (teleports 9-27, freeze 12/22, clear 24, pickups 36, orphan 50, park wake 100), proof in `_evidence` (`emitter`: the bullets fire a template whose bullets fire short lasers through a LaserSpawner2D). A run checks the ledger, books, finiteness and what is drawn every frame, then winds down (every bullet out, every volley pooled / parked / freed, every laser finished and pooled, no emitter shot queued); `run_twice` repeats it on the warm pool (no new volleys, the same deaths) |
| Suites | `integration/test_feature_mix_solo.gd`, `test_feature_mix_cover_{a,b,c}.gd`, `test_mix_{teleport,interpolation,animation,speed_curves,trigger_ledger}.gd` | Solo: each feature alone + evidence. Cover: a seeded greedy covering array (every pair, 8 features a mix) + the kitchen sink, sliced over 3 files. The `test_mix_*` suites pin the exact contracts of the named crosses |

Knobs: `MIX_SEEDS=<n>` (with `MIX_FROM=<n>`: only from there on) soaks n cover seeds (~10 s per seed per file),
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
