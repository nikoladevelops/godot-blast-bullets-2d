# 10. Pattern module (`src/patterns/`, class `BulletPatterns2D`)

### 10.1 File map

| File | Holds |
|---|---|
| `patterns_shapes.cpp` | direct-placement generators: grid, fan, spiral, line, aimed, rain, scatter, star polygon, multi/counter spiral (one `arm_spirals2d` core + `spiral_facing2d`), cross, wave, waterfall, lattice, corridor |
| `patterns_curves.cpp` | loop generators: ring, flower, ellipse, star, heart, rose, lissajous, circle (`dense_curve_loop2d` = dense sweep → even resample → fill outline) |
| `patterns_polygons.cpp` | rectangle, polygon, triangle, trapezoid, diamond; corner builders, `build_symmetric_polygon_loop`, `layout_polygon_corners2d`, `stack_at_marker2d` |
| `patterns_edges.cpp`, `patterns_polyline.cpp` | edge from points / image edges; polyline (and the spawner Path2D layout) |
| `pattern_layout2d.cpp` | the outline layout engine `layout_outline_slots` (On Outline / Layers / Fill Inside), resamplers, generator head checks (`pattern_check_amount`, `pattern_check_marker`, `pattern_check_corner_layout`, `danmaku_validate_head`), layer helpers |
| `pattern_preview_tracks2d.cpp` | `helper_sample_outline_*`: the curve each pattern's bullets sit on |
| `pattern_signatures2d.inc` | ONE row per argument of every `helper_generate_transforms_*` (§10.2) |
| `bullet_patterns2d_bindings.cpp` | the generated wrappers + every bind (one line each) |
| `bullet_patterns2d.hpp`, `pattern_params2d.hpp` | class + enums; the `<Shape>Params2D` structs (defaults = GDScript defaults) |
| `pattern_knobs2d.hpp`, `pattern_knob_table2d.inc`, `pattern_knob_checks2d.hpp` | spawner knobs, the knob table (§10.3), its value checks + shared array validators |
| `pattern_dispatch2d.cpp`, `pattern_track_dispatch2d.cpp` | per source: knobs → Params → `generate_<shape>2d`; knobs → preview track |
| `shape_burst2d.*` | `ShapeBurst2D`: turns every slot along its line from the pattern's middle and hands out its share of the speed (distance / farthest distance), so the pattern grows or shrinks as one shape |
| `pattern_gating2d.cpp`, `pattern_presets2d.cpp`, `pattern_registry2d.cpp` | inspector gating, presets, ONE registry table (ids, names, prefixes, capabilities; `get_shapes()`) |
| `pattern_generate2d.cpp` | `BulletPatterns2D.generate(shape, amount, marker, params)` (writes knobs by name through the same table and checks) |
| `pattern_bake_cache2d.*`, `pattern_pose2d.*` | the spawner bake cache (§13) |
| `pattern_debug2d.cpp` | outline debug inspectors used by tests |
| `patterns_internal.hpp`, `pattern_curves2d.hpp` | shared declarations and formulas used by a generator AND its track |

The module never touches the scene tree: the spawner resolves children /
aimed target / Path2D curve into `PatternInputs2D`
(`bullet_spawner2d_patterns.cpp`, `generate_raw_pattern`).

### 10.2 Generators and the signature table

Every generator is a native core `generate_<shape>2d(amount, marker, const
<Shape>Params2D &p)` returning `PatternSlots2D` (std::vector, no Variant per
bullet). Inside, inputs read as `p.<field>`; the function names itself once
and rejects input in a fixed order (`patterns_shapes.cpp`, grid):
```cpp
const char *caller = "helper_generate_transforms_grid";
PATTERN_REQUIRE(pattern_check_amount(caller, transforms_amount));       // "<caller>: transforms_amount must be between 0 and 20000." (the limit: §10.4)
PATTERN_REJECT_IF(!Math::is_finite(p.jitter) || p.jitter < 0.0, "jitter must be a finite number >= 0."); // pushes "<caller>: <tail>", returns {}
PATTERN_REQUIRE(pattern_check_marker(caller, marker_transform, false)); // finite marker (true = also invertible)
```
Shortcuts: `danmaku_validate_head(caller, amount, marker)` = amount + finite
invertible marker; `pattern_check_corner_layout(caller, p.corner,
p.outline.layer_layout)` = the six polygon corner checks in pinned order.
Check ORDER is part of the contract (only the first failing check reports).

