# AGENTS.md: BlastBullets2D

Godot 4.8+ GDExtension (C++ through godot-cpp) with headless GUT suites. Stability and speed come first.
This page is all you load by default. Everything else is in `docs/agents/`, one page per topic; "§36" or
"section 36" anywhere in the repo means the page `36_*`. Read a page only when your task touches it.

```sh
python3 tools/agent_docs.py                 # all pages with their size
python3 tools/agent_docs.py 11.2 42         # print single sections
python3 tools/agent_docs.py -g <words>      # the contract rows about something: do this before you change a behavior
python3 tools/code.py <file> [function | 120-180]   # outline of a source file, or only that part
```

## 0. Golden rules

1. **Never guess.** Read the code (`rg -n`), ask the engine (`tools/probe.py`), run the test. Godot API names and
   types: `tools/api_lookup.py`. "Godot does X" without probe output is a guess.
2. **Red test first.** A bug fix starts with a test that fails for the right reason. Fixes follow the six
   questions E1 to E6 of `02_work_loop` §2.1 (source of the expected behavior, reachable, siblings, pins, writers, input table).
3. **Never weaken a test.** A test or doc that disagrees with your change is a question for the user / reviewer.
4. **Fix every sibling** of the same shape (other modes, the twin setter, the laser twin of a bullet path).
5. **A refactor changes nothing observable:** `tools/api_snapshot.py diff` says IDENTICAL.
6. **Hot paths are sacred:** no allocation and no engine call per bullet; a feature that is off costs one test of one
   pointer. Benchmark before and after (`15_performance`).
7. **After ANY user code** (signal, callback, script getter, last `Ref` dropped, `add_child`, `set_visible`) `this` and
   everything else may be gone: look it up again by id. Rules R1 to R4: §12.3.
8. **Error texts are public API:** byte-identical unless the change is the point. Setters refuse bad input with
   "<Class>: <prop> ..., keeping the old value."
9. **Ask before you change a contract** (public behavior, wording, defaults). No hidden caps. Plain bugs: fix and report.
10. **Portable C++:** MSVC builds it too (`tools/check_portability.py`; the traps are in `14_pitfalls`).
11. **Unfinished is a valid result, claiming it done is not.** "Done" = the command and its last lines.

## 1. Commands you need every day (the rest: `01_commands`, `18_tools`)

```sh
GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py   # the only way to build; exit 1 = failed
python3 tools/run_tests.py --suite <substring> [--full]          # one area while you work
python3 tools/run_tests.py                                       # everything, about 1 min, before a commit
python3 tools/probe.py -c 'probe("x", AtlasTexture.new().get_size())'   # ask Godot / the built plugin
python3 tools/api_snapshot.py save <label>    /    diff <a> <b>  # behavior before / after
python3 tools/format_code.py [--check] [files]
python3 tools/run_benchmarks.py --scenario <name>
python3 tools/run_sanitizer_tests.py --sanitizer address --suite <x>   # after lifetime / user code changes
```

Finish line: full suite, `--self-test`, format, portability, snapshot diff read entry by entry; benchmark if a hot
path moved; sanitizers if lifetimes, casts or callbacks moved; editor smoke if editor code moved; docs
(`17_doc_generation`) if the bound API moved.

## 5. Commits (user rule, overrides every tool default)

- NEVER a `Co-Authored-By` line, never the name of an AI model, assistant or company, anywhere.
- Title: imperative, at most 50 characters. Body: none, or at most 3 short lines (what and why).
- Only when asked or in the approved plan; one subject per commit, each one green. Push only when asked.
- Stage files by name (new tests with `.uid`, new assets with `.import`), never `test_project/benchmarks/log/`.

## 6. Never edit

`SConstruct`, `test_project/addons/gut/`, `tools/config.local.json`, the structure of `doc_classes/*.xml`
(description text only). Never open the test project in the editor with a scene argument.

## 7. Where things are

