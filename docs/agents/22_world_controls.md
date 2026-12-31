# 22. World controls (time scale, despawn bounds, randomization, pickups)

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
- "Lying" = nobody pulls it yet (`pickup_lies`: not `pickup_magnet_started`, not pulled itself).
  `get_lying_pickup_count`, `get_lying_pickups_in_circle` and `merge_lying_pickups` walk the living
  volleys; a value belongs to a volley's pickup data, so the merged one is a volley of its own with
  a copy of `into` (`collect_callback` is copied by hand: `duplicate()` skips what is not stored).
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
