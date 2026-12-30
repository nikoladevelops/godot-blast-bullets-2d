# 28. Emitter bullets (`BulletEmitterData2D`, emit queue, flush)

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
