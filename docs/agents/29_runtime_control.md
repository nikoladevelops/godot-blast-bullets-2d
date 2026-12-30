# 29. Runtime control, colors, per-bullet lifetimes, scale-in, interpolation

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
