# 36. Zones (`BulletZone2D`, `src/zone/`) and property tables

Areas that answer the bullets they touch. Plain math in the factory, no
physics; nothing armed = one empty loop per sweep.

| Piece | Where | Notes |
|---|---|---|
| Geometry | `zone/zone_shape2d.*` | `ZoneShape2D`: circle, ring (a hole is a side of its own), an arc of either or a rectangle in the zone's frame, double precision: `side_of`, `first_touch` (a disc's way against the shape, exact), `way_out` |
| Plain data | `zone/zone_look2d.*` | `ZoneLook2D` (now, before and the path between: a turning rectangle in 0.02 rad steps), `ZoneMarks2D` (per volley: who is in the zone and from which side), `ZoneTouch2D`, `ZoneCatch2D`, `ZoneField2D` |
| Bullets | `bullet_volley/bullet_volley2d_zone.cpp` | `zone_note_origins` before the move (`zone_note_jump` after a teleport), `zone_look` after it, `zone_mirror` (the bounce's own `commit_reflection`), `zone_turn` (`turn_bullet`: the whole flight, fall and drift included), `zone_place`; `step_zone_field` in the tick |
| Pass | `factory/bullet_factory2d_zone.cpp` | `prepare_zones` (fields, origins) before the volleys, `run_zone_pass` once volleys and lasers moved, before clashes, splits and emitter shots; `answer_zone`: marks, signals, then the answer, `used_up` last. Volleys and zones are read again by id after user code; `note_refused` latches a setup error until a setting changes |
| Node | `zone/bullet_zone2d.*`, `zone_properties2d.inc` | one `Sight` per factory (where it was, whom it knows); free inside user code acts like `queue_free()` (§12.3); the preview is a canvas item |

- The "deeper than one step can explain" test (a bullet let in before the
  zone became a shield) counts the zone's shift, growth AND turn: without the
  turn a long shield that spins let slow bullets in.
- Arcs (`arc_degrees` < 360; `ZoneShape2D::arc_*`): a bullet can get around
  their ends, so its side is taken anew from where it stood a step ago
  (`met_side`), and a way out must prove that it leads out of the WHOLE arc
  (`offer`): out of one end of the gap may be into the other. Between two ends
  that close in, a bullet moves farther than the zone did (`WayOut::leverage`).
  A bullet without a size (`count_bullet_size` off) stands ON the edge it was
  put on, give or take float32: its side comes from the edge (`Nearest`), never
  from the difference of two equal places. A way out deeper than the zone moved
  is tried on the other open side before the bullet counts as let in.
- Reflections come after the volley's buffer went out: a turned bullet goes out
  with one more upload at the end of the sweep.
- `reset_physics_interpolation()` reaches a node only while the project's
  physics interpolation is on: `reset_sweep()` always works.
- Lasers: `LaserVolley2D::touches_zone` tests the beams along the zone's
  stops; a laser that fades already is left alone.

Cost (`zones_10k_flight`: 6 moving zones, ~3700 of 10000 bullets inside one):
~0.38 ms on top of a 0.28 ms tick. A volley whose bounds are out of a zone's
reach is skipped whole, then every bullet by one distance, only then exactly.
A volley no zone may take (`can_hit_mask`) is not even measured
(`any_zone_may_take`; `debug_get_zone_stats().bullets`), a far one costs ~28
instructions per bullet (`zone_measure`: bounds only, four numbers at a time).

Tests: `test_project/tests/zone/` (`ZONE_SEEDS`, `SHIELD_SEEDS` soak), the
`zone` feature of FeatureMix, the chaos fuzz, `zones_10k_flight`.

**Property tables** (`core/property_table2d.hpp` + `property_table_*2d.inc`):
a plugin node lists its inspector properties in ONE `.inc` file
(`ROW_BOOL`, `ROW_REAL`, `ROW_INT`, `ROW_ENUM`, `ROW_OWN` for a hand-written
setter, `ROW_GROUP`: name, hint, check, refusal text) that expands into
declarations, checked setters ("<Class>: <prop> ..., keeping the old value.",
same value = no-op) and binds; `core/node_preview2d.hpp` holds the preview
switches such a node shares. Formations and zones use them; a new node does too.
