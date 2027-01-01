# 42. Combat (`src/combat/`: hurtboxes, damage, statuses, explosions)

What happens to whoever is hit, without a script, including statuses on flying
bullets (`src/combat/volley_statuses2d.hpp`, `src/bullet_volley/bullet_volley2d_status.cpp`).

| Piece | Where | Notes |
|---|---|---|
| What a hit does | `combat/hit_payload2d.*`, `hit_payload_properties2d.inc` | `HitPayload2D`: damage, statuses, explosion + trigger bits, `damage_scale`. One set of properties for `BulletVolleyData2D` and `LaserData2D` (group Combat); a volley holds its own copy (`hits`, changed in flight, forgotten by the pool), a laser reads its data live. `deal_to` runs AFTER the hit signal's handler, `explode` stands in `fire_event` (both classes) |
| Whom | `combat/bullet_hurtbox2d.*`, `hurtbox_properties2d.inc` | `BulletHurtbox2D` (an Area2D): health, flash, touching, death, health bar (canvas items). Every way to lose health ends in `hurt`. Its circle is a shape owner without a node; CollisionShape2D children replace it. `draws_itself`, `run_character`, `on_hurt` / `on_died` / `on_revived` are there for characters built on it |
| Statuses | `combat/bullet_status2d.*`, `status_properties2d.inc`, `status_presets2d.*`, `status_surfaces2d.inc` | the resource, 18 presets; a new surface = a row in `status_surfaces2d.inc` + `bb_surface_<id>` in `status_shader2d.cpp` |
| Who has which | `combat/status_stack2d.*` | `StatusStack2D`: plain data and time, no user code: `add`, `advance` (gives back damage, bursts, ended ones), products of the scales |
| How it looks | `combat/status_paint2d.*`, `status_shader2d.*`, `status_carrier2d.*`, `painted_pictures2d.*` | one `ShaderMaterial` per carrier, up to 8 surfaces, put on the pictures below the body by `painted_pictures2d.*` (three ways, below). `slow_guns` sets `PatternSpawner2D::status_fire_rate` |
| Explosions | `combat/bullet_explosion2d.*`, `explosion_properties2d.inc`, `explosion_presets2d.*`, `look/look_presets_explosions2d.cpp` | the resource, 20 presets made of `LookBurst2D`s (`delay_sec`, `offset`, `scatter` in explosion sizes) |
| Pass | `factory/bullet_factory2d_combat.cpp`, `combat/combat_queue2d.hpp` | `set_off` throws the picture at once (no physics, no hits), everything else waits in `CombatQueue2D` for `flush_combat` (after the clash pass, before splits). What goes off in it waits for the next sweep: no endless chain. `find_targets_in_circle`: exact distances through `ShapeFootprint2D`, nearest first, then the older id |
| Any node | `BulletFactory2D.give_status` | `WornStatuses2D` per node; its damage is only told (`status_damage`) |
| Flying bullets | `combat/volley_statuses2d.hpp`, `bullet_volley/bullet_volley2d_status.cpp` | `std::unique_ptr<VolleyStatuses2D>` on `BulletVolley2D` (null = one pointer test per tick, `flies_straight` skips it). Per-bullet `StatusStack2D` in `entries` + O(1) `slot` index + `pace` float array; linear compaction in `advance_statuses`. Given via `BulletVolley2D` API, `BulletFactory2D.give_status_in_circle`, `BulletExplosion2D.BULLETS_GET_STATUSES`, `BulletZone2D.bullet_status`, and `BulletClash2D.gives_statuses` (bullets and beams) |
| Camera | `core/camera_shake2d.hpp` | adds to `Camera2D.offset` and takes back exactly what it added |

Rules and facts:
- `hit_filter` (a Callable of the game) runs in `gets_through`, first thing in
  `take_hit` and `take_damage`: user code before any status is given.
- Who is near: `BulletHurtbox2D::living` lists all in the tree;
  `each_hurtbox_near` walks it with `distance_from` (plain math for the own
  circle, `ShapeFootprint2D` for CollisionShape2D children, the physics space
  last). No physics query: those build a Dictionary per hit and cannot search
  without an end. `test_combat_queries` holds it equal to `find_targets_in_circle`.
- `fire_event(trigger, ...)` is THE place of a bullet's looks, bursts and
  explosion; it stands before the disable (§38).
- An explosion's picture may roll dice, its fragments may not (they fly the same
  way in every run).
- A beam, bolt, chain or explosion passes an area whose `monitorable` is off,
  like bullets do: that is how the dead are flown through. `settle_monitorable`
  is deferred (the server may be handing out hits).
- `NodePreview2D` switches transform notifications off only if it switched them
  on: an Area2D needs its own, without them its body stays where it was.
- `TEXTURE` can't be handed to a function in a canvas shader (the headless
  renderer prints `custom_samplers`): sample it in `fragment()`.
