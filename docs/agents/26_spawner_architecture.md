# 26. Spawner architecture (PatternSpawner2D, BulletSpawner2D, LaserSpawner2D)

`PatternSpawner2D` (abstract, `bullet_spawner/pattern_spawner2d*`) owns WHERE
and WHEN to fire: pattern sources and preview, the Transform subgroup,
cadence (auto fire, budgets, bursts, telegraph, pattern lists,
`shoot_once_with`, `shoot_from`), spin, Path2D movement and `teleport`, time
scale, `process_callback`, placement randomization, countdowns, and the Graze
and Sound target settings. A derived spawner decides WHAT a shot fires through
the hooks (`shot_preflight`, `shot_prepare`, `fire_shot`, `needs_process_owned`
/ `process_owned`, `on_predelete_owned`, `on_teleported_owned` (every teleport:
riding lasers snap, carry shifts the rest), `append_*_warnings`, `payload_key`,
`preview_beam_length`, ...). `fire_shot` counts the shot (`volleys_fired`) and
emits the class's own fired signal; the skeleton then plays On Shot and
handles budgets and caps.

The base is assembled from parts (plain C++ members, each with its settings,
runtime state and pure logic; the host keeps the node, the tree and every
emit, and re-checks the parts' serials after user code):

| Part | Member | Holds |
|---|---|---|
| `ShotCadence2D` (`shot_cadence2d.*`) | `cadence` | WHEN: auto fire, interval ranges + reload jitter (its own RNG), budgets, `max_shots_per_frame`, bursts, telegraph, the pattern-list sequencer, `volleys_fired` (`count_shot()`, `next_shot_number()`) and the serials |
| `SpawnerSpin2D` (`spawner_spin2d.hpp`) | `spin` | the Spin group, the angle and the oscillation clock (`advance`, `reset`, `start_at_phase`) |
| `SpawnerMovement2D` (`spawner_movement2d.hpp`) | `movement` | the Movement group, the playback state, `epoch`, leg timing and easing |
| `SpawnerPreview2D` (`spawner_preview2d.hpp`) | `preview` | the preview look, the watched sources, the preview nodes (ids next to pointers) and the rebuild bookkeeping |
| `ShotRandomizer2D` (`patterns/shot_randomizer2d.hpp`) | `placement` | the placement rolls (also `BulletPatterns2D.randomize_transforms`) |
| `TargetSource2D` (`targets/target_source2d.*`) | graze / sound sources | WHO a feature finds, one detector shared with the volleys |

Bound accessors stay on the spawner (their error texts name `get_class()`)
and forward to the part; a part's enums carry the serialized ids, pinned by
a `static_assert` against the bound enum. A derived spawner fires through the
part's API (`cadence.count_shot()`), never its counters.

- Base errors name `get_class()` (BulletSpawner2D texts stay byte-identical).
- Register a derived class AFTER `PatternSpawner2D` in `register_types.cpp`
  (an extension class with a not-yet-registered parent makes every class
  after it fail to bind).
- `emit_on2d(Object*)` casts to `PatternSpawner2D` (the emit guard lives on
  the base), so every spawner type emits through its guard.
- Weapon presets (`weapon_presets2d.*`): a weapon is a function that makes a
  Dictionary of ordinary properties, resources new each time; `arm_with_weapon`
  takes out what is the user's (`keep_own_wiring`: masks, targets, custom data,
  draw order) and hands the rest to the setters. Its colors go over the finished
  Dictionary (`paint_bullets`, `paint_laser`): a weapon with a new kind of picture
  adds it there. A new weapon = the next enum id + a row at the END of its table;
  `spawner/test_spawner_weapons` walks all of them. The menu property is
  editor-only, like the presets of the resources.
- A shot that burns until it is put out (`LaserSpawner2D.keep_burning`): the base
  asks `fires_burning_shots()` / `has_burning_shot()`; while one burns no shot is
  due and no burst begins. The spawner puts it out in every way it can stop
  shooting (off, turret, new data, `on_exit_tree_owned`, `on_disabled_owned`,
  `on_predelete_owned`): a laser without an end must never be left alone.
- A virtual declared in the base and never defined links fine and crashes
  at extension LOAD: after every build `nm -D -u -C <library> | grep -i
  blastbullets2d::` must print nothing.
