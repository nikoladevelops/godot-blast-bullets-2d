# 20. Graze (`GrazeZone2D`, volley stage, spawner group)

A bullet grazes ring k of a zone when its motion during one tick (segment
start -> end, swept: fast bullets never skip a ring) comes within ring k's
effective radius (`ring_<k+1>_radius` + bullet bounding radius when
`count_bullet_size`) of a zone target. Detection is math in the tick, never
physics (no layer/mask setup, deterministic under `debug_advance_time`).

### 20.1 Pieces

WHO grazes is decided in ONE place, never in the zone: the spawner's Graze
group (`graze_target_source` + knobs) for spawner volleys, the group passed
to `graze_set_zones(zones, target_group)` for factory volleys. A zone only
says HOW (rings, regraze, bullet size, preview color). Every zone of a volley
rings the same targets.

| Piece | Where | Notes |
|---|---|---|
| Zone config | `data/graze_zone2d.*` | 1..4 rings (fixed `ring_N_radius`: inspector-safe), `regraze` (Once 0 / After Exit 1, serialized), `count_bullet_size`, `preview_color`; every accepted change emits `changed`. No targeting or runtime preview property (the spawner's `graze_preview_during_runtime` is the only runtime ring preview) |
| Target filter | `core/node_scan2d.hpp`, `core/graze_targets2d.hpp` | `target_node_usable2d` (THE filter, homing too): `target_node_present2d` (Node2D in tree, not queued, finite, same World2D: the per-tick check between scans) + never a preview layer + never inside a factory (`node_in_bullet_factory2d`: one `is_ancestor_of` per `BulletFactory2D::factories_in_tree`, no ancestor walk); `collect_graze_targets2d`: group members (+ filter group), tree order, no cap; shared by every source AND the previews. Point targets (Mouse, Global Positions): id = `GRAZE_POINT_TARGET_BIT` (bit 63, never set for a Node) + index; never looked up in ObjectDB |
| Target lists | `factory/graze_detector2d.*` | `GrazeDetector2D`: the factory owns one (a list per group, every tick) for factory volleys; each spawner owns one (`std::shared_ptr`, shared with every volley it armed) and hands out the factory's list while it is Node Group + no filter + interval 0. `GrazeTargetList2D`: growable, stable slots (`slot_of` hash, free-slot reuse, per-slot change serials), one list per (factory, group) (a `BulletTargets2D` read by the bullets of two factories never rescans at their switches; idle lists of a factory go after 600 of its sweeps, a gone factory's at the next new list), membership rescanned per `update_interval` (factory `graze_clock`), positions once per sweep, re-validated within a sweep when the factory's user-code epoch moved, x-sorted test view past 8 targets |
| Arming + dispatch | `bullet_volley/bullet_volley2d_graze.cpp` | `graze_set_zones(zones, group)` (factory volleys; empty group refused), `graze_arm_from_spawner` (C++), `graze_target_list()`, `prepare_graze_tick` (reads the list in place; copies only <= 8 targets inline or a view without its owner spawner), `dispatch_graze_events` |
| Per-bullet stage | `bullet_volley2d_tick.cpp` | `step_graze`: the swept distance to the targets once per bullet (inline loop, or a binary-searched x slab), then each active zone's outer radius; `graze_visit` (`_NO_INLINE_` slow path) per zone |
| Spawner | `bullet_spawner/pattern_spawner2d_graze.cpp` (sources), `bullet_spawner2d.cpp` (arming) | Graze group: `graze_target_source` (Node Group / Node Path / Node Name / Node Children / Mouse / Global Positions, serialized 0..5) + `graze_node_group`, `graze_global_positions` and the other knobs (homing's name matching via `core/node_scan2d.hpp`), `graze_update_interval`, `refresh_graze_targets`, `resolve_graze_targets()`, arming in `shoot_once` before `pre_shoot` (with sound, flock, split; a `pre_shoot` handler's own arming sticks), ring preview (a RenderingServer canvas item on the spawner's canvas, `refresh_graze_preview`; never a node, never saved) |

### 20.2 Contract (pinned by the `*graze*` suites)

- Signals `bullet_grazed(target, volley, bullet_index, zone, ring_index)` and
  `bullet_graze_exited(target, volley, bullet_index, zone, deepest_ring_index)`,
  same payload on spawner and factory, live after the move (tick order §11.2).
  Bubbling: owner spawner first (while alive), then the factory ALWAYS.
- Rings touched in one tick fire largest radius first (equal radii by index).
  Once: each ring once per bullet life (per zone, shared by its targets).
  After Exit: leaving the zone re-arms its rings.
- A visit = inside the outermost ring of any zone target. It belongs to one
  target (anchor slot = target of its latest new graze). Exit fires once per
  visit that grazed, naming that target. Killed/cleared/expired/frozen
  bullets never exit; a wake starts a fresh visit; a vanished anchor moves
  the visit to another target the bullet is still inside, else ends it
  silently; a zone losing every target ends its visits silently. A target
  keeps its slot while others come and go; a new list (source switch, new
  group) re-anchors every open visit the same way.
- Targets: Node Group (default; `graze_node_group`, EMPTY by default: the
  developer names it), Node Path, Node Name, Node Children, all filtered by
  `graze_filter_group` and THE target filter, NO cap, tree order (ties),
  never the spawner, never a factory or its nodes; the scans never find
  anything under the spawner, Node Group / Node Path may name its
  children. Membership rescans every `graze_update_interval`
  (0 = every tick: a joining target counts next tick); between scans
  positions stay live and a freed/queued target drops at once.
- Point sources: Mouse (the factory's `get_global_mouse_position()`, at
  runtime only: the editor draws nothing) and Global Positions (every
  entry, finite by the setter). Read every sweep (no filter group, no
  interval), signals carry a null `target`, a visit follows its point's
  index, `resolve_graze_targets()` returns the points as Vector2.
  `refresh_graze_targets()` rescans now. Spawner settings are shared with
  its volleys (edits reach bullets in flight; orphans keep them and the
  nodes the paths last resolved); `release_life` drops them.
- Inside a sweep, a target freed or queued by ANY live handler of an
  earlier volley is never tested by a later one (its Once ring is never
  spent): `BulletFactory2D::note_user_code()` bumps the user-code epoch
  right before every live emit / timer callback in the tick and the lists
  re-validate when it moved. A NEW emit or callback site in the tick MUST
  call `note_user_code()` (`test_volley_graze_handlers` pins two sites).
- Dispatch drops events whose bullet epoch moved, whose zones generation
  changed, or whose node target is freed/queued (points never die); stops when the volley is freed
  or queued; a pause lets the batch finish; an early tick return keeps the
  queue for the next tick; `release_life` clears it.
- The owner spawner never grazes its own bullets. Volleys hold zone Refs and
  read them every tick (live edits reach bullets in flight); `release_life`
  unrefs them (weakref-tested).

### 20.3 State and limits

`graze_state`: one `uint16_t` per bullet per zone slot (`uint16_t`, not
`uint8_t`: char stores alias everything and would force reloads in the
loop). Bits 0-3 rings grazed, 4 inside, 5-6 deepest ring of the visit,
7 visit fired; `graze_anchor` (`uint32_t`, same indexing) is the visit's
target slot. Targets: no cap. Structural limits: 4 zones per volley, 4
rings per zone (`BulletVolley2D::MAX_GRAZE_ZONES`,
`GrazeZone2D::MAX_RINGS`). Per-bullet cost grows with the LIVE
targets only; past `GrazeTargetList2D::slab_min_targets` (8) a bullet tests
only the x-slab around its motion (`debug_set_graze_slab_min_targets`
forces either path; `test_volley_graze_slab` proves them equal).

### 20.4 Adding a zone option

A zone option is about HOW a graze is measured (who grazes belongs to the
spawner's Graze group: §20.5). Field + validated setter (emit_changed,
"GrazeZone2D: <prop> ..., keeping the old value.") + bind in
`graze_zone2d.cpp`; read it in
`prepare_graze_tick` into `GrazeTickZone2D` (never read the Resource per
bullet); cover it in `test_volley_graze_core` (mutation-checked); the data
setter sweep picks the setter up automatically; regenerate docs (§17).

### 20.5 Adding a graze target source

Append the id to `GrazeDetector2D::Source` AND `BulletSpawner2D::GrazeTargetSource`
(serialized: never renumber) + the hint string; knobs = member + validated
setter that ends in `apply_graze_detector_config()` (+ `notify_property_list_changed()`
when it gates), a `Config` field filled in `graze_detector_config()`, gating
in `_validate_property`, an empty-setting line in `_get_configuration_warnings`;
the scan is one `case` in `GrazeDetector2D::scan` (nodes go through
`graze_add_target2d` = THE target filter, never the spawner; a point source
emits `GRAZE_POINT_TARGET_BIT | index` ids and belongs in
`GrazeDetector2D::uses_points()`); add the source to the matrices:
`test_spawner_target_filter` (node sources), `test_spawner_graze_sources`
(the per-source contract) or `test_spawner_graze_point_sources`, then docs
(§17).
