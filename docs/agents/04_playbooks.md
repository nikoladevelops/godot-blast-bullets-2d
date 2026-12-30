# 4. Playbooks

### 4.1 Fix a bug
1. Reproduce: smallest script or test that shows it (`tools/probe.py`),
   through the public API (§2.1 E2).
2. Find the cause in code; cite `file:line`. Look for siblings: the same
   mistake is often copied (e.g. velocity composed without the fall speed
   appeared in 8 setters) (§2.1 E3).
3. Answer E1, E4, E5 and E6 of §2.1 BEFORE writing the fix. If E1 has no
   source or E4 finds a pin that disagrees: ask the user.
4. Red test in the area's suite (assert the documented behavior, exact
   texts). Run: it fails for the right reason. When the expected behavior
   is Godot's, the test compares against Godot's own API, not a literal you
   derived.
5. Minimal fix; rebuild; the test passes; the full suite passes.
6. Snapshot diff: only the intended entries changed.
7. Commit: `Fix <thing>` + one line of why. Record the E1-E6 row for §19.

### 4.2 Pure refactor (behavior must not change)
1. `save before` on the current build.
2. Change one thing (e.g. extract a helper); keep every expression, cast and
   operation order: float results must stay bit-identical (`a/2.0f` and
   `a*0.5f` are equal; `0.0` vs `-0.0` after `x*0` is NOT; `Vector2(r(), r())`
   has unspecified evaluation order; `Transform2D(rot, pos)` + `set_scale`
   differs from the 4-argument constructor).
3. Build, `save after`, `diff before after` → `IDENTICAL`; run the area's
   suites; benchmark if the hot path moved.
4. The snapshot only covers what it exercises: if your refactor touches a
   path it does not reach (check by breaking it on purpose), add a snapshot
   section first and re-baseline at the OLD code: `git checkout <old> -- src/`,
   build, `save base`, `git checkout HEAD -- src/`, build.

### 4.3 Add or change a volley feature / property
Read §11 first. Then the checklist in §8.5. Per-bullet state lives in
parallel arrays sized per volley; if your array must reset on a new life,
add it where the others of its feature reset (bounce arrays: ONE list in
`visit_bounce_ledger`; rotation arrays: `visit_rotation_trio`). Per-bullet
work in the tick goes into the matching stage of `move_bullets` (§11.2).

### 4.4 Patterns: add a knob, a generator argument or a shape
See §10. A new knob = one table row; a new generator argument = one
signature row + a Params field (append at the END: positional GDScript calls
must keep working); a new shape = registry row + Params struct + signature
entry + `generate_<shape>2d` + dispatch + track case.

### 4.5 Performance change
`run_benchmarks.py --scenario <x>` before, change, rebuild, after; repeat a
surprising result. A/B against an old commit: §15.2. Never update the
baseline unless the change is accepted (say so in the commit).

### 4.6 Documentation
Bound API change → §17. Description text only → edit `doc_classes/*.xml`
directly (BBCode, escape `<` `>`), rebuild, regenerate: the diff must be
empty apart from escaping.

### 4.7 Formatting
`python3 tools/format_code.py <files or dirs>` after editing C++.
`--check` must pass before you finish. X-macro tables (`*.inc`) are not
formatted (rows are aligned by hand). Formatting-only commits go into
`.git-blame-ignore-revs` (`git config blame.ignoreRevsFile .git-blame-ignore-revs`).
