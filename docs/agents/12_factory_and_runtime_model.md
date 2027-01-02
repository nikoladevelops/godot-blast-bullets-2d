# 12. Factory, spawner, signals, pooling

### 12.1 Map

```
src/
  register_types.cpp                      class registration
  factory/bullet_factory2d.cpp            lifecycle, containers/debugger, interpolation, tick/render sweeps
  factory/bullet_factory2d_spawn.cpp      request validation, spawn_volley(+_span), pool pre-population
  factory/bullet_factory2d_structural.cpp reset/free_*/clear_*, *_deferred queue, bookkeeping
  factory/bullet_factory2d_effects.cpp    factory-owned one-shot effects
  factory/bullet_factory2d_world.cpp      time_scale, despawn bounds (+ preview layer), area clears/counts + bullets_cleared
  factory/bullet_factory2d_pickups.cpp    bullets -> pickups conversion engine (§22.3)
  factory/bullet_factory2d_stats.cpp      frame stats, monitors, debug_*
  factory/bullet_factory2d_debugger.cpp   the Debugger group, making the debugger, telling it what happens to bullets (§41)
  factory/bullet_factory2d_graze.cpp      graze debug readouts (the factory's detector lives in it)
  factory/graze_detector2d.cpp            GrazeDetector2D: graze target lists (stable slots, scans on the update interval, x-sorted slab order)
  factory/bullet_factory2d_flock.cpp      the per-sweep flock pass over the volley snapshot + debug_get_flock_stats (§23)
  factory/bullet_factory2d_clash.cpp      the clash pass (bullets against bullets and beams) + debug_get_clash_stats (§33)
  factory/flock_solver2d.cpp              FlockSolver2D: gather, exact spatial hash grid, one steering vector per bullet, on several cores (core/parallel_work2d.hpp); FlockConfig2D, FlockView2D
  factory/bullet_factory2d_formation.cpp  the formation pass (after the flock pass), its signals after the volleys, bind / release (§35)
  factory/bullet_factory2d_escort.cpp     leaders tick before their escorts; who escorts whom (§39)
  factory/bullet_factory2d_zone.cpp       the zone pass: fields before the volleys move, the answers after them, pulses (§36)
  formation/   BulletFormation2D (the node), FormationState2D (who has which slot), formation_layout2d (where the slots are), formation_properties2d.inc (§35)
  turret/      BulletTurret2D (the node), turret_math2d (lead, arc), turret_properties2d.inc (§37)
  look/        BulletLook2D and its layers (resources), the shader, LookRenderer2D (what a factory draws through looks) (§38)
  escort/      BulletEscort2D (the settings), escort_ride2d (a volley's escorts as plain data, the math of their places), escort_properties2d.inc (§39)
  ysort/       YSortStage2D (the rows and who hangs in them), y_sort_cuts2d (where a line crosses rows) (§40)
  factory/bullet_factory2d_colors.cpp     instance colors follow the HDR 2D switch of the viewport
  factory/bullet_factory2d_ysort.cpp      the Y-Sorting group, the sorted node, one drawing per frame (§40)
  factory/bullet_factory2d_warm_up.cpp    warm_up: looks, shaders and frames ready before the first shot (§38); factory/warm_up2d.* what there is to do
  combat/      BulletHurtbox2D (the node), BulletStatus2D, BulletExplosion2D, HitPayload2D (what a hit does) (§42)
  factory/bullet_factory2d_combat.cpp     explosions, statuses on any node, the shaking camera (§42)
  zone/        BulletZone2D (the node), zone_shape2d (exact geometry), zone_look2d (the plain data of a pass), zone_properties2d.inc (§36)
  factory/living_list2d.hpp               LivingList2D: the volleys / lasers in a life, the first fired in front (§12.2)
  factory/bullet_crowd2d.*                BulletCrowd2D: physics queries that see past the plugin's own bullets (§14)
  factory/target_shapes2d.hpp             TargetShapes2D: the targets' shapes read once per sweep, for tests without a query (`core/round_box2d.*`: NO / MAYBE / YES, only MAYBE asks Godot)
  factory/collision_cull2d.*              CollisionCull2D: bullets with nothing to hit nearby leave the broadphase (§34)
  factory/bullet_factory2d_lasers.cpp     spawn_laser(+_span), the laser list and pool, tick_lasers, redraws, clears (§27)
  factory/bullet_factory2d_emitter.cpp    the emitter-bullet queue and flush_emits (§28); factory/emit_queue2d.hpp its plain data
  factory/bullet_factory2d_bindings.cpp   _bind_methods
  bullet_spawner/pattern_spawner2d.hpp    PatternSpawner2D (abstract base: WHERE/WHEN to fire); the hooks a spawner type implements (shot_preflight/shot_prepare/fire_shot, process_owned, restart_owned_clocks, ...)
  bullet_spawner/pattern_spawner2d.cpp    wiring, cadence, spin, bursts/telegraph, pattern lists, the shoot_once skeleton, lifecycle
  bullet_spawner/pattern_spawner2d_pattern_properties.cpp  hand-written pattern accessors + presets
  bullet_spawner/pattern_spawner2d_patterns.cpp   scene inputs -> generate_raw, bake cache use
  bullet_spawner/pattern_spawner2d_preview.cpp    preview snapshot/rebuild, pose, debug_* geometry
  bullet_spawner/pattern_preview_draw2d.*         PatternPreviewDraw2D: one preview layer (dots or arrows) as a canvas item under the generator's item
  bullet_spawner/pattern_spawner2d_movement.cpp   Path2D movement, teleport
  bullet_spawner/pattern_spawner2d_randomization.cpp  placement rolls (scale/rotation/position), timing ranges
  bullet_spawner/pattern_spawner2d_graze.cpp      Graze group: target sources + detector, refresh/resolve_graze_targets, ring preview (a canvas item; `debugger/graze_preview_layer2d.hpp` holds its plain ring data)
  bullet_spawner/pattern_spawner2d_sound.cpp      Sound group: entries + listener sources, On Shot / On Telegraph
  bullet_spawner/pattern_spawner2d_bindings.cpp   the base's _bind_methods + _validate_property
  bullet_spawner/bullet_spawner2d.hpp     BulletSpawner2D: what a shot fires as bullets
  bullet_spawner/bullet_spawner2d.cpp     shot hooks (spawn data, fire_shot), graze/sound arming + live re-arm, speed roll, lifecycle hooks
  bullet_spawner/bullet_spawner2d_homing.cpp     homing/orbiting, target resolution, live steering, orphan policy, live-volley API
  bullet_spawner/bullet_spawner2d_flock.cpp      Flocking group: flock_enabled/flock/flock_scope, the shared FlockConfig2D, arming at shot
  bullet_spawner/bullet_spawner2d_formation.cpp  Formation group: formation_path, formation_fill_only, "formation_full" (§35)
  bullet_spawner/bullet_spawner2d_split.cpp      Splitting group
  bullet_spawner/bullet_spawner2d_bindings.cpp   the bullet groups' _bind_methods + _validate_property
  bullet_spawner/bullet_spawner2d_modifiers.cpp  the modifiers list (BulletModifiers2D): sum, size (list, pattern and trigger part: data/shot_modifiers2d.*, take_shot_modifiers)
  bullet_spawner/laser_spawner2d_modifiers.cpp   the same for lasers (LaserModifiers2D)
  bullet_spawner/bullet_spawner2d_shape_burst.cpp  Shape Burst group: the `arrange_slots` hook (shot, readout and preview) + the speed shares at the shot
  bullet_spawner/bullet_spawner2d_colors.cpp     Bullet Colors group (colors handed to spawn_volley_span next to the transforms)
  bullet_spawner/bullet_spawner2d_emitter.cpp    Emitter Bullets group (the shared EmitterConfig2D, cycle refusal)
  bullet_spawner/bullet_spawner2d_escort.cpp     Escorts group: the second spawner's pattern around every bullet of a shot (`collect_shot`, `on_shot_fired`), the refusal of a way back (§39)
  bullet_spawner/bullet_spawner2d_live.cpp       apply_to_live_volleys(LiveVolleyGroup flags), home/aim/speed of live volleys
  bullet_spawner/laser_spawner2d.*               LaserSpawner2D: Lasers + Laser Targeting groups, laser arming, orphan policy (§27)
  laser/       LaserVolley2D (laser_volley2d.cpp lifecycle + API, _tick.cpp phases/geometry/walls/contacts/graze/sound, _render.cpp draw + interpolation)
  data/        inspector Resources: BulletVolleyData2D, BulletSpeed/Rotation/Curves/Wobble/EffectLayerData2D, GrazeZone2D, BulletFlock2D,
               BulletSoundData2D, BulletPickupData2D, BulletSplitStage2D, BulletSplitData2D (every accepted edit emits `changed` once:
               `data/test_data_setter_contract.gd` sweeps it)
  pooling/     VolleyPool (parked volleys per key), VolleyPoolKey2D
  attachments/ BulletAttachment2D + its object pool
  debugger/    BulletVolleyDebugger2D and its parts: hitboxes, marks, lines, the card of a bullet (§41)
  sprite/      sprite_anim2d (THE SpriteFrames rules: resolver, timing, bake loop, SpriteAnim2D, frame_draw_size2d),
               frame_image2d (pixels as Godot draws a frame), frame_texture_cache2d (the factory's frame textures) (§30)
  core/        header-only: warn_once2d, cached_string_names2d, easing2d (Tween port), dynamic_sparse_set, live_object2d (script Variant -> live Object by id),
               collision_shape_helper2d, reentrancy_guard2d, transform_math2d, graze_targets2d (graze target lists' helpers, point target ids),
               node_scan2d (THE target filter of homing and graze, their node-name / children scans, PREVIEW_META_KEY)
```

