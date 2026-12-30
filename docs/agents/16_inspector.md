# 16. Inspector groups and serialization locks

- Each spawner lays out its own inspector (locked by
  `spawner/test_spawner_inspector_layout.gd`): PatternSpawner2D binds the
  shared accessors but registers NO property; every concrete class calls
  `bind_spawner_group(cls, group, skip, sound_entry_class)` per shared group
  (`spawner_property_binder2d.hpp`) in its own order. BulletSpawner2D: Setup,
  Bullets, Patterns, Shape Burst, Shooting, Time, Spin, Randomization, Bullet Colors,
  Homing, Orbiting, Formation, Flocking, Splitting, Emitter Bullets, Escorts, Clash, Graze, Sound,
  Preview, Movement, Performance. LaserSpawner2D: Setup, Lasers, Patterns,
  Shooting, Time, Spin, Randomization, Laser Targeting, Clash, Graze, Sound,
  Preview, Movement, Performance (it leaves out the collision ring and the
  bullet scale knobs). A shared property carries the same group, type and
  hint on both (sound_effects excepted: each names its own sound class). Docs
  describe members on the concrete classes (`[member BulletSpawner2D.x]`,
  never `PatternSpawner2D.x`). Spawn data (`BulletVolleyData2D`): Bullets, Appearance,
  Movement Speed, Bullet Rotation, Wobble, Gravity, Bounce and Ricochet,
  Movement Pattern Paths, Homing, Collision, Attachments, Sprite Effects,
  Rendering and Material. No duplicate titles, no ungrouped property
  (`volley/test_volley_data_inspector.gd`).
- Patterns: `pattern_source` + `helper_bullets_amount`, then a
  `Transform` subgroup, one `ADD_SUBGROUP("Ring", "helper_ring_")` per shape
  (prefix stripped in the inspector), `Outline Layers` last. The inspector
  EJECTS a property whose name lacks the subgroup prefix
  (`test_every_prefixed_subgroup_member_carries_the_prefix`). Mind
  overlapping prefixes (`helper_star_polygon_` vs `helper_star_`).
- ADD_PROPERTY BEFORE its bind_method is SILENTLY dropped by ClassDB (the
  runner flags the `class_db.cpp` error). Moving a property = moving its
  bind + ADD_PROPERTY paragraph (pattern knobs: move the table row).
- A setter whose field `_validate_property` reads MUST call
  `notify_property_list_changed()`.
- Gating: helper_* per pattern mode; homing/orbiting/movement/preview knobs
  hide while their switch is off; spin speed only in Continuous;
  amplitude/frequency only in Oscillate; burst_*/telegraph_sec only when on.
- Enum ids are serialized: renumbering silently repoints saved scenes.
  `pattern_source` ids and pool-key shape ids (`Circle:3,Rectangle:4,Capsule:5`)
  are locked. Saved property ORDER follows the bind order (an inspector
  reorg reorders `.tscn` lines: harmless, expected in diffs).
