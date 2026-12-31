# 1. Commands

```sh
GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py   # build (exit 1 = failed; never raw scons). Fast build + shared cache: section 18, "Build"
GODOTPP_COMPILER=gcc GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py   # the shipped compiler (benchmarks against the baseline, last gates)
python3 tools/edit_build_profile.py --check | --update           # the build profile = the classes the code needs (after a new godot_cpp include)
python3 tools/check_stale_builds.py                              # after a change of the build itself: no object may stay stale (~1 min)
python3 tools/run_tests.py                                       # every suite, ~25 s alone, leak-checked (--isolated: one process per file, ~50 s)
python3 tools/gate.py                                            # before a commit: all of build, import, suite, self-test, portability, format, docs, profile, tool tests; at most 13 lines (~30 s)
python3 tools/run_tests.py --changed                             # while you work: only the test files your changes can touch (unknown = all)
python3 tools/run_release_tests.py [--no-build] [run_tests args]  # the suites against the RELEASE (LTO) library a game ships (~2 min build)
python3 tools/compile_web_build.py [--threads yes|no] [--debug]     # bin/web/ with the Emscripten of the target Godot's web templates (finds ~/emsdk)
python3 tools/export_test_project.py                              # releases/<name>.zip -> releases/<name>_test_project.zip (CI does it too)
python3 tools/run_tests.py --suite <substring> --full            # one area, every failure message unclipped
python3 tools/run_tests.py --self-test                           # proves the harness still catches failures/leaks
python3 tools/probe.py -c 'probe("x", AtlasTexture.new().get_size())'  # ask the engine / the built plugin (§2.2); hangs still show progress
python3 tools/run_editor_smoke.py                                # headless EDITOR run of tests/editor_smoke/ (editor-only paths)
python3 tools/run_sanitizer_tests.py [--sanitizer address|undefined] [--suite <x>]  # suites under ASan + UBSan (both side by side, ~2.5 min; Linux/GCC)
python3 tools/api_snapshot.py save <label>                       # behavior snapshot (~10 s, §7.4)
python3 tools/api_snapshot.py diff <label_a> <label_b>           # must print IDENTICAL for a refactor
python3 tools/format_code.py [--check] [files or dirs]           # clang-format (repo .clang-format)
python3 tools/check_portability.py                               # what only MSVC / Clang reject (pedantic, narrowing, std includes, non-ASCII literals)
python3 tools/renderer_check.py run <dir> && python3 tools/renderer_check.py check <dir>   # the same picture on every renderer (off-screen window, §18); speed = ms per renderer
python3 tools/run_benchmarks.py [--scenario <name>] [--gate]     # performance (§15)
GODOTPP_NONINTERACTIVE=1 python3 tools/generate_xml_docs.py      # regenerate doc_classes (§17)
python3 tools/api_lookup.py Area2D --filter monitor               # the real Godot API (4.8 target), godot-cpp types + #include
python3 tools/editor_configs.py [--check]                          # rewrite the VS Code / Zed / Rider buttons from tools/editor_tasks.json
python3 setup.py versions [--godot 4.8] [--readme]                 # THE tool versions per Godot (Emscripten, NDK, JDK, Apple minimums, GUT); --readme rewrites the README table (CI checks it)
python3 tools/load_check.py [--export Linux] [--from-build bin]     # Godot loads the plugin in a fresh, empty project (editor + game, exports)
python3 tools/run_godot.py [--editor]                              # run the showcase / open the editor (prints the pid for a debugger)
python3 tools/link_godot.py                                        # .godot-bin/ = the selected Godot, for the editor debuggers
```

Editor buttons (generated, never edit by hand: CI checks them): VS Code
Ctrl+Shift+B picks "Build: Debug" / "Build: Debug With Debug Symbols (for
debugging)" / "Build: Release", F5 debugs "Godot Editor" / "Godot Game" (built
with symbols first); Zed Alt+Shift+T (tasks) and F4 (debugger); Rider's run
configurations (Run, or Debug on "Godot Editor" / "Godot Game"). The symbols
build sets `GODOTPP_DEBUG_SYMBOLS=yes` for that build only (tools/config.json is
untouched); the next plain debug build recompiles without them.