### 12.2 Flows

- Spawn: `BulletFactory2D.spawn_volley` → `spawn_volley_internal` → pool pop
  by `VolleyPoolKey2D` (bullet count + shape) or fresh alloc →
  `enable_volley` (validates EVERYTHING before mutating; a refused enable
  changes nothing) → `set_up_bullet_instances` (one `set_buffer`). The
  spawner uses the span path (`spawn_volley_span`, no Variant boxing).
- Order: whatever acts on bullets (sweep, signals, timers, clears, zones,
  formations, clashes, pickups, listings) walks `living_volleys` /
  `living_lasers` (`LivingList2D`: active and parked ones, sorted by
  `life_number`), never `all_volleys` / `all_lasers`: there a reused node stands
  where it was MADE, and a level plays differently on a warm pool (another
  bullet gets the last formation slot). Which of two volleys is older is
  `life_number`, never the instance id. Only bookkeeping about nodes (teardown,
  world moves, invariants) walks the storage.
- Factory sweep: the snapshot is (instance id, pointer) pairs, never slots
  (a handler `free()` swap-removes `all_volleys`); `volley_free_epoch` skips
  the ObjectDB lookup unless something was freed; `sweep_tick_stamp` /
  `sweep_timer_stamp` give one tick and one timer pass per volley per step.
