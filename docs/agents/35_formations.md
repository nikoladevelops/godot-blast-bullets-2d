# 35. Formations (`BulletFormation2D`, `src/formation/`)

Slots around a node that bullets fly into, ride in, leave (`launch`) and come
back to. Orbiting (§11, homing) is steering; a formation gives every bullet a
place of its own.

| Piece | Where | Notes |
|---|---|---|
| Settings and layouts | `formation/formation_layout2d.*` | `FormationSettings2D` (every knob, defaults), pure math from settings to spots (Ring / Line / Wings / Grid / Trail / Custom: ids serialized), `FormationTrail2D` (the path the center flew, by distance). Runtime, preview and `get_slot_transform` share it |
| Who sits where | `formation/formation_state2d.*` | `FormationState2D`, a `std::shared_ptr` of the node and of every volley with members: the slot table, joins (`SlotFinder`: first free / nearest in O(log n) amortized), launches (order, aim, one by one, automatic), recall, places per frame (`before` / `now`), due events. Holds raw volley pointers ONLY between `begin_sync` and the end of the same call: the table is rebuilt from the bullets' own seats (`FormationSeat2D` per bullet) by `BulletFactory2D::formation_sync` before every use, so nothing goes stale |
| Bullets | `bullet_volley/bullet_volley2d_formation.cpp`, `step_held` / `step_launched` in the tick | `formation_hold_bullet` (fly in / return), `formation_launch_bullet`, `formation_release_bullet` keep `formation_members` exact; `release_life` drops the seats, a wake re-checks the slot at once, a killed or frozen bullet simply is not reported (its slot is free) |
| Pass | `factory/bullet_factory2d_formation.cpp` | `run_formation_pass` after the flock pass: pose of the node, slots advance by the slowest time factor among the volleys with held bullets, waiting bullets get slots, launches; `dispatch_formation_events` after the volleys moved (user code: ids and epochs re-checked) |
| Node | `formation/bullet_formation2d.*`, `formation_properties2d.inc` | ONE row per inspector property (declaration, validated setter, bind). Free inside user code acts like `queue_free()` (§12.3); freed, its bullets fly on. The preview is a canvas item |
| Spawner | `bullet_spawner/bullet_spawner2d_formation.cpp` | `formation_path`, `formation_fill_only` (a shot is cut to the free slots, `volley_skipped("formation_full")`), armed before `pre_shoot` |

A held bullet: `delta = min(travel_speed dt, way) + slot shift x swing`, then
exactly the slot. No absolute drift adds up, a moved slot (settings, close
ranks) is one more way to fly. New knob = a field in `FormationSettings2D` + a
row in the `.inc` + docs; new layout = the next enum id + a case in
`formation_layout2d`. Tests: `test_project/tests/formation/`
(`FORMATION_SEEDS=<n>` and `TWIN_SEEDS=<n>` soak), the `formation` feature of
FeatureMix, the chaos fuzz. Cost (`formation_2k_orbit`): ~0.1 us per held
bullet and tick; nothing for volleys without members (one hoisted pointer).
