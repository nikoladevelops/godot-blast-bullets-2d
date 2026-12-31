# 18. tools/ catalog

- Editor and agent helpers (shared with the Godot++ template): `editor_configs.py`
  (+ `editor_tasks.json`: this repo's button list), `api_lookup.py`, `run_godot.py`,
  `link_godot.py`.
- Reading: `agent_docs.py` (prints single pages or sections of `docs/agents/`, `-g` = contract rows by word, `--check` keeps `AGENTS.md` short), `code.py` (outline or single functions of a source file: never load a whole one).
- `setup.py`: interactive menu (Godot paths/versions, project folder,
  rename, icons, docs, builds, profiles, LTO, export zip, tutorials).
- Versions: `godot_versions.py` (THE table, shared with the template: per Godot minor version the
  Emscripten of the official web templates (build-containers `Dockerfile.web`: 4.5 4.0.10, 4.6/4.7
  4.0.20, 4.8 6.0.12; NOT godot's `web_builds.yml` EM_VERSION, which is its CI), the Android NDK /
  SDK / build-tools and JDK of Godot's Android templates (`config.gradle`: 4.5 r28b, 4.6+ r29), the
  macOS / iOS minimums and the GUT release; sources in its docstring). `build-plugin.yml` reads it
  (`--github-output`), `apple_helpers.py`, `emscripten_versions.py` (emsdk lookup) and
  `change_godot_target_version.py` (prints the new target's row) too. A new Godot = one row
  (in both repos) + `python3 setup.py versions --readme`.
- Web: `compile_web_build.py` (refuses a mismatched emcc, `emscripten_versions.py`). The
  build uses the row of `config.json`'s Godot (4.5: the minimum): measured 2026-12-07, the
  4.0.10 release `.wasm` (threads on and off) loads and fires in headless Firefox under the
  official 4.7.2 (Emscripten 4.0.20) and 4.8-rc2 (6.0.12) web templates.
- Build: `compile_debug_build.py` / `compile_release_build.py` (both write
  the build stamp on success) / `clean_build.py` / `select_build_profile.py`
  / `edit_build_profile.py` / `change_lto_mode.py` / `toggle_editor_target.py`
  / `toggle_debug_symbols.py` / `toggle_reloadable.py`.
- Fast build (`fast_build.py`, used by `compile_debug_build.py`): on Linux with `clang++` and `ld.lld` the DEBUG
  build is made by Clang with precompiled headers (`tools/pch/*.hpp`; a source gets one only when it includes
  the header's own project files anyway, so nothing rebuilds for a header it does not include). CI, release, sanitizers
  and `GODOTPP_COMPILER=gcc` use the platform's compiler; nothing installed = as before. `.build_stamp` names the
  compiler; `run_benchmarks.py --gate / --update-baseline` refuse a Clang library (it is 10 to 25 % faster).
  `compile_commands.json` always lists the plain GCC commands.
- Shared cache: every checkout of a computer uses one SCons cache (`~/.cache/godotpp-scons`, 6 GB, the longest unused go
  first; `GODOTPP_CACHE=off`, `GODOTPP_CACHE_GB`). Objects are found by content, never by time or folder: another
  branch, target, profile or checkout seen before is retrieved. Nothing changed at all = no SCons start (0.1 s,
  `gen/.last_build.json`). `check_stale_builds.py` proves it. Sanitizer libraries: the same by content, 6 of each.
- The compilers must agree: two random rolls (or any two calls with effects) in ONE expression run in an order each
  compiler picks (a seeded wandering actor went elsewhere on macOS / Android / web until 2026-12-31): two statements.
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
  under `test_project/test_results/sanitizers/`, swapped in for the installed
  library and always restored; ASan is preloaded with a shim that drops
  Godot's RTLD_DEEPBIND; leak gate off: a sanitizer runtime makes every file
  report Orphan StringNames; wall-clock budgets scale through
  `BLAST_TIME_BUDGET_SCALE` / `BlastTest.time_budget_ms`). Killed midway it
  cannot restore: the installed library stays instrumented (`nm -D -u <lib> |
  grep __asan`); copy `test_results/sanitizers/<name>/original.so` back. Under
  ASan 6 jobs take ~6 GB: pass `--jobs 6`, and run nothing big next to it.
- Showcase (`tools/showcase/`): `run.sh <out> <frame> <keys> <scenes...>` runs scenes in a real window and builds a contact sheet (`shot.gd`: screenshots at physics frames, held keys, an optional driver script with `step(tree, scene, frame)`; drivers in `drivers/`, `abuse.gd` restarts and changes scenes mid-fight); `check.sh [scenes]` verifies every property name written in a `.tscn` (`check_scenes.gd`: an unknown property in a hand-written scene is silent in Godot); A `--script` path is resolved against the PROJECT: pass an absolute path.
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
- Shared with the Godot++ template, byte for byte (fix both): `SConstruct`,
  `scons_build_helpers.py`, `apple_helpers.py`, `check_release_package.py`, `ci_build.py` (CI
  builds: a summary instead of every compile line, the error lines and the full log artifact on
  failure, the SCons cache pruned to the files the build used, one cache per target and branch;
  `godot_versions.py`, `load_check.py` + `runtime_check/` + `export_templates.py` (the load check:
  `PluginLoadCheck_blastbullets2d` in `register_types.cpp` prints "Plugin successfully loaded on
  <OS>, <arch>, Godot <version>: blastbullets2d" in CI or with `-- --godotpp-load-check`; internal,
  no doc page), `.github/scripts/install_godot.py` + `godot_matrix.py` + `check_build.py`, and
  `.github/workflows/build-plugin.yml` (the runtime check runs in EVERY build job, never
  optional: the library the job built is exported for exactly its platform and architecture in a
  fresh project and run, on each Godot version `godot_matrix.py` picks: Linux x86_64 (+ xvfb
  window) / x86_32 / arm64 / arm32 (qemu-user), Windows x86_64 / x86_32 / arm64 (built natively on
  `windows-11-arm`), macOS arm64 + x86_64 (Rosetta), web in headless Chromium, each Android ABI in
  an emulator (arm32 and x86 on API 30: the x86_64 images of API 31+ have no 32-bit ABIs), iOS
  through xcodebuild; merge and release need every build job);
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