- Spawner loop: `_process` runs iff `needs_process()`. Order: movement →
  spin → preview → shooting/bursts. `shooting_*` signals track auto-fire
  transitions only; auto-fire errors are latched (one report per
  misconfiguration until a config setter CHANGES a value: a write of the
  value already held is a no-op and keeps the latch, an Array write always
  counts; ClassDB-swept by `test_spawner_config_ux`
  `test_every_same_value_write_keeps_the_auto_fire_latch`).
- Preview: two canvas items per spawner (`PatternPreviewDraw2D`, owned by
  `SpawnerPreview2D`) under the generator's canvas item, geometry
  snapshotted UNSPUN in generator space; spin/move are the item transform,
  so spinning/moving costs 0 rebuilds / 0 redraws. Redraws are queued once
  per frame (`queue_preview_redraw`, like `queue_redraw`). Spawners sharing
  a generator each own their items; a freed generator takes its item along
  (`lost()`: the next refresh re-attaches to the current generator). No
  node: nothing a script can find, free or receive a tree signal from.
  Readout: `debug_get_preview_layers()`, `BlastTest.preview_drawn_transform`.
- Movement: the spawner travels a Path2D at runtime (`advance_movement`,
  bounded 64-leg catch-up; `Easing2D::ease` parity-tested vs Tween).

