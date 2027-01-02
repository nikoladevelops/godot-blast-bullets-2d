# 18. tools/ catalog

- Editor and agent helpers (shared with the Godot++ template): `editor_configs.py`
  (+ `editor_tasks.json`: this repo's button list), `api_lookup.py`, `run_godot.py`,
  `link_godot.py`.
- Reading: `agent_docs.py` (prints single pages or sections of `docs/agents/`, `-g` = contract rows by word, `--check` keeps `AGENTS.md` short), `code.py` (outline or single functions of a source file: never load a whole one).
- `new_names.py <old tag> [--readme]`: names the new version adds to the classes games extend (their own `damage`
  is a parse error then); rewrites the folded list in the README's upgrade chapter. Run it after every new property.
- `setup.py`: interactive menu (Godot paths/versions, project folder,
  rename, icons, docs, builds, profiles, LTO, export zip, tutorials).
- Godot 4.8 is the minimum for BlastBullets2D 5.0.0. The godot-cpp submodule
  pins 7d69bf21 (4.8-stable). When changing the target, update the API file and
  version in `tools/config.json`, the manifest minimum, the setup menu floor,
  the CI version selector and `tools/godot_versions.py`. Regenerate the build
  profile against the selected API (`edit_build_profile.py --update`). Run `python3 setup.py versions --readme`.
- `godot_versions.py` supplies Web Emscripten, Android NDK, SDK, build-tools,
  JDK, Apple minimums and GUT versions. `compile_web_build.py` requires the
  exact Emscripten used by the official templates (6.0.12 for 4.8).
- Build: `compile_debug_build.py` / `compile_release_build.py` (both write
  the build stamp on success) / `clean_build.py` / `select_build_profile.py`
  / `edit_build_profile.py` / `change_lto_mode.py` / `toggle_editor_target.py`
  / `toggle_debug_symbols.py` / `toggle_reloadable.py`.
- Fast build (`fast_build.py`, used by `compile_debug_build.py`): on Linux with `clang++` and `ld.lld` the DEBUG
  build is made by Clang with precompiled headers: `gen/pch/common.hpp`, written from what the sources include, and
  `tools/pch/volley.hpp` (a change of `bullet_volley2d.hpp`: 115 instead of 282 CPU seconds). A source gets one only when it
  includes the header's own project files anyway, so nothing rebuilds for a header it does not include). CI, release, sanitizers
  and `GODOTPP_COMPILER=gcc` use the platform's compiler; nothing installed = as before. `.build_stamp` names the
  compiler; `run_benchmarks.py --gate / --update-baseline` refuse a Clang library (it is 10 to 25 % faster).
  `compile_commands.json` always lists the plain GCC commands. `GODOTPP_ALWAYS_BUILD=yes`: no "nothing changed".
- `fast_build.py`, `test_map.py` and their tests are the same files in the template Godot++: change both. What differs
  stands in the marked block of `test_map.py`.
- `edit_build_profile.py --check / --update`: the selected profile lists the classes `src/` and godot-cpp include, their
  bases, and the classes in the signature of every method the code calls (godot-cpp drops a method when one is missing:
  `Font.draw_string` needs `TextServer`). "No member named ..." after a new call: `--update`.
- `gate.py`: the finish line in one command, steps side by side, logs in `test_project/test_results/gate/`. Proven by content, not
  skipped: portability compiles the sources whose text, includes, command or compiler changed; the self-test runs when the
  runner, the shared test scripts, GUT or Godot are not those it was green with. `GODOTPP_CACHE=off`: all of it.
- `$GODOTPP_JOBS`: how many processes each tool may start (a queue that shares the computer out sets it).
- Shared cache: every checkout of a computer uses one SCons cache (`~/.cache/godotpp-scons`, 6 GB, the longest unused go
  first; `GODOTPP_CACHE=off`, `GODOTPP_CACHE_GB`). Objects are found by content, never by time or folder: another
  branch, target, profile or checkout seen before is retrieved. Nothing changed at all = no SCons start (0.1 s,
  `gen/.last_build.json`). `check_stale_builds.py` proves it. Sanitizer libraries: the same by content, 6 of each.
- `#define PROPERTY_TABLE "x.inc"` + `#include PROPERTY_TABLE`: SCons does not follow such an include by itself, a change
  of only the `.inc` rebuilt nothing (12-26 to 12-31). `follow_files_named_by_macros()` (`fast_build.py`) teaches it for
  every build: the define must name the file in quotes with a header-like suffix.
- The compilers must agree: two random rolls (or any two calls with effects) in ONE expression run in an order each
  compiler picks (a seeded wandering actor went elsewhere on macOS / Android / web until 2026-12-31): two statements.
- `readme_links.py`: the README of a package gets absolute links (blob / raw of the tag, else main); CI and both exporters call it,
  `check_release_package.py` refuses a relative one.
- `showcase/frame_watch.py <scene ...> [--rate 165] [--play person|rude | --driver x.gd]`: plays a scene of any project
  in an off-screen window and finds flicker, jumps, stutter, flashes, black / magenta areas, cut text, frames over 25 ms
  and growth by itself (`report.txt`, `sheet.png` with the three frames around a hit). `--self-test` = planted faults.
  A hit is a question: teleports and blinking are meant.
- `showcase/refresh_rates.py [scenes] [--rates 60,30,144,1000] [--speed 3] [--no-interpolation]` (30 s): every example must be the
  same fight, tick by tick, at every refresh rate. DIFFERENT = something of the game runs per picture (`_process`, a Timer or
  a Tween without its physics mode: what decides a fight belongs into the physics step). CHANCE = a pattern without a seed.
- `showcase/physics_thread.sh`: turret, laser and collision culling in a project whose 2D physics runs on its own thread
  (right answers, the same hits with and without culling, no engine error).
- `run_sanitizer_tests.py --sanitizer thread --suite <x>` (never part of `all`): data races, with physics and rendering on
  threads of their own. Suites that step the factory by hand fail there (Godot refuses the space outside of the step):
  read only the reports. A stack that only goes through the plugin into Godot is Godot's own lock-free queue (not
  instrumented, 35 such reports on 2027-01-01): a race is ours when the top frame of an access is. Except for a write to a
  packed array Godot copied before (`batch_buffer`, ghosts, trails): copy on write keeps that right as long as `ptrw()` is
  asked for again after every hand-over, so look at where the pointer comes from.
