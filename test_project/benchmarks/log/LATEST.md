# BlastBullets2D benchmark: latest run

- run: `2026-11-17T20-00-18Z` commit `47c9e9ea`
- machine: AMD Ryzen 7 8840HS w/ Radeon 780M Graphics (16 threads), Linux-7.3.4-1-cachyos-x86_64-with-glibc2.44
- godot: 4.7.2-stable (arch_linux), debug build: True, repeats: 5 (median)
- baseline: `47c9e9ea` (2026-11-17T19-57-20Z)

Times are milliseconds of CPU per frame (simulated time, `--fixed-fps 60`).
`frame` = step + engine; `step` = the scenario's own plugin calls (spawns...);
`engine` = physics server step + factory tick + drain + render; `tick` = factory physics tick only.

| scenario | frame p50 | frame p95 | frame p99 | frame max | step max | engine max | tick p50 | tick p99 | bullets | mem peak MB | objects +/- | vs baseline |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| spawner_override_shots | 1.922 | 2.099 | 3.165 | 4.325 | 3.360 | 2.389 | 0.321 | 0.656 | 3840 | 39.0 | +0 | frame p50 -1%, tick p50 -5% |

## Scenario extras

- **spawner_override_shots**: override_empty_us=25.055, override_knob_us=64.775, plain_us=16.285

## Scenarios

- **spawner_override_shots**: 40 spawners x shoot_once_with() per frame (empty / one-knob overrides)
