# 19. Final report template

End every task with:
1. What changed (per area), with the commits.
2. Bugs found and fixed, each with the test that pins it, as one row per
   fix: `commit | E1 source | E2 reproduction | E3 siblings checked |
   E4 pins checked | E5/E6 notes` (§2.1). A refuted claim gets the output that
   refutes it.
3. Verification: suite (`ALL n TEST FILES PASSED`), `--self-test`, format
   check, snapshot diff (IDENTICAL or the listed intended deltas), benchmark
   gate + the notable deltas.
4. Big-O of the touched paths (per tick, per spawn, per call).
5. A ratings table (stability, performance, code clarity, test coverage,
   docs) with one line of justification each.
6. Open questions for the user (contract changes you did NOT make).