- Verification: `run_tests.py`, `run_release_tests.py` (builds template_release, swaps it in for the
  installed debug library, runs the suites, always restores it; restores compile_commands.json),
  `lint_tests.py`, `api_snapshot.py` (§7.4),
  `probe.py` (a GDScript snippet as a BlastTest body against the built
  plugin; `probe(label, value)` lines stream to
  `test_project/test_results/probe_output.txt`, the errors it caused are
  listed, the probe suite is always deleted; §2.2),
  `check_portability.py` (GCC -Wpedantic -Wnarrowing syntax pass over every
  src TU, std:: names without their own header include, non-ASCII literals
  outside String::utf8: the Windows-only failures, caught on Linux),
  `test_inventory.py` (save/diff every test name with its assert count:
  proves a suite merge or helper move lost nothing; §8.8),
  `format_code.py`, `run_benchmarks.py`, `compare_nodes_vs_plugin.gd` (the
  README's node-per-bullet comparison: `godot --headless --fixed-fps 60 --path
  test_project --script ../tools/compare_nodes_vs_plugin.gd -- <nodes|plugin> <n>`;
  keep the README table in step when it changes), `run_editor_smoke.py` (headless
  editor + @tool probes in `test_project/tests/editor_smoke/`, run on a
  throwaway COPY of the project; probes act only with `--blast-editor-smoke`),
  `run_sanitizer_tests.py` (ASan / UBSan objects from compile_commands.json
  under `test_project/test_results/sanitizers/`, run in a view of the checkout made of links, so the installed library
  is never touched and both run at once when 7 GB are free; objects are reused by content; ASan is preloaded with a shim that drops
  Godot's RTLD_DEEPBIND; leak gate off: a sanitizer runtime makes every file
  report Orphan StringNames; wall-clock budgets scale through
  `BLAST_TIME_BUDGET_SCALE` / `BlastTest.time_budget_ms`). Under
  ASan 6 jobs take ~6 GB: pass `--jobs 6`, and run nothing big next to it.
- Showcase (`tools/showcase/`): `run.sh <out> <frame> <keys> <scenes...>` runs scenes in a real window and builds a contact sheet (`shot.gd`: screenshots at physics frames, held keys, an optional driver script with `step(tree, scene, frame)`; drivers in `drivers/`, `abuse.gd` restarts and changes scenes mid-fight); `check.sh [scenes]` verifies every property name written in a `.tscn` (`check_scenes.gd`: an unknown property in a hand-written scene is silent in Godot); A `--script` path is resolved against the PROJECT: pass an absolute path.
- `tools/renderer_check.py run|compare|check|sheet <folder>` (and `speed`): every feature that draws something, once per renderer, HDR 2D setting and surrounding (`--only`, `--modes`; off-screen with gamescope), compared cell by cell with Forward+. Runs repeat byte for byte. Cells called "godot ..." are plain nodes: a difference they have too is Godot's. `check` says which rules are broken (colors like `modulate`, statuses that keep moving, no jump where their clock starts over, the same picture on every driver, every picture upright like its `Sprite2D` twin: that alone with `run --pages empty upright upright2` and `check --upright`, seconds). A new thing that is drawn needs a cell in `tools/showcase/renderers.gd`.
- `tools/showcase/renderer_memory.gd` draws looks, lasers, statuses, effects, zones and y-sorted rows in fresh worlds, then samples after teardown. Run in a real window, e.g.
  `gamescope --backend headless -W 1280 -H 720 -- godot --path test_project --audio-driver Dummy --fixed-fps 60 --disable-vsync --rendering-method forward_plus --script "$PWD/tools/showcase/renderer_memory.gd" -- 100`.
  Compare the `MEMORY,` CSV rows after caches settle. Counts are driver and device allocations (empty without a RenderingDevice, zero if tracking is unavailable). Vulkan tracking is opt-in via `--extra-gpu-memory-tracking`. Check it on an empty project first as some drivers crash on startup. Check the log for errors, RID leaks and `MEMORY DONE 100` too. Gamescope can exit successfully after a crash.
- `tools/web_suites.py <fresh-folder> [--chrome path] [--suite substring] [--timeout 180] [--resume]` runs GUT in headless software Chromium with the single-threaded Web release build from `bin/`. Each slice writes a console log and JSONL file. Resume only with unchanged sources and binaries. Release builds miss diagnostics captured on desktop, so keep running the native suites.
- `tools/device_check.py pictures|speed <folder> --on web web_threads android android_mobile windows windows_forward`:
  the same pages, or 2000 bullets, the first shot and a finger on the screen, in an EXPORTED game with the libraries of
  `bin/` (headless Chromium, `--gpu` for the real card; an emulator; Wine). The game posts its files to the tool. Then
  `renderer_check.py compare <folder>`. Screen sizes of an emulator: `adb shell wm size 480x800`, `wm density 240`; it
  needs `-gpu host` and an X display (`gamescope --backend headless -- emulator ...`). The pages an hour later take minutes.
  Traps: Vulkan of the emulator on the real card hung it twice (`-gpu host` for `android` only, `-gpu swiftshader` for
  `android_mobile`). A MinGW library needs `-Wl,--no-gc-sections` (godot-cpp's flag drops the registration of the engine
  classes: "Cannot find instance binding callbacks") and no `lib` in front of the
  file name (the manifest has none: the export then only warns "No library found"). Under Wine every page is right in both
  renderers. A run with missing polygons, plain Godot nodes too, was a graphics chip in trouble after a hang: restart first.
- Extra projects: `sync_project_folders.py` copies the built addon into every
  `extraProjectFolders` entry of `config.json` after each successful build
  (missing or non-Godot folders are skipped with one line); `manage_extra_folders.py`
  (setup.py menu) edits the list.
- Config: `select_godot_path.py`, `select_godot_project.py`,
  `change_godot_target_version.py`, `update_godot_cpp.py`,
  `config_manager.py` + `config.json` (machine state), `paths.py`.
- Plugin: `renaming.py`, `update_icons.py` (copies `icons/*.svg`, named exactly like the class,
  into the addon and writes the `[icons]` block of the .gdextension; it clears only those icons'
  import cache: re-import the project afterwards), `update_shaders.py` (writes
  `shaders/status_surface.gdshaderinc` from the built plugin; every build copies `shaders/` into
  the addon, every package ships it), `export_plugin.py`,
  `check_release_package.py` (the release workflow runs it on `addons/<name>` before zipping:
  every manifest path present, `reloadable = false`, no `template_debug`, no build leftovers, and
  every binary READ: architecture = its name, 64-bit Android 16 KB pages, macOS universal, Apple
  `@rpath` install names, macOS / iOS minimums of the manifest's Godot, iOS `MinimumOSVersion`,
  web side modules). Facts it caught (2026-12-07): the Linux arm32 build was arm64 (godot-cpp adds
  no arm32 flags: `scons_build_helpers.py` now cross compiles with `arm-linux-gnueabihf-`), the
  macOS build needed macOS 26 (the runner's SDK: `apple_helpers.py` `APPLE_MIN_FOR_GODOT` sets
  `macos_deployment_target` / `ios_min_version` from config.json's Godot), the iOS framework kept a
  relative install name (Godot's iOS export embeds a `.framework` as is, so dyld could not find it),
  `generate_xml_docs.py`, `gdextension_file_helper.py` (its target-project sync never creates a
  missing project: `tools/config.json` holds a developer's machine path, which a CI runner lacks), `apple_helpers.py`,
  `git_helpers.py`, `scons_helpers.py` + `scons_build_helpers.py`,
  `tutorials.py`.
- CI starts in `.github/workflows/tests.yml`. `godot_matrix.py` picks the newest
  release of the target's Godot and the newest stable one (today both are 4.8). `ci.py` lists the jobs for what the
  `.gdextension` lists: a push or pull request builds the 4 libraries with suites (scope `native`), a tag or `all` every
  platform with debug and release: 32 libraries in 19 jobs. Both modes share one job, except where the suites run: measured
  12-31, the slowest job is Linux debug (11 min), two builds in one job stay at about 9. The table fails for a library
  that never reported, failed on one Godot version or was not handed on for the zip.
  `check_build.py` exports each built library with `tools/load_check.py`.
  `runtime_check/checks.txt` lists required gameplay results. The generic
  bootstrap calls the plugin before loading its scene, so a missing library
  still gives a diagnostic. The exported game must reach GODOTPP_CHECK_DONE.
  A pixel check reads ONE picture: a loop until it is right also passes on a chip that draws wrong now and then.
  Web runs in Chromium, Android boots one emulator per ABI for both modes,
  macOS checks both slices, and iOS builds a device app and runs a separate
  Simulator export (x86_64 on an Intel Mac: Godot's `libgodot.a` has no arm64 Simulator objects, and its AccessKit no x86_64 ones,
  godotengine/godot#126450: `ios_check.py` links stand-ins and the check game has accessibility off;
  Godot on iOS prints to the system log only, which the check streams). The summary distinguishes link-only and headless checks.
  `build-plugin.yml` verifies the tested release files by SHA-256 before packaging.
  `.github/workflows/retry-unstarted-jobs.yml` re-runs a run whose every failed job GitHub never
  started ("not acquired by Runner", no free macOS runner), twice at most, never a real failure),
  `export_test_project.py` (the test project zip: git-tracked files minus
  `tools/test_project_zip_exclude.txt` (suites, GUT, benchmarks, snapshots), the packaged addon in
  `addons/blastbullets2d/`, README + LICENSE; excluded editor plugins leave `project.godot`; a
  `res://` reference to a missing file fails the export; CI artifact `test_project_unzip_me`).
  `build-plugin.yml` also publishes a GitHub release: push a `v*` tag (draft) or set the `release_tag` input; both zips are attached. `threads` defaults to `yes` like godot-cpp (until 2026-12-07 it was `no`: every desktop build
  compiled godot-cpp without `THREADS_ENABLED`, its `Mutex` a no-op; snapshot IDENTICAL after the
  switch, the plugin itself takes no locks). SConstruct refuses a config.json `godotVersion` that
  disagrees with the manifest's `compatibility_minimum`. Apple framework assembly is `NoCache`: a
  cache hit skipped deleting the temp `.dylib`, which then shipped (caught by the package check).
