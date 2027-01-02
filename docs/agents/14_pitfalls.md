# 14. Pitfalls of C++, Godot and this plugin (contracts in tables: `14_contracts_*.md`)

- Pool time drops every signal connection of the life, Godot's signals
  included (`draw`, `visibility_changed`, `texture_changed`, `tree_exiting`...),
  on volleys and lasers (`drop_signal_listeners2d`, `core/node_baseline2d.hpp`:
  the names come from ClassDB, so a new Godot signal is covered). They used to
  survive on the 18 signals nobody had listed: the old owner's handlers ran in
  the next life and per-shot connects piled up. Parked volleys keep theirs. A
  script's children go first (Godot connects a child's viewport to its
  parent's `child_order_changed` and takes that back itself).
- Pool time drops everything a life brought: `release_life` unrefs the
  material and its instance shader parameter values too, and a
  pre-populated volley runs the real `release_life` (it kept the populate
  data's resources alive before).
- Ranges: `all_bullets_*(start, end)`: (0, -1) = whole volley, end -1 =
  through the last bullet; out-of-range/inverted ranges push `Invalid index
  range in <fn> ...` once and apply NOTHING (`volley/test_volley_range_contract.gd`).
- `spawn_pattern_list` entries: unknown keys fail loud with a did-you-mean;
  valid keys still apply.
- Pause/resume replays overlaps that began during the pause, exactly once.
- Same-owner full-drain wake keeps linear ballistics; foreign wakes are
  neutralized.
- `spawn_position_offset_space`: Global (default) vs Local; the preview
  draws it where bullets spawn.


- A warning or error that describes the DATA (a per-bullet array size, a
  broken SpriteFrames, homing that cannot steer) goes through `WarnOnce2D`
  (once per resource): printed per spawn it repeats every shot. Only a SHORT,
  untiled per-bullet array warns (`size < bullets && !tile`); a tiled or
  longer array covers every bullet and is silent. A warning about wiring that
  code may still complete (an empty factory path, a movement path) waits for
  the first use (a shot, a frame that travels), never `add_child`.
- Edge cases to test everywhere: NaN/Inf scalars and vectors; null array
  entries; empty arrays; short vs oversized arrays; OOB indices (-1/99);
  inverted ranges; zero amounts/sizes/speeds; singular transforms; freed
  factory/generator/target/path mid-flight; pool reuse across lives;
  pause/resume with overlaps in flight; the pattern limit (limit ok, limit+1 rejected);
  finite-but-overflowing values (1e30 velocity: its square is INF in float32);
  maxed timers (64); huge target/queue counts; same-frame expiry+respawn; deferred calls from
  collision handlers; zero-delta ticks; mixed shared + per-bullet features.
- Every compiler, not just GCC (the release builds include MSVC; GCC
  accepts extensions MSVC refuses, and libstdc++ includes more than MSVC's
  STL): never `, ##__VA_ARGS__` with an empty argument list (a bind macro
  takes its hint and hint string explicitly: `PROPERTY_HINT_NONE, ""`),
  include the standard header of every `std::` name you use, never narrow
  inside braces, and build non-ASCII text with `String::utf8(...)`
  (godot-cpp's `String(const char *)` reads Latin-1: "px/s²" showed as
  "px/sÂ²"). `tools/check_portability.py` checks all of it on Linux.
- Never move-assign into a `Dictionary`, even an empty one (`d = Dictionary();`,
  `d = make_dict();`): godot-cpp before 507ed9d (10.0.0-rc2, `binding_generator.py`
  `needs_copy_instead_of_move`) built the new value over the old one WITHOUT
  destroying it, so the old contents (and every object in them) leaked. The pinned
  godot-cpp (507ed9d, PR #2055) swaps; the rule stays so the code never depends on it. Copy from
  an lvalue (the copy assignment destroys first), or `clear()` in place;
  `Array`, `String` and the packed arrays swap and are fine. It leaked every
  resource `restore_settings` put back (`spawner/test_spawner_apply_settings`).
  A default-constructed (empty) Dictionary leaks too: a struct holding one is filled in place, never assigned
  (`PatternStateSnapshot2D`: one leak per `shoot_once_with` shot, pinned by
  `integration/test_steady_state_memory`).
- Never return an object that is declared in a loop from an `if` in that loop: MSVC builds it in the
  place of the return value and skips its destructor in every pass that goes on (one `Shader` leaked per
  look with broken shader code, on Windows only, `look/test_look_shaders`). Declare it before the loop.
- No `thread_local` (macOS keeps such a library loaded for ever: the same `Orphan StringName` leaks). macOS uses a pthread
  key in `core/user_code_scope2d.cpp`, and godot-cpp is built there with `use_hot_reload` (its own way around it).
- Never `callable_mp(this, ...)`: use `callable_mp_safe` (`core/safe_callable2d.hpp`) for every
  connection, `call_deferred`, monitor and physics callback. godot-cpp's callable_mp reads the
  instance id through its raw pointer in `is_valid()`, and a signal emission snapshots its slots
  first: a game handler that frees the plugin object earlier in the same emission (a SceneTree
  frame signal, a shared resource's `changed`) made Godot call into freed memory (ASan; pinned by
  `integration/test_stale_plugin_callables.gd`, run it under ASan after touching a connection).
- Shipped manifests say `reloadable = false` (`export_plugin.py` and the release workflow force
  it): with hot reload on, an editor's first launch of a fresh project copy aborted in 5 of 20
  launches (with it off 4-7 of 30-40: the rest is Godot's threaded-import race, §31.2). Hot
  reload is a local opt-in for C++ iteration (`toggle_reloadable.py`), never a release setting.
- Never bind a typed Node/Object pointer parameter: godot-cpp converts the
  argument through the object's raw pointer before the plugin runs, so a
  freed node a script still holds is read after free (it crashed in
  `Object::get_gdtype`; ASan cannot see it, the read is in engine code).
  Bind a `const Variant &` and resolve it with `live_argument2d<T>`.
- Godot facts that bit us: GDExtension virtuals
  (`_get_configuration_warnings`) are not script-callable (expose a public
  twin); a game's script `_ready` / `_process` / `_physics_process` REPLACES
  the extension's virtual of the same name and GDScript refuses
  `super._ready()` on an extension class, so the nodes a game scripts
  (factory, spawners) never override those virtuals: their work runs from
  `_notification` (READY / PROCESS / PHYSICS_PROCESS) gated by their own
  switches (`core/native_callbacks2d.hpp`), and processing stays on while the
  script needs it (pinned by `test_factory_lifecycle`, `test_spawner_tree`); NEVER open the real test_project in an editor with a scene argument
  (headless or not): the editor saves `open_scenes`/`current_scene` in
  `.godot/editor/editor_layout.cfg` and the developer's next launch reopens
  that scene, so a @tool script in it runs in their editor (an editor-smoke
  probe once quit the developer's editor 3 s after every launch); Godot imports `.csv` files inside the project as translations (keep
  logs under a `.gdignore` folder); a warning printed per spawn retains
  objects (use `WarnOnce2D`); `--quit-after` guards headless scripts;
  NEVER `std::make_shared` in src/ (use `std::shared_ptr<T>(new T(...))`):
  its type tag `_Sp_make_shared_tag::_S_ti()::__tag` is a GNU unique
  symbol, glibc then marks the library NODELETE, `dlclose` keeps it, its
  statics outlive Godot's StringName table and EVERY test file reports ~86
  `Orphan StringName` leaks (diagnose with `LD_DEBUG=all ... | grep NODELETE`)). The statically linked libstdc++ (godot-cpp `use_static_cpp`) carries one too (`std::string::_Rep::_S_empty_rep_storage`, readelf binding `<OS specific>: 10`): exported, it pins the library under the OFFICIAL Godot binary (libstdc++ bundled, not exported) while a distro Godot hides it. Any static of an inline or template function is one (`std::to_string` with GCC 11). Linux GCC builds compile and link with `-fno-gnu-unique` and `-Wl,--exclude-libs,ALL` (`tools/scons_build_helpers.py`), CI fails on any unique symbol in `readelf --dyn-syms`, and leak work is proven with the official binary (`GODOT_BIN=<official> python3 tools/run_tests.py`).
- Memory errors and undefined behavior the suites cannot see (a write into
  freed memory passes every assert; x86 hides most UB, ARM and the optimizer
  do not): `tools/run_sanitizer_tests.py` finds them with file:line and a
  stack. Rules it taught us:
  - An RAII scope that writes into an object must re-check the owner after
    user code ran inside it (`ReentrancyGuard(depth, this)`,
    `FactoryBusyScope2D`): a callback may `free()` the owner, and the
    destructor otherwise writes freed memory (heap-use-after-free).
  - Every script-bound enum is `enum X : int` and uses
    `BLAST_VARIANT_ENUM_CAST` (`core/variant_enum_cast2d.hpp`, a
    compile-time assert): GDScript may pass any int, and an out-of-range
    value in an enum without a fixed type is UB before a setter rejects it.
  - Clamp a float in floating point BEFORE an int cast
    (`(int)Math::clamp(x / 8.0, 32.0, 256.0)`, never `clamp((int)(x / 8.0),
    ...)`): an out-of-range cast is UB (x86 yields INT_MIN, so a huge track
    fell to its minimum density, a far homing position collapsed onto one
    identity, and 1e17 px/s movement-pattern laps turned bullets back).
    Never let `x + w` of two casted ints overflow a bounds check.
  - Read GDScript ints from an Array/TypedArray as `int64_t`: an int32
    cast wraps 2^32 + 1 onto 1 (a valid layer, a valid hit count). Bound
    `int` parameters wrap the same way before the setter runs: the pattern
    knob table binds int knobs as `int64_t` and refuses what an int cannot
    hold (`PatternKnobCheck2D::FITS`); hand-written int setters still wrap
    like Godot's own int properties.
  - A finite double above FLT_MAX is INF as `real_t`/`float`: setters that
    feed real_t math check `is_finite_real2d`, values handed to the engine as
    floats (sound) `is_finite_float2d` (`core/transform_math2d.hpp`).
- Every plugin MultiMesh (volley, debugger, effect and trail shards) carries
  the fixed custom AABB `never_culled_aabb2d()` (`core/transform_math2d.hpp`):
  a 2D canvas item culls by bounds the renderer does NOT recompute when
  instances move, so without it bullets that flew away from where the bounds
  were taken vanish (the collision debugger once drew no split children).
  The headless dummy renderer never culls: prove a culling fix in a real
  windowed run (a throwaway `zz_*` scene, deleted after).
- Bullet math never turns INF/NaN from finite input: `safe_normalized2d`
  normalizes vectors whose square overflows (`normalized()` returns (0, 0)
  there and the bullet stalls); integrated values (speed, rotation speed,
  fall speed, orbit angle) hold their last finite value; a velocity whose parts
  add up past a float stays at the largest one (`within_real2d`); `step_place` keeps
  a bullet whose step overflows where it is; angles wrap through
  `wrap_angle_pi2d` (a `while (a > PI) a -= TAU` loop never ends at 1e30).
  Pinned by `volley/test_volley_core` (huge directions, extreme motion).
- Feature mixing (pinned by `integration/test_feature_mix_*`: bounce, homing,
  flock, orbit, graze, pickups crossed with every heading/force source).
  The heading and the sprite facing are separate: only homing WITH
  `homing_take_control_of_texture_rotation` steers through the facing, and
  it first re-aligns the facing to the heading when something else moved
  the heading (bounce, flock, wobble, setters); without the control it
  never touches the heading. A bounce reflects the own heading and composes
  the same reflection into the bullet's `BounceFrame2D` (own storage, not the
  bounce ledger; reset per life and per bullet reset): the bullet's share of
  the inherited drift (`bullet_drift(i)`, used by EVERY velocity composition)
  and its direction curves go through that frame, and split children inherit
  it (`SplitRequest2D::framed`). The frame paths are out of line
  (`bounce_frame_*`): inlined they cost split_storm ~15%. Flat walls need
  `bounce_mode` Precise (radial is for round targets). Shot handlers own
  what they change: `cadence.burst_serial` (chains) and `cadence.serial`
  (reset_shooting / fire_n_volleys) are re-checked after every shot emit.
- A pooled volley is a stale handle: every mutator refuses it
  (`reject_pooled_handle`); `volley/test_volley_pooled_handle_writes` calls
  EVERY bound method on a pooled handle (ClassDB-driven) and demands that the
  next life starts exactly like the one before.
- Never convert a script-given Variant to `Object *` through godot-cpp's
  operator (it reads the object's instance binding: a freed node passed from
  GDScript is a use-after-free, and a raw-Variant target Array carried across
  user code is the same bug): `live_object2d<T>(variant)` reads the id and
  resolves it through ObjectDB.
- Plugin-created nodes (containers, the debugger node, sound voices) are
  ordinary children a script can `free()`. Cache them as
  `OwnedNode2D<T>` (`core/owned_node2d.hpp`) and read them through `get()`;
  NEVER validate a pointer with
  `ObjectDB::get_instance(ObjectID(p->get_instance_id())) == p` (that reads
  freed memory). Cold paths heal (`heal_owned_children`, the voice and effects
  containers; effect shards whose container a script freed are rebuilt, see
  `FXShard2D::lost`). `integration/test_owned_children_free.gd` frees each one.
- A spawner freed from user code inside its own shot (an attachment
  callback of the new volley) is queued by the user-code scope like any free
  there (R2). `refused_free_during_shot` stays as a measured-unreachable
  safety net: it refuses a free inside a shot OUTSIDE the scope and pushes an
  "internal error" (a missed user-code channel is a plugin bug).
- Phase 3 of the runtime model (measured with aborting instrumentation over
  the full suite, 200 chaos seeds, 30 mix seeds and the soak) deleted the
  split and emitter flush drop epochs; `FactoryBusyScope2D` (it also refuses
  spawns and wakes from pool-time callbacks) and the interpolation pass's
  attachment snapshot (the opt-in `LOCAL_TRANSFORM_CHANGED` boundary) stay.
- A node freed inside its OWN `add_child` (a `child_entered_tree` handler
  freeing the node being added or the emitting parent) crashes inside Godot
  itself; the plugin cannot guard that, so tests never do it. Same boundary:
  freeing (the release way) the emitter of a GODOT signal or its ancestor
  inside that emit (an attachment's own `visibility_changed`), user code in
  notifications the user opts into (`NOTIFICATION_LOCAL_TRANSFORM_CHANGED`),
  and scripted engine resources (a GDScript `AudioStream` or `Texture2D`).
  Also freeing a node or its ancestor inside its own `child_order_changed`
  (probed with plain nodes, December 2026: `move_child` still walks the freed
  node; `queue_free()` is fine and tested).
  Also freeing a SIBLING while the parent is busy removing a child (a
  `tree_exiting` handler freeing another child of the same parent): Godot
  refuses the removal (`data.blocked > 0`) and keeps a dangling child even
  for plain Node2Ds (probed, November 2026). The plugin's own loops still
  check every entry by id (`free_all_lasers`, `remove_and_delete2d`,
  `free_user_children2d` at pool time: it read a later child through its
  `get_children()` Variant and crashed first), so it never adds a
  use-after-free of its own (Godot itself still crashes later on its dangling
  child, so no suite does this).
- A 2D `NOTIFICATION_TRANSFORM_CHANGED` is DEFERRED (probed: 0 calls inside
  `set_global_transform`, 1 a frame later): attachment transform writes in
  the tick run no user code.
- Every `area_entered` / `body_entered` callback of EVERY node (a game's
  hurtbox too) runs inside Godot's physics query flush, where the server
  refuses `area_set_shape_disabled` and `area_set_monitorable`. Volleys write
  both through `write_shape_disabled` / `write_monitorable`
  (`core/physics_flush2d.hpp`): inside the flush they mark the volley and
  the factory applies the whole state right after it (next sweep start, or a
  deferred call while paused), before the physics step. Flush detection: in
  a physics frame whose SceneTree `physics_frame` has not fired yet (each
  factory records it); the factory sweep never defers (`sweep_depth`). A
  bullet taken out inside the flush keeps its shape until it ends, so the
  monitor callbacks drop records of disabled bullets. Pinned by
  `integration/test_physics_flush_contract`.
- **One folder, builds for several targets.** Objects are named after their build
  (`x.linux.template_debug.x86_64.os`, `x.web.template_release.wasm32.nothreads.os`; `SConstruct`),
  so they stay when the target changes. godot-cpp's generated headers are not: one `gen/`, with the
  sizes of the width it was generated for (a text is 8 bytes on 64 bit, 4 on web, arm32, x86_32),
  kept for the next build whatever its width. A web library built after a Linux one then crashed in
  the first list of texts ("memory access out of bounds"). `fit_bindings_to_target`
  (`tools/scons_build_helpers.py`, every scons run) puts the bindings of the other width aside in
  `gen/godot-cpp-64` or `-32`, with their objects, and the fitting ones back: Linux, web, Linux, web
  compiles nothing twice.
