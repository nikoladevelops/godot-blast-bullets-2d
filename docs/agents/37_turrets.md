# 37. Turrets (`BulletTurret2D`, `src/turret/`)

"Find a target, turn to it, shoot while on it" for any spawner under the node.

| Piece | Where | Notes |
|---|---|---|
| Node | `turret/bullet_turret2d.*`, `turret_properties2d.inc` | `run_frame`: is the target still there and in reach (every frame), search (every `search_interval_sec`, at once when it is gone), measure its speed, turn, report. Runs in the same callback as its first gun (`steps_in_physics`), before it (a parent processes first), on its gun's time |
| Whom | `search`, `call_roll`, `in_range`, `sees` | the focus first, then `TargetSource`. A group is walked once per frame for all turrets (`roll_calls`, static, dropped with the last turret: it holds StringNames). THE target filter, never itself, its ancestors or its parts. `pick_property` is user code (`read_values`: guarded, everything re-read by id after it) |
| Math | `turret/turret_math2d.hpp` | `seconds_to_meet2d` (lead, counts the barrel's length), `turn_in_arc2d` (never through the part the arc leaves out). Angles are the node's own `rotation`, measured in its parent's frame: any turned, scaled or mirrored parent |
| Guns | `PatternSpawner2D::find_turret` / `held_by_turret` / `get_turret_target` | `ShotCadence2D::held` keeps a due shot loaded; the check costs one id lookup per due shot, nothing without a turret |
| Same target | `HOMING_SOURCE_TURRET`, `LASER_TARGET_TURRET` | no target: they fly straight, no warning; no turret above: one warning |

The speed of a target is measured per PHYSICS frame, whatever moves it, and
averaged; until it is known a leading turret is not on target (a first shot
without it would miss). Picking the same target again keeps the measurement.
Tests: `test_project/tests/turret/`. A new pick = the next enum id + a case in
`search`.