### 12.3 The runtime model: user code, frees, structural calls, threading

- Everything runs on the main thread (physics callbacks included); no locks.
  Godot's `process_thread_group` = Sub Thread (on a node of ours or an ancestor)
  froze the game: `core/main_thread2d.hpp` is the first line of every plugin
  node's `_notification` (a new node class needs it too, and a line in
  `_get_configuration_warnings`): Main Thread on entering the tree, or after the
  first tick that arrives on another thread (`test_main_thread`).
  Do not add threads. The one exception is Godot's own: a scene may be loaded
  on a worker thread, so constructors and setters run there. The user-code
  depth is per thread, frames cut for characters are shared under a lock
  (`sprite/shared_frames2d.*`), epochs that setters bump are atomic.
- R1, ONE user-code scope (`core/user_code_scope2d.hpp`): every place the
  plugin hands control to user code runs inside it: every emit
  (`emit_on2d` / `guarded_user_call2d` / `GuardedScope2D`), attachment
  callbacks, timer and collect callbacks, script getters (`Object::get` /
  `call` on targets), `PackedScene::instantiate`, `duplicate()` of user
  Resources, every runtime `add_child` / `remove_child` (`run_user_code2d`),
  resource drops under the guards. Godot's OWN signals count too: a plugin
  call on a node or container may emit one synchronously (`set_texture`:
  `texture_changed`; `move_to_front`: the container's `child_order_changed`;
  `set_visible`; `set_stream` / `set_material`: `property_list_changed`).
  `test_every_signal_godot_emits_for_the_plugin_runs_in_scope` hooks every
  signal of every plugin node and names the ones outside. A NEW user-code
  site goes through
  `run_user_code2d` (or the guards); `integration/test_user_code_scope.gd`
  and `test_release_free_matrix` prove every channel
  (`BulletFactory2D.debug_in_user_code_scope()`). The depth counts
  per thread, in a .cpp (an inline function's static would be a GNU unique
  symbol; macOS uses a pthread key, §14).
- R2, free() inside the scope acts like queue_free(): every plugin class's
  PREDELETE (factory, volley, laser, both spawners, attachment) refuses a
  free while the depth is > 0 and queues it (Godot detaches the node). The
  volley and laser run their normal teardown at once (books stay exact),
  the factory only queues (its teardown would delete children under a
  drain), a spawner applies its orphan policy at once
  (`apply_orphan_policies_once`). "Queued == gone" after user code:
  `user_code_freed2d(node, id)`, `survived_user_code`, `LifeWatch::died()`,
  `factory_gone()`, `shot_owner_dying()`. The plugin's own deletions pass
  (`marked_for_internal_deletion`, laser `internal_deletion`). Pinned by
  `integration/test_free_model.gd`.
