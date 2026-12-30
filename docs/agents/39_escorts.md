# 39. Escorts (`BulletEscort2D`, `src/escort/`)

Bullets that have a place around another BULLET (its leader): circling, hunting,
coming back. A formation (§35) is the same idea around a node.

| Piece | Where | Notes |
|---|---|---|
| Settings | `escort/bullet_escort2d.*`, `escort_settings2d.hpp`, `escort_properties2d.inc` | a Resource, read live by every volley that flies by it; one row per property |
| Plain data | `escort/escort_ride2d.*` | `EscortRide2D` of a volley (null = no escorts, all a plain volley ever tests): one `EscortSeat2D` per bullet (leader + its epoch, place, phase), the tick's shared numbers, `escort_place2d` (spin, flat and tilted rings, breathing) |
| Flight | `BulletVolley2D::step_escort` (tick) | like a formation's `step_held`: `goal - origin`, exactly, so nothing adds up; `approach_goal` on the way; on its own (dive, launch, leader gone) it is an ordinary bullet again |
| Order | `BulletFactory2D::put_escorts_after_leaders` | leaders tick first (sorted by depth, only while an escort exists): an escort stands on the place of THIS tick |
| Joining, API | `bullet_volley/bullet_volley2d_escort.cpp` | `escort_bullets(leaders, escort, leader_bullets, places)`, `leave_escort`, `bullet_break_off`, `bullet_return_to_leader`, readouts; `escort_attach` is THE choke point (`escort_note_armed`), `release_life` drops the ride |
| Whom they hunt | the factory's graze target list of `hunt_group` | THE target filter, shared with every volley hunting the same group; each escort looks every `hunt_search_sec`, spread over it |
| Signals | factory + `BulletSpawner2D` | `escort_broke_away`, `escort_returned`, `escort_leader_lost`: queued in the tick, live right after the move, routed like hits |
| Spawner | `bullet_spawner/bullet_spawner2d_escort.cpp` | `escorts_enabled`, `escorts`, `escorts_spawner_path`: after a shot (`on_shot_fired`, the LAST step of `shoot_once`) the second spawner fires its pattern around every bullet: generated around a bullet flying right, turned as a whole, one volley for all leaders (more past the bullet limit). `shoot_escorts(leaders, escort)` does it by hand |

- A leader is known by (volley id, its life, bullet, bullet epoch), never by a
  pointer kept over a tick. Its death is final: a woken leader is a new one.
- `fires_back_here` walks emitter AND escort links: a circle is refused.
- A teleported leader adds to `led_jumps`: its escorts jump by the same amount,
  without a way (nothing on it is hit, trails start over).
- Riding escorts ignore the despawn bounds (they leave with their leader).
- n escorts per bullet of a shot of m are n * m bullets, each with escorts of its own again: chains
  multiply. The chaos fuzz bounds itself, a game's own numbers are its choice.

Tests: `test_project/tests/escort/`, the `escort` feature of FeatureMix, the
chaos fuzz, the `escort` snapshot, `escorts_2k_hunt` (2000 escorts of 400
bullets hunting 24 targets: 0.29 ms tick, `formation_2k_orbit` 0.20).
