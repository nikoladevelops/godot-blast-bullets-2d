# 34. Collision culling (`BulletFactory2D.collision_culling_*`)

Bullets with nothing on their mask nearby are ASLEEP: their shape is disabled,
so Godot's broadphase never sorts it. On by default since 2026-12-29 (it was an
opt-in while the twin soaks ran), from 1000 live bullets on. It never changes a hit.

| Piece | Where | Notes |
|---|---|---|
| Maps | `factory/collision_cull2d.*` | `begin_sweep` (before anything moves, no user code) measures one map per collision mask (8 at most, the last one shared): cells of 128 px over where the bullets were, marked when something on the mask is within the margin + the largest bullet |
| Painting | `paint` / `paint_piece`, `factory/shape_footprint2d.*` | the normal way (0.15 ms where asking took 0.8): two `intersect_shape` over the area of all maps (bodies, areas; awake bullet areas excluded) list the shapes on any mask, `ShapeFootprint2D` reads each one's `shape_get_data` and marks the cells it is near. A `collide_shape` on every layer counts what stands there: contacts + awake bullets must stay under the 2048 shapes Godot looks at per query, else (or past 512 shapes / 8192 corners) the maps are ASKED and painting rests 120 sweeps, twice as long each time. An area with more than 1024 awake bullets is cut into up to 8 pieces |
| Asking | `ask` / `something_in` | the fallback: box queries, coarse boxes first, quarters where something is; at most 512, the rest counts as marked. Boxes over 320 px that found nothing also count what stands there on every layer. Goes through `BulletCrowd2D` |
| Proof | `debug_set_collision_culling_verify` | on for every test (BlastTest): asks Godot again about every clear cell, an answer is an internal error |
| Per bullet | `place_culled_shape` (tick), `put_shape_to_sleep` / `wake_shape` | one table lookup on the hitbox center; a sleeping bullet writes nothing to the server, a waking one writes its pose and enables |
| New bullets | `cull_newborn_shapes` (end of `set_up_bullet_instances`, before the area joins) | asleep until their first tick when a sweep still comes before the next step (`judges_before_step`); spawned after the sweep of a physics frame they are judged at once, by the sweep's map or one measured for them |
| Wakes | `place_culled_shape` (only a sweep wakes by map), `note_shape_placed` / `note_placed` | a sleeping bullet that is teleported, scaled, re-masked or stopped by `continuous_collision` sleeps on: the next map covers its new place, its sweep wakes it, and `look_after_step` reports what it touches until then. (Woken on the spot, its shape joined the space at any moment, also while Godot held hits back over a pause: one such bullet lost another one's hit, seed 11588.) Being looked for (`shapes_are_sought`), `enable_bullet`, the switch, leaving the tree and a physics step no sweep came before wake at once. A tree pause wakes nobody (see Pauses) |
| Look and deliver | `look_after_step`, `deliver_late`, `is_known` | the first process or physics frame after a step, before anything moved: measures the next sweep's maps and lists what sleeping bullets touched in that step (a target that jumped, appeared, was enabled). They are reported at the start of the next physics frame, right after Godot reported its own, and the pair Godot finds a step later (the bullet is awake now) is swallowed once. A contact that only the bullet's sleep ended (`parted`: Godot's REMOVED arrives right before) or that was reported a step ago (`known`) is no new hit. A moving body counts where the step tested it: its place minus what it moved since (`step_motion`) |
| Pauses | `note_physics_frame`, `is_holding`, `turning_body` | a paused tree switches Godot's 2D physics off and holds back what the last step found. A shape that joins or leaves the space then makes Godot drop the held hit of any pair that has parted, so nothing sleeps or wakes until the reports are out. A game may keep physics on (`PhysicsServer2D.set_active`): Godot does not tell, so a body without a shape, there only while paused, shows whether steps run (the first paused frame counts as resting: a target that jumped in the step before it is reported a frame later) |
| Never culled | `shapes_are_sought()` | monitorable volleys on a layer: other areas look for them with masks we do not know. Bullets reaching over 128 px |
| Pay-off | `pays()` | counted (bullets asleep against queries and switches), never timed: the same game culls the same way on every machine. 16 sweeps judged, then 240 at rest if it lost |

Contract: the same hits and bounces, in the same order and the same physics
frames (at any physics rate, several steps in one drawn frame included), as
a plain factory (`integration/test_collision_culling.gd`, a seeded twin
comparison; `CULL_SEEDS=<n>` soaks from seed `CULL_FROM`, `CULL_ONLY=<a,b>`
reruns seeds). Where the two differ, plain Godot lost or delayed a hit (§31.2:
held hits, a layer changed under an overlap, static bodies moved into a resting
area) or reported a phantom one (a body that comes back into the tree elsewhere); the test leaves those cases out.

Shape facts the painter relies on (4.5 to 4.8 alike): a capsule's `get_data` is
(height, radius) while its `set_data` reads (radius, height); a segment's Rect2
is (a, b); Godot tests a SKEWED rectangle or capsule along the wrong axes and
reports hits out to its bounding box, so those are painted as boxes; a
separation ray inside a query's box is never reported (only one that enters
it): a ray farther than the margin from its body's other shapes is not seen.
`BLAST_COLLISION_CULLING=1` culls every bullet of a test run, however few, `=0`
none (benchmarks: `=0` is plain Godot): run the FULL suite with 1 after touching
any of this.

A new place that writes a bullet's shape (`area_set_shape_transform`,
`area_set_shape_disabled`) goes through `sync_shape_transform_from_instance` /
`note_shape_placed` or `write_shape_disabled`; `debug_check_invariants` compares
the books after every test.

**Why the simulation is not on the GPU** (asked and measured): bullet math is a
fifth of the frame. Hits, graze, homing targets, signals and every script
readout need the positions on the CPU in the same tick, so a compute pass would
wait for a readback, and compute shaders do not exist in the Compatibility
renderer (web, old phones). The GPU already does what it is best at: one
instanced draw per volley. SIMD was measured in flocking (§15.3) and lost.