- R3, ONE structural gate (`core/structural_gate2d.hpp`,
  `BLAST_STRUCTURAL_METHODS`): `reset`, the `free_*` / `populate_*` pool
  methods, `set_collision_shape_runtime`, `enable_volley` with a new shape
  type are refused inside the scope or the physics query flush (and during
  the factory's own sweep) with ONE text: "<Class>.<method>: can't run
  inside a BlastBullets2D callback (...) or the physics query flush. Use
  call_deferred(...) [or <method>_deferred()]." Everywhere else they run,
  a physics frame included: plain `call_deferred` works. A new structural
  method gets a table row (`regression/test_deferred_matrix.gd` checks the
  table == the proven set). Gameplay calls (clears, conversions, spawning,
  re-arming) stay legal in handlers.
- R4, internal drawings are canvas items, not nodes
  (`core/canvas_draw_item2d.hpp`, `core/fx_shard2d.hpp`): graze rings,
  despawn preview, laser debug overlay, the debugger's shapes, trail and
  one-shot effect shards, the pattern preview (`PatternPreviewDraw2D`).
  Showing, hiding or building one runs no user code, so the move loop, the
  effect aging and a preview rebuild (apart from the aimed target's
  `get_velocity`) run none. Prove a draw
  change in a real window (pixel diff vs the old build). A new RS item starts
  VISIBLE: never cache "already set" server state (no getters).
- The `*_deferred` twins queue through `queue_structural_call` (next idle
  frame) and are safe from anywhere.
  The queue holds plain C++ calls (`std::function`), never method-name
  Callables: `Object::callp` locks the factory for the call, so a `free()`
  of it from a callback inside a deferred reset was refused ("locked
  object"). The flush checks `watch_life()` after every call.
  `free_active_bullets()` DESTROYS; clear/expiry return drained volleys to
  the pool (or park them with auto pooling off).

### 12.4 Signals (live, in-tick) and liveness

- Every bullet signal fires synchronously inside `BulletVolley2D::tick`:
  `area_entered` / `body_entered` / `bounce_*` (drain, impact pose),
  `bullet_homing_target_reached` (after the move),
  `sprite_animation_finished`, `life_time_over` (lifetime pass). The bullet
  is ALIVE in the handler (custom data, transforms, velocity, counts,
  attachment readable).
- The plugin decides afterwards from the post-handler state: a hit kills
  only if the count is still at max (a heal vetoes it); expiry kills only
  bullets whose life was not extended; a homing auto-pop pops only if the
  front is still the reached target; a handler that disabled the bullet
  gets no extra effects; freed targets are skipped; a pause stops the sweep.
- Handlers may spawn and edit bullets freely; structural calls are refused
  there (§12.3): `call_deferred` or the `*_deferred` twins. A call deferred
  from physics still runs inside the physics frame but OUTSIDE the query
  flush, where structural calls are accepted (`integration/test_engine_facts.gd`).
- Routing: a spawner volley emits on its spawner, a factory volley on the
  factory, never both. A signal the live owner spawner has NOTHING connected
  to falls through to the factory (`core/signal_route2d.hpp`,
  `route_owned_signal2d`: hits, bounces, `life_time_over`, `bullet_split`,
  every laser signal), so one global factory handler sees the hits of every
  NPC spawner; the unhandled-event warnings then check both ("(on it or on
  BulletFactory2D)"). A new routed emit uses the helper. The ONE exception is graze (§20): `bullet_grazed` /
  `bullet_graze_exited` bubble to the owner spawner (while alive) and then
  ALWAYS to the factory (graze changes nothing and must outlive enemies). A freed spawner takes its connections along
  (`orphaned_volleys` decides what its bullets do).
- A signal that lacks something gets no further argument: that breaks every
  handler with a fixed list. What a handler may want to know beyond it is asked
  inside the signal, from the volley it names (`get_custom_data`, ...) or, for
  explosions, which are no objects, from the factory (`exploding`:
  `get_explosion_source()`, `get_explosion_custom_data()`; null outside).
- C++ liveness: never carry a raw `Object*` across user code or
  `call_deferred` (godot-cpp converts Variant args before your id check
  runs). Capture `get_instance_id()` before the emit and compare
  `ObjectDB::get_instance(id) == expected_ptr` after (`tick_may_continue`,
  `revalidate_configured_volley`, the movement `alive()` lambda). Stop
  touching `this` when it fails.
- Attachment callbacks (`on_bullet_spawn/enable/disable`, `on_spawn_in_pool`)
  and timer callbacks are plain calls, not signals: Godot locks neither the
  factory nor the volley, so user code may `free()` either in the middle of
  any operation (a spawn, a tick, a clear, a reset, a teardown). After user
  code: a volley tests `survived_user_code(self_id)` (itself AND its
  `factory_life`); a factory operation holds `watch_life()` and stops on
  `died()` (the bool outlives the factory; `this` does not); a loop over
  volleys snapshots (pointer, id) pairs BEFORE user code
  (`snapshot_volley_entries`) and validates each through ObjectDB, never
  reading `get_instance_id()` from a pointer that may be freed; an RAII
  scope re-checks its owner in the destructor (`ReentrancyGuard`,
  `FactoryOperationGuard`). A second `free()` from inside a PREDELETE is
  refused with `cancel_free()` (`predelete_state`); Godot keeps ONE "free
  ok" flag per object, so the refusal also cancels the running deletion,
  which then finishes with `queue_free()`. The factory deletes its children
  inside its own PREDELETE handler: Node's teardown (after the handler) would
  run their callbacks where a second free is no longer refused. A volley
  emitting its OWN signal (`self_emit_depth`: sprite_animation_finished,
  bullet_homing_target_reached) whose handler frees the factory is detached
  and queue_freed by the teardown, never deleted under Godot's emit. Pinned by
  `integration/test_callback_free_matrix`, `test_signal_free_matrix` (run them under
  `tools/run_sanitizer_tests.py --sanitizer address` after touching any of
  this: a write into freed memory passes every assert).
- Emit guard (`core/emit_guard2d.hpp`, `core/emit_on2d.hpp`): Godot refuses
  `free()` on an emitting object ONLY in debug builds (`Object::callp`'s lock
  check is `DEBUG_ENABLED`); an exported release game deletes it in the middle
  of the plugin's code. EVERY plugin emit goes through `emit_on2d(emitter,
  ...)` (never a bare `emit_signal`): spawner, factory, volley and laser keep
  an `EmitGuardState2D`, PREDELETE refuses a free while one is emitting
  (`cancel_free()`) and the outermost emit then `queue_free()`s it. The
  laser's own guard covers the `set_visible` calls of `begin_life` /
  `release_life` / `enter_pool_unfired` (its only self-emitted signal is
  Godot's `visibility_changed`); `spawn_laser_span` and `laser_finished_now`
  re-check the factory life after them, exactly like the volley twin (a
  handler freeing the factory there used to abort the engine). Tests take
  the release path with `BulletFactory2D.debug_free_like_release(object)`
  (C++ `memdelete`, no lock check): `integration/test_release_free_matrix`
  frees the emitter from EVERY signal of the three classes (ClassDB-driven);
  the laser's own `visibility_changed` is covered by
  `laser/test_laser_pool_and_lifecycle`.
  The same guard covers user code the plugin runs OUTSIDE a signal where the
  caller must outlive it (`guarded_user_call2d`: the aimed target's
  `get_velocity`, a hit target's `_get` read inside the physics flush).
- User code outside signals and callbacks is still user code: `Object::get`
  runs a script `_get` or property getter (the bounce reads the hit target's
  `collision_layer` / velocity), `call("get_velocity")` runs a script method
  (aimed prediction, read ONCE per collect), `PackedScene::instantiate()`
  runs `_init` (attachments), `set_visible` runs `visibility_changed`
  handlers. Every such site re-checks by id afterwards: the volley
  (`survived_user_code`), the target (looked up again), the bullet's life
  (`volley_generation` + bullet epoch: a clear inside may have pooled the
  volley), and a raw factory pointer (re-resolved). Pinned by
  `integration/test_target_script_free_matrix` and the hostile scripts in
  the chaos fuzz.
- A handler may also stop, replace or restart what emitted (movement
  playback, pattern lists): the emitting code re-checks an epoch/serial
  (`movement.epoch`, `cadence.pattern_list_serial`) after the emit and leaves the
  rest to the handler.
- Pinned by `volley/test_volley_hit_contract`, `test_volley_lifetime_contract`,
  `test_volley_signal_timing`, `test_volley_bounce_signals`,
  `test_volley_homing_mixed_deques`, `spawner/test_spawner_orphan_policy`.

### 12.5 Collision pipeline

Area callbacks (ADDED) → object-level dedup window (O(1) hash;
`collision_dedup_by_object = false` for shape-level) → records with
queue-time epochs/velocity/pose → per-tick drain → counting → signals →
bounce. Paused factory: ADDED events are PARKED per volley (no cap:
`PausedOverlaps2D` dedupes through a hash index; the old 4096 cap lost
hits of big volleys resting on a target), cancelled by REMOVED, and
replayed once on resume.