`pattern_signatures2d.inc` describes the GDScript wrapper of each generator:
```
#define PATTERN_ARGS_heart(REQ, OPT) \
	OPT(real_t, size, 150.0, size) \
	OPT(real_t, base_rotation, 0.0, base_rotation) \
	OPT(bool, face_outward, true, face_outward) \
	OPT(real_t, facing_offset_degrees, 0.0, facing_offset_degrees) \
	PATTERN_OUTLINE_HEAD(REQ, OPT) \
	OPT(int, layer_layout, 1, outline.layer_layout)
PATTERN_GENERATOR(heart, HeartParams2D)
```
`REQ(type, name, field)` / `OPT(type, name, default_literal, field)`; field
is the Params path (`outline.`/`corner.` for the shared layout structs).
The table expands into the header declarations (with C++ defaults), the
wrapper bodies and the binds (D_METHOD names + DEFVALs). Rules: exact C++
types (enum types feed the doc's `enum=`, real_t vs double is visible);
defaults are LITERALS (never `Params{}.x`: real_t is float, so 0.3 would
become 0.30000001 in the bound default); new arguments go at the END of an
entry (positional calls); the Params struct default must match the row.

### 10.3 Spawner knobs (`pattern_knob_table2d.inc`)

ONE row per spawner "Patterns" property in inspector (and `.tscn`)
order, expanded into the spawner getters/setters (validation via
`pattern_knob_checks2d.hpp`, message "BulletSpawner2D: <knob> <text>,
keeping the old value."), their declarations and binds, and the by-name
writer of `generate()`. New knob = field in `PatternKnobs2D` + one
`PATTERN_KNOB` row. `PATTERN_PROPERTY` rows (node paths, arrays, enum-typed
Path2D knobs, spawner settings) keep hand-written accessors in
`bullet_spawner2d_pattern_properties.cpp`. The dispatch copies knobs into
Params; the shared layouts come from `outline_layout()` / `corner_layout()`.

New shape = registry row (next free id) + knobs + table rows + Params
struct + signature entry + `generate_<shape>2d` + a dispatch and a track
case; gating follows its prefix.

### 10.4 Invariants every generator keeps

Pinned by `spawner/test_spawner_pattern_counts.gd`,
`test_spawner_pattern_bake.gd`, `test_spawner_preview_coincidence.gd`,
`test_spawner_preview_track_coincidence.gd`, `patterns/test_patterns_gating.gd`,
`factory/test_factory_helper_edges.gd`:
1. Exactly `helper_bullets_amount` transforms (On Outline, Layers, Fill
   Inside; gaps redistribute, overflow shrinks spacing).
2. No two bullets closer than 0.5 px. Closed curves sweep exactly once
   (watch retraces: odd roses, shared-factor Lissajous, multi-revolution
   spirographs); self-crossing curves use `resample_loop_even_distinct`.
3. Pure function of its inputs (the bake cache relies on it; random
   patterns take a seed; seed 0 = a fresh seed from the clock, so tests and
   snapshots always set one).
4. The preview track draws the curve the bullets sit on, for EVERY source
   (dots within 1.5 px x pattern_scale). Formulas both sides need live in
   `patterns_internal.hpp` / `pattern_curves2d.hpp`.
5. Every bad input fails loud once with exact wording; amount errors read
   "<fn>: transforms_amount must be between 0 and 20000." for every shape
   generator (polyline keeps its pinned "must be in 0..20000."). The number
   is the developer-set limit `BulletPatterns2D.max_bullets_per_pattern`
   (project setting `blastbullets2d/patterns/max_bullets_per_pattern`,
   default 20000; `pattern_max_bullets()` in `pattern_inputs2d.hpp`, never a
   constant). The same limit bounds every volley (`validate_spawn_data_fields`:
   `spawn_volley`, the spawner's span path, `populate_bullets_pool`). Why 20000: a volley is ONE physics area with a shape per
   bullet and Godot's broadphase BVH hitches for seconds on thousands of
   clustered shapes and aborts the game past ~35k (measured on 4.7.2; spread
   out, 100k works). Several volleys stacked on one thin curve abort it too
   (three 20000-bullet rings of 150 px, 0.05 px apart, joining in one frame;
   ten 10000-bullet rings; a 96k spread-out stress runs fine): an engine limit
   no per-volley cap can prevent, documented on `set_max_bullets_per_pattern`.
   Tests reset the limit in `BlastTest.before_each`.
6. Fill Inside never searches forever: `fill_spacing_that_fits` answers an
   impossible `fill_margin` at once (`fill_margin_unreachable`), floors the
   refinement at `helper_outline_fill_min_spacing` (default 0.5, also at 1/1000
   of the shape so a scan stays ~1M cells) and tests cells through a segment
   grid. Taking it away brings back 20-100 s freezes (the editor preview runs it).
7. No knob makes a loop run longer than the bullets need: a count knob that
   sizes a loop (petals, points, vertices, gaps, grid cells) is bounded by
   `pattern_max_bullets()` (a `>= 1` check alone let 2e9 FAN petals freeze for
   6 s). Helpers over point clouds stay O(n log n): `outline_build_boundary`
   once sorted by insertion with `atan2` in the inner loop, and a Fill Inside
   flower of 20000 petals (17 silhouette points each) ran past the 10-minute test timeout.
   Pinned by `factory/test_factory_helper_edges.gd`; the extreme-knob sweep
   in §2.1 is how to check a new generator.

Not merged on purpose: the six arc-length resamplers (precision and
threshold differences change bits).