- A status preset may hold explosions, an explosion preset statuses: no preset
  explosion may give a status whose end explosion gives it again.
- Whoever hurts is told by id: a spawner, a hurtbox or null, never a volley.
- Flying-bullet statuses: `advance_statuses` runs before `move_bullets` (plain
  data, refreshes `pace` before advancing so the expiry tick moves at the old
  pace), `sync_status_paces` right after `move_bullets`, and
  `dispatch_status_events` after escort dispatch. Pace 0 skips steering/forces/spin
  (after formation/escort check) while keeping hits, graze, clashes, expiry, and
  culling; non-zero pace scales movement, homing, flock, acceleration, drag,
  orbit, rotation, and CCD (whole-volley clocks such as shared curves and wobble
  stay on `curves_elapsed_time`). Emitter bullets scale by `fire_rate_scale` (0
  holds without catch-up); `damage_per_sec`/`damage_taken_scale` are no-ops.
- Timed endings run `bullet_status_ended` -> `end_explosion` -> `bullet_end`
  (Fly On, Destroy cause `"status"`, Split stage 0); a handler that disables,
  wakes, or re-applies the same status vetoes the explosion and `bullet_end`.
  Unannounced statuses (`ActiveStatus2D::announced == false`) never emit `ended`
  (both bullets and hurtboxes). `death_explosion` fires on hit/clash kills only.
  Leaving, `disable_bullet`, and pooling drop statuses silently; split/pickup/emitted
  children inherit none. All last `Ref<BulletStatus2D>` drops in givers run under
  `GuardedStatusDrop2D`.

- Puffs are as big as the widest picture of the body: `width_of` asks a node that
  draws itself for `drawn_size()` (a character: its frame or its circle), 32 px
  when nobody knows.
- Several carriers may share a body (weak points, `give_status` on its root).
  `status_carrier2d.cpp` keeps two small tables: gun -> rates of all carriers
  (their product, walked anew every tick while something slows, so guns may join,
  leave or change bodies) and picture -> painters (the newest is seen, the older
  one comes back). A carrier leaves both in its destructor (`combat/test_shared_body`).
- A status that ends in the tick whose damage kills still counts as had
  (`ending_now`): its death explosion goes off, its end explosion does not.
- A dead hurtbox carries `_blast_was_monitorable` as meta, so that a copy of it
  (duplicate, PackedScene) can be hit again.

