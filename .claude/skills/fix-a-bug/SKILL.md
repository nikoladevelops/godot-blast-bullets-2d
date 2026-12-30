---
name: fix-a-bug
description: Fix a BlastBullets2D bug the proven way (probe, red test, fix, green, snapshot diff, mutation check, E1-E6). Use for any bug report, crash, wrong behavior, unexpected error text or failing suite in the plugin.
---

# Fix a bug in BlastBullets2D

`docs/agents/02_work_loop.md` (§2, §2.1) holds the full rules; this is the order. Every step ends in output you paste.

1. Reproduce through the public API: `python3 tools/probe.py snippet.gd` (a BlastTest body).
   Read every line, including the errors and warnings listed after it.
2. Find the cause: `rg -n "<name or error text>" src/`; read the whole function and its callers.
3. Answer E1-E6 (§2.1). E1 from Godot's own output, a test, `doc_classes/` or a §14 row.
   E4: `rg` several fragments of every message you touch in `test_project/tests`. A pin that
   disagrees: STOP and ask (§0.13). Check §31.7: is it already an open question?
4. `GODOTPP_NONINTERACTIVE=1 python3 tools/compile_debug_build.py` then
   `python3 tools/api_snapshot.py save before`.
5. Red test in the area's suite; `python3 tools/run_tests.py --suite <file> --full` FAILS on your assert.
6. Smallest fix; build ("Compilation finished successfully"); the suite passes;
   `python3 tools/api_snapshot.py save after && python3 tools/api_snapshot.py diff before after`
   shows ONLY the intended entries.
7. Siblings (E3): fix every branch / mode / setter / laser twin with the same shape.
8. Mutation check (§8.3). Hot path? `python3 tools/run_benchmarks.py --scenario <x>` before and after.
9. Finish (§0.10): full suite, `--self-test`, `python3 tools/format_code.py --check`,
   `python3 tools/check_portability.py`, plus sanitizers/editor smoke when §0.10 says so.
   Report per §19. Commit only when asked (§5: no AI mentions, title <= 50 chars).
