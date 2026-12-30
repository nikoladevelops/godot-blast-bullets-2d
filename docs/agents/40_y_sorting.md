# 40. Y-Sorting (`BulletFactory2D.y_sort_bullets`, `src/ysort/`)

Godot sorts CHILDREN of a node with Y Sort Enabled by the y of their origin. A
volley is one canvas item, so while the switch is on everything the factory
draws is drawn a second way: as rows, canvas items below the sorted node.

| Piece | Where | Notes |
|---|---|---|
| Rows | `ysort/y_sort_stage2d.*` | `YSortStage2D`: `begin`, `add` (quads out of a MultiMesh buffer) / `add_mesh` (triangles) / `seat` (a node of its own), `show`. One row = one look x one height of `y_sort_step` = one item. `YSortLook2D` is everything Godot would draw differently (mesh, texture, material, z, light mask, `YSortKind2D`...): bullets that agree in it share rows, whoever fired them |
| Seats | `YSortSeat2D` | an attachment is a node: its canvas item is hung below an item in the row, the node notices nothing. Not while it `stands_elsewhere` (top level, below another CanvasItem) |
| Lines | `ysort/y_sort_cuts2d.hpp` | `YSortCuts2D`: where a line crosses row edges. `LaserMesh2D::join` puts a section into a FINISHED strip there, so a cut beam is the same picture (cutting before mitering folded bends over themselves) |
| Bullets | `bullet_volley/bullet_volley2d_ysort.cpp` | own item hidden (`y_sort_hide_item2d`), nothing uploaded; hands over its batch buffer, trails, attachments |
| Lasers | `laser_volley2d_render.cpp` | the same mesh builders with `cuts`; the warning line is a strip of the plugin too (`build_warning_mesh`) |
| When | `factory/bullet_factory2d_ysort.cpp` | `touch_y_sort()` wherever something to see changes; drawn ONCE per frame from `RenderingServer.frame_pre_draw`, connected only while sorting; again when the sorted node moved. Headless Godot draws no frames: the `debug_get_y_sort_*` readouts draw |

Rules and facts:
- A row stands at its LOWER edge: a bullet is never under something at its own
  height (at the middle an enemy hid half of the bullets on top of it).
- Inside a row: kinds in the order of `YSortKind2D`, then looks by age, then
  newer volleys and lasers on top (`y_sort_age`, a number per life: a pooled
  volley that is fired again is new).
- A bullet's row is where it is DRAWN: interpolated, and for a dressed one its
  shader's step back (`YSortSource2D::back`).
- Rows own what they draw with (Refs): Godot prints an error for a material
  freed before the next drawing. The last Ref may be a script's farewell, so it
  goes in a deferred, guarded call (`say_y_sort_farewells`).
- A MultiMesh that had data never gets a null mesh (Godot's RD renderer
  complains; headless does not show it).
- Tests look at the END of a frame: under interpolation bullets glide in
  `_process`, and `await idle()` resumes before it
  (`await get_tree().create_timer(0.0).timeout` after it).
- `v.multimesh.buffer` is old while sorting (nobody draws it).
- A new thing the factory draws needs: a kind, its `y_sort_offset`, `add` or
  `add_mesh`, `touch_y_sort`, a place in `tools/showcase/y_sort_pixels.gd`.

Look at it in a window: `tools/showcase/y_sort_pixels.gd` compares the painted
pixels with the order Godot must paint (`tests/common/y_sort_probe.gd`) and the
sorted picture with the plain one, per renderer, with and without HDR and pixel
snapping. It found what no headless test can see (looks that rolled new dice in
every row, a warning line without its soft edge).

Cost: off 0 (instruction counts unchanged), `y_sort_10k_flight` +0.28 ms a
frame, `y_sort_volleys_800` (850 volleys, 40 lasers, effects) +1.3 ms.
Tests: `factory/test_factory_y_sort`, `test_factory_y_sort_crowd` (enemies and
bullets on top of each other; `Y_SORT_SEEDS=<n>` soaks), the `y_sort` feature of
FeatureMix, the chaos fuzz, the `y_sort` snapshot, example 22.
