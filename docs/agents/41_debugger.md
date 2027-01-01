# 41. The bullet debugger (`BulletFactory2D.is_debugger_enabled`, `src/debugger/`)

Shows what the physics sees and what happened to every bullet. It only looks:
no hit, random number, signal or volley changes while it is on
(`factory/test_factory_debugger` `test_it_changes_nothing`), and nothing of it
runs while it is off (`debugger_hears_bullets`, one bool where bullets leave).

| Piece | Where | Notes |
|---|---|---|
| Settings | `debugger/debugger_settings2d.hpp`, `debugger_properties2d.inc` | the factory's Debugger group (a property table, §36); every change hands the debugger all of them (`apply`) |
| Node | `debugger/bullet_volley_debugger2d.*` | knows volleys by id only; one MultiMesh of hitboxes per volley, three canvas items over them (lines, marks, card). A canvas item, never a node, per drawing; `PROCESS_MODE_ALWAYS`, so a paused game can be looked at. It moves along when the factory changes its canvas |
| Hitboxes | `debugger/hitbox_outline2d.*`, `BulletVolley2D::get_hitbox_poses` | the poses last written to the physics server (`all_cached_shape_transforms`), flying ones and those that are out in two colors. `debugger_draw_inactive` (on by default) also shows the pool: a contract, the user wants it. A volley that rests is drawn once (`settled`). A see-through color drowns in white over a glowing (HDR) bullet: the mesh has a rim of two more layers on top, a laser's box is drawn twice |
| Marks | `debugger/bullet_marks2d.*` | the hitbox at the moment of a hit, bounce, clash, laser hit or leaving; aged in bullet time (a pause or `time_scale` 0 keeps them). Same words close together share one label |
| Card | `debugger/bullet_inspector2d.*`, `BulletVolley2D::debug_describe_bullet` | the bullet at the mouse, or the one a script follows; its way with a cross per tick; two seconds longer than its bullet |
| Writing | `debugger/debug_pen2d.*`, `debugger/node_words2d.hpp` | text in window pixels whatever the camera does; a node is called "Goblin/Hurtbox": its scene, then its part |
| What happened | `factory/bullet_factory2d_debugger.cpp` | `debugger_mark(...)` for a touch, `debug_bullet_leaves(...)` at every disable (its cause is the event log's: a new cause needs a row in `WORDS`) |

- Hint for a missing `warm_up` (debug builds only, `#ifdef DEBUG_ENABLED`): every
  place that starts drawing with a material calls
  `BulletFactory2D::debugger_first_draw(material, how, named)`; a new one must, too.
  `DrawWarmUp2D::has_prepared` says what was made ready. The node times the whole
  frame, from its own step to the next one. Left out: Godot's own shaders, statuses
  on characters, and effects whose resources were gone before the debugger opened
  (they count as new).
- A new place where bullets touch something calls `mark_touch` / `clash_mark`
  after the count and before the signal (a handler may free everything).
- With physics interpolation the sprites glide up to one tick behind the
  hitboxes. That is right: do not "fix" the hitboxes.
- `debug_get_debugger_meshes()` and `debug_get_debugger_layers()` read back what
  is drawn (headless Godot draws nothing).
- In a real window `Input.parse_input_event` does not move the mouse Godot
  reads: scripts use `root.warp_mouse(at)` (headless: `mouse_to(pos)`); pictures of
  the showcase need `img.linear_to_srgb()` (HDR 2D).
- A Godot class used for the first time needs a row in
  `build_profiles/build_profile.json`, with the classes of its methods' arguments
  (`Font.draw_string` was missing until `TextServer` was there).

Tests: `factory/test_factory_debugger`, `laser/test_laser_debugger`, the
`debugger` feature of FeatureMix, the chaos fuzz (switched, reconfigured and
freed in the middle of battles). Cost while on: `debugger_10k_flight`.
