# 31. Rules for automated bug hunters (other models, scans, audits)

Read this before a bug-hunt or audit run, whatever model you are. Past
scans by other models reported many "bugs" that were Godot behaving as
designed or contracts pinned on purpose; each cost an audit. A finding is
worth something only when it is REPRODUCED.

### 31.1 Report format (mandatory)

- **Confirmed** = you ran it. Each confirmed finding has: the `file:line`
  of the cause, a GDScript reproduction through the PUBLIC API (a
  `tools/probe.py` snippet; `debug_*` readouts may observe, never cause),
  the exact output you got, and the output the contract expects with its
  source (§2.1 E1: a §14 row, a test `file:line`, `doc_classes/`, or Godot's
  own output from a probe). No run, no "confirmed".
- **Suspected** = a static reading you could not reproduce. List it
  separately with what you tried. Never count it as a bug.
- **Refuted** = you checked a suspicion and it is fine: say how (one line).
  Refutations are useful: they stop the next scan from re-reporting it.
- Before reporting, `rg` the tests for the behavior: if a test pins what you
  call a bug, it is a contract (§0.13): report it as a QUESTION, not a bug.

### 31.2 Godot facts scans got wrong (each verified)

| Fact | Source |
|---|---|
| A `call_deferred` made from a physics callback still runs INSIDE the physics frame, but outside the query flush (structural factory calls are ACCEPTED there since the runtime model, §12.3) | `integration/test_engine_facts.gd` `test_call_deferred_from_physics_flushes_inside_the_physics_frame` |
| `area_entered` / `body_entered` arrive before `_physics_process` of that frame, inside the physics query flush, where the server refuses `area_set_shape_disabled` / `area_set_monitorable` | `test_engine_facts.gd` `test_overlap_callbacks_arrive_before_physics_process`, §14 (physics flush) |
| A 2D `NOTIFICATION_TRANSFORM_CHANGED` is DEFERRED (not sent inside `set_global_transform`) | `test_engine_facts.gd` `test_a_2d_transform_notification_is_deferred` |
| Signals are synchronous: the handler runs before `emit_signal` returns. In DEBUG builds Godot refuses `free()` of an object while it emits ("locked"); in RELEASE builds it deletes it (the plugin's emit guard exists for that) | §12.4, `integration/test_release_free_matrix.gd` |
| Godot `Vector<T>::push_back(v[i])` (self-append) is safe: Godot copies the value before growing | Godot source (GH-31736); refuted 2026-11-12 |
| A typed-array property refuses an Array of the wrong element type before the plugin setter sees it (`BulletSplitData2D.stages = [Node2D]` leaves it empty, engine error) | probed 2026-11-13 |
| GDScript `Vector2` is float32: `Vector2(1e30, 0).length_squared()` is INF, so `normalized()` of a finite huge vector returns (0, 0) | probed 2026-11-13; §14 (`safe_normalized2d`) |
| GDScript `int` is 64-bit; a bound C++ `int` parameter wraps 2^32 + 1 to 1 before the setter runs (Godot's own int properties do the same) | §14 (sanitizer rules) |
| `ObjectDB::get_instance(id)` is the only safe liveness test; reading a member (even `get_instance_id()`) of a pointer that may be freed is already use-after-free | §12.4, §14 |
| `Object::get`, `Object::call`, `PackedScene::instantiate`, `set_visible` and resource drops (`Ref` reaching zero runs a script's PREDELETE) are USER CODE: they may free anything | §12.4 |
| A body or area added to the tree is found by physics queries only after one physics step | §27 engine facts |
| The headless dummy renderer stores `multimesh.buffer` but `get_instance_transform_2d()` returns identity, and never culls | §8.1, §14 |
| Headless audio frees stopped playbacks in real time | §14 (steady state memory) |
| `Curve.add_point` without tangents eases in and out | §25 |
| The editor's scene tree refreshes configuration warnings deferred (0.5 s): an update order inside one frame is not a bug | refuted 2026-11-12 |
| Freeing a node inside its OWN `add_child`, a sibling from a parent's `tree_exiting`, or an emitter of a GODOT signal (not the plugin's) inside that emit crashes inside Godot itself, also with plain nodes: not a plugin bug | §14 (documented boundaries) |
| Tests run on SIMULATED time (`--fixed-fps 60`): `Engine.time_scale` does not change the delta, every frame is exactly 1/60 s | §7.1, §7.3 |
| Godot's shape queries (`intersect_shape` with `collide_with_areas`) find an Area2D whether it is `monitorable` or not | probed 2026-11-13 |
| `Resource.duplicate(false)` SHARES Array properties with the source (`is_same(a.arr, copy.arr)`: clearing the copy's array empties the source's; Packed arrays are copy-on-write and safe) | probed 2026-11-14 |
| `Performance.OBJECT_RESOURCE_COUNT` counts only CACHED (path-loaded) resources: a Resource made at runtime shows up in `OBJECT_COUNT` only | probed 2026-11-14 |
| A project's FIRST editor import (no `.godot/`: a fresh clone) sometimes aborts the editor ("double free or corruption", or a crash at exit): Godot's `ClassDB::class_get_default_property_value` fills an unlocked cache from the threaded import workers (WAV imports saving resources). Without this plugin 2 of 40 fresh launches crashed; with it 4-7 of 30-40 (the late extension load adds a script reload); with `editor/import/use_multiple_threads=false` 0 of 50. `test_project/project.godot` imports single-threaded for that reason | probed 2026-11-24 (core dumps symbolized with Godot's debuginfod build) |
| The first `godot --headless --import` of a project that has never loaded a GDExtension (a fresh user project with only the addon) aborts at SHUTDOWN, after the import finished: `Main::cleanup` flushes the deferred `EditorHelp::_gen_extensions_docs` after the doc data was freed (`DocTools::generate`, null `DocData`). 8 of 8 with this plugin, 4 of 4 with godot-cpp's own `test/` extension, 0 without an extension; the next import exits 0; `test_project` (it enables editor plugins) is not affected. Documented under Install in README.md | probed 2026-11-25 (core symbolized with Godot's debuginfod build) |
| AtlasTexture size with a fractional margin: 4.5 truncates region + margin as ONE sum (region 3.6x2.4 + margin 1.6x1.8 = 5x4), 4.6+ truncates each part (4x3); 4.5 sizes a sub-pixel region axis 0 px (its own `get_image()` errors), 4.6+ uses the whole atlas axis | probed on 4.5.2 / 4.6.3 / 4.7.2 / 4.8-rc1 (2026-12-01): the bake asks `get_width()` |
| Godot 4.5 / 4.6 never release an instance shader parameter value of a canvas item before the item is freed (`set_instance_shader_parameter(name, null)` and `RenderingServer.canvas_item_set_instance_shader_parameter` keep the Ref; plain Node2D too); 4.7 releases it | probed 2026-12-01; `pooling/test_pool_reuse_neutrality` asserts the release from 4.7 |
| Godot 4.8 ships the macOS editor per architecture (`macos.arm64` / `macos.x86_64`), no universal zip; 4.8 adds new texture import options (`.import` files gain `compress/high_quality_mode`, `mipmaps/preserve_alpha_test_coverage` on the first 4.8 import) | godot-builds 4.8-rc1 assets, worktree import 2026-12-01 |
| GUT must match the Godot version: the vendored 9.7.1 needs 4.7+ (it references 4.6+/4.7 classes: every file is a SCRIPT error on 4.5 / 4.6); 9.6.1 runs on 4.6; 9.5.0 on 4.5 lacks `is_push_warning` (BlastTest needs it) and handles `assert_push_error` / `inst_to_dict` differently (`test_spawner_preset_burst`, `test_volley_crash_proof` fail with 9.5 on Godot 4.7 as well) | §7.5 |
| `instance_from_id(-1)` / `is_instance_id_valid(-1)` print Godot's own `slot >= slot_max` error: a garbage id passed to a plugin call prints it too | probed 2026-11-13 |
| Compatibility: when Godot cannot make a folder inside an existing `user://shader_cache` (two first starts at once, no rights, full disk) it prints `Condition "err != OK" is true. at: initialize (shader_gles3.cpp:805 / :815)` and, until the program ends, `instance uniform`s read wrong values and screen textures are broken: statuses on a sprite whose own shader calls `bb_status()` lose their surface. Other statuses are fine | plain nodes on 4.8, 2027-01-01 |
| A freed object passed where a bound method takes a `RID` crashes Godot itself (`PhysicsServer2D.callv("space_is_active", [freed])`, plain nodes, 4.8): never do it in a test | probed 2026-12-27 |
| An iOS framework's `CFBundleIdentifier` may hold only A-Z a-z 0-9 - . (Xcode refuses the app otherwise); Godot's macOS export reads a framework's plist from `Resources/Info.plist` only; Godot exports `[dependencies]` paths again after `[libraries]` (a self-listed plugin is in the iOS app twice) | proven with an exported macOS game and an iOS `xcodebuild` on CI, 2026-12-08 (`tools/apple_helpers.py`, `check_release_package.py`) |
| A kinematic or rigid body is tested against areas where the physics step FOUND it and moved afterwards (tested place = place after the step - (velocity - constant velocity) x step); areas and static bodies are tested where they are | source 4.5 to 4.8 + twin soak, 2026-12-25 (`CollisionCull2D::step_motion`) |
| `get_tree().paused = true` switches the 2D physics server off: no step, and what the last step found is held back until the first physics frame after the pause. A held hit is lost when the two part AND any object joins, leaves or frees something in the physics space meanwhile (Godot then checks all its pairs) | plain nodes on 4.5.2 / 4.8, 2026-12-25 |
| Unpausing in the MIDDLE of a physics frame after a body moved prints `Condition "p_elem->_root" is true` (self_list.h): Godot queues the body's state twice | plain nodes on 4.5.2 / 4.7.2 / 4.8, 2026-12-25 |
| An area's overlap with a target whose collision layer changes while they touch is noticed only once the two have parted; a static body moved into an area at rest only once the area moves | twin soak + source, 2026-12-25 |
| Godot 4.5 and 4.6 forget a `position` a script writes to a `RigidBody2D` (it stays where it was, plain nodes too); 4.7 moves it. Tests write `PhysicsServer2D.BODY_STATE_TRANSFORM` as well | plain nodes on 4.5.2 / 4.6.3 / 4.7.2 / 4.8, 2026-12-25 |
| A `CharacterBody2D` / `AnimatableBody2D` that leaves the tree, is moved outside it and comes back is tested for ONE step where it left: areas there report it (a phantom hit on a pooled enemy that respawns elsewhere). `RigidBody2D`, `StaticBody2D` and `Area2D` are not. An Area2D hurtbox on a pooled enemy avoids it | plain nodes on 4.5.2 / 4.7.2 / 4.8, 2026-12-25 |
| Static bodies are reported to a `monitorable` area only; moving bodies (kinematic, rigid) to every area | `volley/test_volley_continuous_collision` |
| Godot 4.5 to 4.7 abort at exit when a GDScript built at runtime still holds a static lambda (fixed in 4.8) | plain nodes, 2026-12-25 |
| A headless run may crash (signal 11) in the AUDIO thread, in `AudioServer::_driver_process` copying `AudioStreamPlaybackBusDetails`: Godot frees a playback's old bus volumes two main-thread frames after it replaced them, and with `--fixed-fps` two frames pass in microseconds. Rare (once in hundreds of suite runs on a busy machine); a game would have to stall its audio thread for two whole frames. A crash whose stack names anything of the plugin is NOT this one | 32 moving plain AudioStreamPlayer2D, no plugin: 2 of 240 runs on 4.8, the same addresses as the suite's crash, 2026-12-27 |
| Godot 4.7's iOS `libgodot.a` links only with the iOS 26 SDK (Xcode 26): Xcode 16 fails on `MTLTensorDomain` / `CADynamicRange*` | 2026-12-08 |

When your claim is "Godot does X", run Godot's OWN API through
`tools/probe.py` (never the plugin's reimplementation) and paste the output.

### 31.3 Behaviors that are contracts, not bugs (do not report)

Everything in §14's table and bullet lists. The ones scans flagged most:
`disable_bullet` FREEZES (not kills); clearing a curve freezes the last
sample; a rejected range applies nothing; setters reject bad input with
"..., keeping the old value." (that is the contract, not a missing
clamp); a same-value config write keeps the auto-fire latch; no hidden caps
(a missing cap is intended, a new cap is a contract change);
`orphaned_volleys` defaults to Hand To Factory; a spawner without
`bullet_factory_path` uses the first factory in its world; routing falls
through to the factory when the spawner has nothing connected; graze always
bubbles to the factory; the volley pool is exact-bucket by bullet count and
shape (no capacity buckets: accepted design); real time on purpose for
`graze_clock` and sound fades; a pooled volley or laser is a stale handle
that refuses writes.

### 31.4 How to hunt well

1. Pick one area (a §-section) and read its code fully, with callers.
2. Write down candidate failure scenarios: user code inside a loop (a
   handler that frees, resets, re-arms, spawns), pool reuse across lives
   (state that survives `release_life`), every branch of a mode switch,
   extremes (NaN, INF, 1e30, 0, negative, 20001), pause / time scale 0,
   tree exit and re-entry, the laser twin of a bullet path.
3. Probe each with `tools/probe.py` (time it with
   `Time.get_ticks_msec()` for freezes). Only what misbehaves goes to
   Confirmed.
4. Never edit `src/` or the tests of the main checkout during a scan;
   reproduce in your own copy.

### 31.5 Probe traps that produced false "bugs"

Each of these made a scanner report a bug that was its own probe's
mistake. Check your snippet against the list before you call anything
Confirmed.

| Trap | What is really going on |
|---|---|
| Reading a value right after `await physics(n)` and expecting n ticks | `physics(n)` resumes INSIDE frame n before the factory ticked: n-1 ticks. Use `await idle(n)` (exactly n ticks) or `factory.debug_advance_time(1.0 / 60.0)` (§7.3) |
| A structural call (`reset`, `free_*`, `populate_*`, shape change) "silently did nothing" | It ran inside a plugin callback or the physics query flush and was REJECTED loudly (read the probe's ERROR lines). Call it at an idle point or use its `*_deferred` twin (§12.3) |
| "The spawner fired nothing / fired at the origin" | `make_spawner` / `set_shooting_enabled(false)` keep it silent on purpose; a spawner not in the tree, without a factory in its world, or outside the despawn bounds skips the shot (`volley_skipped(reason)` says why: watch it) |
| "The hit went to the wrong node" | Routing: the spawner first, the factory when the spawner has NOTHING connected to that signal (§12.4). Connect both sides and print which one fired |
| "Two runs differ" | Unseeded randomness: seed Godot's RNG (`seed(1)`), the spawner (`bullet_random_seed`, `*_seed` knobs) and the cosmetic RNG (`factory.debug_seed_cosmetic_rng(1)`) |
| `assert x == y` on positions | float32 everywhere (GDScript `Vector2` included): compare with a tolerance; bit-exact equality is a contract only where §4.2 says so |
| "Memory leak" from an Object count that grew | Count only after a drain: let every bullet leave, `await idle(10)`, and wait for headless audio (it frees playbacks in REAL time). Pools keep volleys ON PURPOSE (`debug_get_bullets_pool_amount`, `free_bullets_pool`). A leak is a count that keeps growing over repeated identical warm cycles, or the runner's `LEAK` verdict |
| "No error was printed" | The probe lists every error AND warning it caused at the end; `expect_no_errors()` ignores warnings. Read the whole output |
| "The setter ignored my value" | It refused it with "..., keeping the old value." (the contract), or you misspelled the property (`obj.set("typo", v)` is silent: assert `"name" in obj` first) |
| "free() did nothing: the object is still valid in my handler" | The runtime model: inside a plugin callback a `free()` of a plugin object acts like `queue_free()` (valid, queued, gone at the end of the frame; §12.3) |
| "Bullets froze" | `disable_bullet` freezes (contract), `time_scale = 0` freezes (contract), `set_is_factory_processing_bullets(false)` pauses the factory |
| A bug "only in the editor" | Reproduce it with `tools/run_editor_smoke.py`, never by opening the real project with a scene argument (§14) |
| "A cap is missing" / "this loop is unbounded" | No hidden caps is a contract (§31.3). Report only a MEASURED freeze (`Time.get_ticks_msec()` around the call, > 1 s for an input a game could plausibly pass) |
| "It crashed" | Rule out your snippet first: a GDScript error (`SCRIPT ERROR` in the output) aborts the probe, it is not a plugin crash. A plugin crash shows a C++ backtrace or a signal (SIGSEGV / SIGABRT) |

### 31.6 Reading C++ for lifetime bugs (the review that finds real ones)

The real crashes found in this codebase were nearly all one shape: a
pointer, reference, iterator or index kept across a call that can change
what it points into. Read every loop and every member function with these
questions (like a Rust borrow checker would):

1. **What can run between taking the reference and using it?** A signal
   emit, an attachment / timer callback, `Object::get` / `call`, a `Ref<>`
   drop (script PREDELETE), `set_visible`, `add_child` / `remove_child`,
   `instantiate()`, `queue_free` handlers. Any of them may free `this`, the
   factory, the spawner, a volley, a target, or call a structural method.
2. **Does it hold into a container that the code in (1) can grow, shrink or
   swap-remove?** `std::vector` / `LocalVector` / `Vector` element references
   and iterators die on push_back / erase / resize; `all_volleys` is
   swap-removed by `free()`; a `HashMap` rehashes on insert. The safe
   patterns: snapshot (pointer, instance id) pairs first, index by id and
   re-validate through `ObjectDB::get_instance(id) == ptr`, or re-read the
   container size every iteration.
3. **Is `this` touched after the user code?** After user code a volley
   checks `survived_user_code(self_id)`, a factory operation
   `watch_life().died()`, a spawner its own id. Writing a member of a freed
   object (an RAII destructor too) is a use-after-free that no assert sees:
   prove it with `tools/run_sanitizer_tests.py --sanitizer address --suite <x>`
   on a test that does it.
4. **Is a `Ref<>` dropped before the last write?** Move it into a local
   that dies at the end of the function (`split_arm`, `flock_set_config`).
5. **Integer math:** a cast of an out-of-range float to int is UB; `a + b`
   of two int32 can overflow; an enum without a fixed type holding a script
   int is UB. UBSan (`--sanitizer undefined`) reports them with file:line.

A lifetime finding is Confirmed only with an ASan / UBSan report or a crash
from a public-API reproduction. A probe that frees something inside a
plugin signal, callback or Resource drop is the typical reproduction (see
`integration/test_callback_free_matrix.gd` for the shapes).

### 31.7 Questions already open with the user (do not report again)

These were found by earlier scans and are waiting for a contract decision.
Re-reporting them costs an audit; add to them only with a NEW angle.
Pre-count handler budget or cap (`pre_shoot` + `fire_n_volleys` /
`reset_shooting`); the Loop endpoint dwell side; the movement progress
readout overshoot; `max_shots_per_frame` with tiny intervals; the precise
bounce taking the first child shape; one bounce per bullet per tick
swallowing a second target; the bounce ledger kept on a re-arm; precise
bounce ignoring `collision_shape_offset`; 64-bit int wrap in hand-written
int setters; `is_life_time_infinite(false)` with max 0; a pooled volley's
silent getters and its `time_scale` readout; `debug_assert_no_dangling`
after a same-frame `queue_free`; emitter `max_shots` counting failed chance
rolls; homing reach while gated; laser graze not swept;
`debugger_max_providers` vs the laser overlay; the +-400000 world box.
From the November 17 scan (open on purpose): `fire_n_volleys` from a
`volley_fired` handler leaving the timer at 0 (a salvo's first two shots one
frame apart), On Telegraph sound skipped when a telegraph handler re-arms a
budget, a fresh separating overlap still reflecting into a wall (the
"first contact bounces" contract), a consumed bounce's hit handler reading
the nudged pose (documented), a zero-length Lock On beam, `is_texture_rotation_permanent`
hitboxes of split children, Fill Inside with a large `fill_margin` costing
seconds, a timer split refused by `split_max_pending`; pattern layouts: equal custom layer scales stacking rings, `helper_ring_random_rotation` ignored by Fill Inside, `helper_outline_layer_twist` invisible in Even Per Layer (each changes saved geometry).
From the November 18 scans, latent (not reproduced): an attachment re-set from
`on_bullet_disable` filed in the new scene's pool bucket. Decided by the user's
"good developer experience for 2D shooters" rule (2026-11-18, now §14 rows):
the nesting text, simultaneous lists in handlers, reversing eased legs, the
max_neighbors wording, in-place path edits (travel), the oscillate phase, bulk
homing skipping disabled bullets, live orbit centers and follow-mode switches,
the Round Robin spread, a consumed shape-mode bounce (one contact, one hit),
and `helper_bullets_amount` refusing 0.
