# 33. Clashes, hit-stop and spawner settings

### 33.1 Clashes (`BulletClash2D`)

Bullets touching bullets (other volleys, other spawners, with
`with_same_volley` their own volley) and laser beams. One resource is ONE
side, like a physics body: `clash_layer` = what it is, `clash_mask` = what
it reacts to, `response` = what happens to IT (Bounce 0 / Destroy 1 /
Report 2, serialized). Lasers are clash bodies only (beams never react; only
while the beam can hit, never charging or fading).

| Piece | Where | Notes |
|---|---|---|
| Resource | `data/bullet_clash2d.*` | layer, mask, response, `durability` (separate clashes before Destroy), `bounce_strength`, `radius_scale`, `with_same_volley` (off), `with_same_spawner` (on); every accepted change emits `changed` |
| Shared config | `factory/clash_config2d.hpp` | `ClashConfig2D {clash, enabled}`: a spawner's `std::shared_ptr` shared with what it fired (edits and the switch reach flying bullets) |
| Volley | `bullet_volley/bullet_volley2d_clash.cpp` | `clash_set_config` is THE choke point (keeps `clash_armed_volleys` exact; `release_life` and teardown disarm); `clash_join/leave/get_clash/is_clashing/bullet_get_clash_count`; `clash_bounce` (reflects through `commit_reflection`, the bounce's own commit; already separating = push only; On Bounce triggers), `clash_hit` (durability, death cause `"clash"` in the event log, On Hit / On Destroy / On Any Hit triggers, a split on the kill) |
| Laser | `laser/laser_volley2d.cpp` | `clash_join/leave/get_clash/is_clashing`; `clash_beam` hands out the hitting beams' polylines |
| Limit | `BulletFactory2D.clash_max_contacts` | `ClashSolver2D::is_full`: the search between bullets ends there (`debug_get_clash_stats().full`); beams still look at every bullet |
| Solver | `factory/clash_solver2d.*` | plain math, no engine call: who met whom during the tick. A bullet is a circle that flew from its place at the sweep start (`BulletWay2D clash_way`, noted while armed; a teleport moves the start) to where it is. Paths are cut into pieces (2 x the largest radius, at least 16 px, longer when there would be more than ~4 per bullet; past 128 pieces: against everyone) and hashed into cells; a pair counts only in the two pieces it is in at its first touch, so it is found once. Overlapping at the end = touching then (t = 1, the pose test this pass always had); met and parted, or past each other already when a fresh overlap is seen (a bounce would push it out the far side) = at the first touch. On each other at the start and parted: a clash (point-blank), except within one volley or one spawner. `settle` sorts by time and drops what never came about (one of the two was destroyed or had bounced before). Two groups (volleys) are tested only when one side can react to the other. Beams: one segment at a time with the part of the tick it stands for (`Beam::each_line_in_time`) |
| Pass | `factory/bullet_factory2d_clash.cpp` | after `tick_lasers`, before `flush_splits`; nothing armed = return at once; armed volleys that nobody could clash with (`ClashCensus2D`: no layer on their mask, no mask on their layer) are not gathered (10000 armed bullets without a partner cost 0.44 ms a tick before). `clash_gather` (volleys), `clash_meet` (lasers), then bounces and used-up bullets at the place they clashed, then the signals and Destroy in the order of time (user code: every entry re-checked by id; a handler that takes a bullet out spares what it would have met later). Destroy, Report and the signal fire on a FRESH contact; Bounce pushes while a pair overlaps (deepest contact per bullet) |
| Signal | factory + `BulletSpawner2D` | `bullet_clashed(volley, bullet_index, other, other_index, position)`, live before the response kills; routed like hits (spawner first, factory when the spawner has nothing connected); handlers may free anything (each entry re-checked by id) |
| Spawner | `bullet_spawner/pattern_spawner2d_clash.cpp` | Clash group (`clash_enabled`, `clash`) on both spawners, before Graze; `LIVE_CLASH` (64) in `apply_to_live_volleys` / `apply_to_live_lasers` |

Pinned by `clash/test_clash_fast.gd` (everything between two ticks; two fuzzes against pair-by-pair math, `CLASH_SEEDS`, `CLASH_FROM`) and `clash/test_clash.gd` (bounce, destroy, durability, long overlap
once, layer/mask asymmetry, same volley/spawner switches, lasers cut and
deflect, splits, routing, fall-through, pool neutrality, books). Cost
(`clash_5k_bounce`: 5k bullets, ~450 contacts): ~0.8 ms pass, tick p50
~1.0 ms; `clash_laser_cut_2k` (16 sweeping beams): ~0.1 ms pass. The first
version binary-searched every neighbour cell per bullet: 2.0 ms; one
cell map + forward neighbours halved it.

### 33.2 Hit-stop (`BulletFactory2D.hit_stop`)

`hit_stop(duration_sec, time_scale = 0)`: `time_scale` drops for
`duration_sec` of REAL time (counted at the sweep start from the raw delta),
then the scale it had comes back. Overlaps keep the longer duration and the
smaller scale; a script write of `time_scale` takes over (the hit-stop
ends); `cancel_hit_stop` restores at once. Spawners on the factory slow too.
Frozen ticks steer nothing: wobble, additive direction curves (offset per
1/60 s of bullet time, `MoveTick2D::curve_add_scale`) and the bounce sprite
pursuit hold at delta 0 (`volley/test_volley_clock_audit.gd`,
`factory/test_factory_hit_stop.gd`).

### 33.3 Spawner settings (`apply_settings` / `restore_settings`)

`PatternSpawner2D.apply_settings(dict, restore_first = false)` sets plugin
properties by name through their setters (ClassDB list of the class and its
plugin bases: never a script property), refusing unknown names (with a
did-you-mean) and wrong types one by one (int -> float, String <->
StringName/NodePath, null and the hinted class for objects). The first
change of a name records its old value (containers copied);
`restore_settings` writes them back and forgets them. The pattern preview
rebuilds once per call. Pinned by `spawner/test_spawner_apply_settings.gd`;
the gallery (`13_pattern_gallery`) and the boss (`06_boss_phases`) use it.