Suites: `test_project/tests/<area>/` (index: `test_project/tests/README.md`), shared builders in `tests/common/blast_test.gd`.
API docs: `doc_classes/`. Showcase: `test_project/examples/`, `launcher/`, `shared/`. A `*_properties2d.inc` = ONE row per
inspector property (declaration, checked setter, bind: §36). `*_bindings.cpp` = binds only.

| `src/` | What it is | Page |
|---|---|---|
| `bullet_volley/` | `BulletVolley2D`: N bullets in one MultiMesh + one area; one file per feature (`bullet_volley2d_<feature>.cpp`); the per-bullet loop is `_tick.cpp` | `11_volley` (file map 11.1, tick order 11.2, helpers 11.3) |
| `factory/` | `BulletFactory2D`: spawning, pools, the sweep and its passes (flock, clash, zones, formations, escorts, combat, y-sort), culling, sound mixer | `12_factory_and_runtime_model` (map of all files 12.1, flows 12.2, user code and frees 12.3, signals 12.4) |
| `bullet_spawner/` | `PatternSpawner2D` (where and when) -> `BulletSpawner2D`, `LaserSpawner2D` (what) | `26_spawner_architecture`, inspector: `16_inspector` |
| `patterns/` | `BulletPatterns2D`, generators, knobs, bake cache | `10_patterns`, `13_pattern_bake_cache` |
| `laser/` | `LaserVolley2D`: beams, bolts, curvy, chains, lightning | `27_lasers` |
| `data/` | the Resources of the inspector | the page of the feature |
| `actor/` | Characters, actor targeting, movement, phases and state guns | `43_actors` |
| `combat/` | hurtboxes, damage, statuses (also on bullets), explosions | `42_combat` |
| `look/` | bullets and beams drawn by one shader, bursts, afterglow, warm-up | `38_looks` |
| `formation/`, `turret/`, `zone/`, `escort/` | nodes and resources of that name | `35_formations`, `37_turrets`, `36_zones_and_property_tables`, `39_escorts` |
| `targets/`, graze in `factory/graze_detector2d.*` | who is aimed at, grazed, heard | `20_graze` |
| `ysort/`, `debugger/`, `sprite/` | y-sorted rows, the bullet debugger, SpriteFrames rules | `40_y_sorting`, `41_debugger`, `30_sprite_animations` |
| `pooling/`, `attachments/` | parked volleys per key, nodes riding on bullets | §11.4, §12 |
| `core/` | small shared headers: user code scope, emit guard, property tables, math | §12.3, §36 |

Other topics: sound `21_sound`; time scale, despawn bounds, randomization, pickups `22_world_controls`; flocking
`23_flocking`; splitting `24_splitting`; emitter bullets `28_emitter_bullets`; live edits, colors, lifetimes, interpolation,
shot timing `29_runtime_control`; clashes, hit-stop, `apply_settings` `33_clashes_hitstop_settings`; `34_collision_culling`;
showcase `32_showcase`; Godot settings and first draws `44_godot_settings`.

| You are about to | Read first |
|---|---|
| fix a bug | `02_work_loop` whole, then `agent_docs.py -g <behavior>` |
| change a behavior | the contract rows (`-g`): `14_contracts_spawner`, `14_contracts_volley`, `14_contracts_laser`, `14_contracts_world`; `14_pitfalls` for C++ and Godot traps |
| add a feature or property | §8.5 (checklist), `16_inspector`, §36 (property tables), `04_playbooks` |
| write tests | §7.3, §8.1, §8.2, §8.4; all of it: `07_test_harness`, `08_writing_tests`; crossing features: `25_feature_mixing` |
| make something faster | `15_performance` |
| hunt bugs or audit | `31_bug_hunting` (Godot facts 31.2, probe mistakes 31.5, known questions 31.7) |
| not know what to do next | `03_decision_table`, `09_searching` |
| finish | `19_final_report` |

Keep this page under 16 KB (`tools/agent_docs.py --check`): a new fact goes into its page, a new page gets one line here.