- `PaintedPictures2D`: one entry per picture, whoever paints it; the last
  painter is seen. WAY_MATERIAL: no material of its own, it wears ours.
  WAY_SHADER: its shader has the uniform `bb_mid` (it includes
  `shaders/status_surface.gdshaderinc`): 9 `instance uniform`s per canvas item,
  set through the RenderingServer (the material may be shared by every enemy,
  so nothing is written into it; Godot allows 16 per shader, so 4 surfaces,
  packed in pairs of 12 bits, rounded to the nearest; `bb_status_head.w` is the
  flash's opacity once more, unpacked, so that it fades smoothly). WAY_OVERLAY: a canvas item below the sprite's
  children draws the same rectangle again with `bb_over` on; `follow` keeps it
  on the frame that is drawn (`frame_pre_draw`, only while one exists). It
  solves for the color that gives the same result over the texture's own colors.
- The include is written from `status_shader2d.cpp`: after a change there build,
  then `tools/update_shaders.py` (a test compares). Traps: a uniform group named
  like a macro makes Godot drop the whole include ("Unknown character #");
  `get_shader_uniform_list` leaves out samplers that have a default texture.
- Godot takes a uniform for every local of the same name, above and below it, and
  only a real compile (a window) says so. So `shader_with_private_names2d`
  (`look/look_own_code2d.cpp`) writes the include and all shaders with own code:
  locals, parameters and struct members become `bb_l_...`; write plain names in
  the source. A new struct type needs its name in `TYPES` there.
- `tools/showcase/status_own_materials.gd` (window, both renderers; its shader has
  uniforms of all common names, look for SHADER ERROR in the output) measures
  every preset against the plain sprite: include within 0.2 of 255 (Glitch 9:
  it cannot read the picture beside the spot), on top within 1.2 (Ghost, Acid
  and Glitch more: nothing on top makes what is below transparent).
- Flying shells (`combat/status_shells2d.*`): the factory connects to
  `frame_pre_draw` while armed. Shared FXShard2D batches use status id and
  serial, canvas settings and visible stack depth (opposite orders can coexist).
  Read the same buffer as y-sorting: plain axes need texture size, dressed
  axes already include it and need look size; subtract the shader's step
  times `back` before going to world space. Clocks come from the stack.
  Each visibility layer hangs its batches below its last visible wearer in
  the tree, with absolute z and the anchor transform undone. In sorted mode
  the same instances go to YSortKind2D::SHELL rows with the volley offsets.
  Stack depth then traversal order decides ties, including after live edits.
  MODEL_MATRIX[2].x carries bullet opacity (modulate, self_modulate, optional
  instance color alpha), .y the clock of the picture: never INSTANCE_CUSTOM,
  half floats in Compatibility (after a minute the picture stood still). The
  clock starts over at 4096 s; whatever moves in a surface goes through
  bb_drift / bb_phase / bb_roam / bb_scroll, whose speeds are whole turns in
  that time, or is a beat with a whole number of them. The parent must survive canvas alpha culling.
  status_alpha.gd checks both paths, including a transparent last wearer.
  The headless debug method collects CPU rows without GPU items.
  Never retain a status or its ShaderInclude in a batch.
- A flash with no visible surfaces uses only the transfer and final blend of
  the picture shader. Both shaders expose bb_mid and bb_over. Only the full
  shader has bb_what. The include uses bb_mid without bb_over. Keep
  PaintedPictures2D::kind_of in sync so a flash stays on the material path.
- Status paint math (including flash and shader literals) runs in sRGB.
  A source_color reference selects linear input/output conversion per viewport.
  Unpainted fragments retain the original COLOR, including HDR highlights
  and translucent texels. For partial paint, carry the original HDR correction
  in proportion to the unpainted share (multiply by one minus each surface
  weight and one minus flash alpha). status_unpainted.gd checks the ramp
  from no paint to full tint against raw framebuffers.
  Compare renderers with tools/showcase/status_pixels.gd and status_pixels.py;
  status_order.gd checks ordering against ordinary sprites.

- Status shaders hold only some surfaces: a shell its one, a picture every one
  asked for so far in this game (`LookLibrary2D::status_shader`), so a mix of
  announced ones needs no new shader; a kind nobody announced compiles when it is
  first seen. With a user's own surface: all. Reason: Apple's GLES compiler (iOS
  Simulator, `BuildInterferenceSets`) took 5 to 15 s for one surface, 91 s for
  nine, more than 200 s for all, and the app stood still. Bodies keep the shader
  they wear; the factory warms a grown one for all kinds of bodies
  (`warm_up_surface`, test_status_shader_kinds). The include has all of them.
  The picture loop gets its count bounded in vertex(). SwiftShader GLES 4 misreads
  fragment uniforms and crashes on an empty loop. Even an unused material int
  turns lit sprites grey there. Only that driver takes the same fields as RGBAF
  texels (`TEXTURE_INPUTS`, `StatusPaint2D::write`), including shells and flashes.
  The runtime check draws a real green tint on magenta to catch both failures.
- WarmUpList2D adds both the sprite shader and the shell MultiMesh shader
  for visible statuses. Bodies and status shaders are matched in either arrival order. Measure the first freeze with tools/showcase/status_warm_up.gd
  in separate processes with -- cold and -- warm.

### 42.1 Stress tests and cost

- FeatureMix combines `bullet_status` and `combat` with the other features.
  Snapshot sections `combat` and `bullet_status` cover 90 frames of events
  and paced flights across steering modes.
- Chaos exercises statuses, explosions and hurtbox lifetimes both in normal
  play and from sweep handlers. A paused factory can keep a Push Away blast
  queued until wind-down. It turns curve-driven bullets without a direct-edit warning.
  A push never prints a refusal of `bullet_set_velocity`: a speed that fits a float is
  applied, a larger one changes nothing (`combat/test_explosions`; chaos seed 40).
- API storm gives each hurtbox its own parent because death can free the
  body. Teardown empties every property that holds resources of the plugin:
  the storm builds circles of them (a status ending in an explosion that gives
  it, fragments with the same explosion), and Godot frees no circle.

Headless debug build on Ryzen 7 8840HS, fixed 60 Hz, median of nine runs
(60 warm-up frames, 300 measured). Each column is a separate p50 in ms.

| Scenario | Frame | Script step | Factory tick |
|---|---:|---:|---:|
| `volley_10k_flight` | 0.127 | 0.000 | 0.119 |
| `status_swarm_5k` | 0.225 | 0.039 | 0.178 |
| `explosions_2k` | 0.323 | 0.003 | 0.180 |

For a matched control use the swarm rings with an empty step. Plain flight
took 0.067 ms. Applying one lasting status per bullet in setup (cycle the
three presets, duration override 0) took 0.211 ms, about 29 ns extra per
bullet per frame. Applying to every third bullet took 0.155 ms. The rotating
swarm adds about 83 applications and expirations each frame. Relative to
that last control, script calls cost 0.039 ms and the tick grew by 0.030 ms.
Headless skips shell drawing. Run in a window to include rendering.
The explosion scenario pushes through 2,000 carriers and spawns 12 fragments
per tick among 64 hurtboxes. Physics and rendering outside the factory
tick are included in the frame column.

Tests: `test_project/tests/combat/`, `integration/test_release_free_matrix`
(freeing from every signal). Look at it: `tools/showcase/statuses.gd` draws
every status or explosion as a sheet.
