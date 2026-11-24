# BlastBullets2D benchmark: latest run

- run: `2026-11-24T15-01-30Z` commit `aab9cc53`
- machine: AMD Ryzen 7 8840HS w/ Radeon 780M Graphics (16 threads), Linux-7.3.6-1-cachyos-x86_64-with-glibc2.44
- godot: 4.7.2-stable (arch_linux), debug build: True, repeats: 5 (median)
- baseline: `4332a1db` (2026-11-18T14-41-58Z)

Times are milliseconds of CPU per frame (simulated time, `--fixed-fps 60`).
`frame` = step + engine; `step` = the scenario's own plugin calls (spawns...);
`engine` = physics server step + factory tick + drain + render; `tick` = factory physics tick only.

| scenario | frame p50 | frame p95 | frame p99 | frame max | step max | engine max | tick p50 | tick p99 | bullets | mem peak MB | objects +/- | vs baseline |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|
| attachments_500 | 0.048 | 0.057 | 0.174 | 0.401 | 0.267 | 0.174 | 0.028 | 0.112 | 453 | 37.5 | +0 | frame p50 +0%, tick p50 +0% |
| bounce_box_2k | 0.122 | 0.134 | 0.143 | 0.154 | 0.001 | 0.154 | 0.056 | 0.067 | 2000 | 34.0 | +0 | frame p50 -1%, tick p50 -2% |
| ccd_fast_shots_2k | 1.712 | 12.439 | 13.224 | 14.571 | 2.967 | 14.570 | 1.443 | 12.359 | 2000 | 37.7 | +0 | frame p50 -4%, tick p50 -5% |
| clash_5k_bounce | 1.150 | 1.256 | 1.570 | 3.010 | 0.007 | 3.001 | 0.942 | 1.179 | 5000 | 35.4 | +0 | frame p50 -1%, tick p50 -1% |
| clash_laser_cut_2k | 0.490 | 1.104 | 4.804 | 6.495 | 4.108 | 2.387 | 0.406 | 1.411 | 1160 | 38.9 | +541 | frame p50 +0%, tick p50 +0% |
| cold_spawn_scaling | 0.004 | 0.005 | 0.005 | 0.005 | 0.001 | 0.004 | 0.000 | 0.001 | 0 | 55.4 | +0 | frame p50 +0%, tick p50 +0% |
| cold_volleys_in_physics | 1.230 | 1.786 | 3.770 | 5.427 | 0.005 | 5.422 | 0.082 | 0.485 | 1735 | 51.1 | -28200 | frame p50 +0%, tick p50 +1% |
| collision_storm | 0.694 | 1.088 | 1.132 | 2.373 | 0.119 | 2.309 | 0.193 | 0.337 | 1400 | 34.9 | +0 | frame p50 +2%, tick p50 +10% |
| colors_10k_flight | 0.577 | 0.626 | 0.655 | 2.292 | 0.002 | 2.292 | 0.276 | 0.317 | 10000 | 37.0 | +0 | frame p50 +1%, tick p50 +1% |
| curvy_graze_300 | 1.189 | 1.312 | 1.544 | 3.061 | 0.164 | 3.060 | 0.642 | 0.804 | 0 | 33.7 | +0 | frame p50 -0%, tick p50 -0% |
| curvy_lasers_256 | 0.840 | 0.876 | 0.922 | 2.561 | 0.145 | 2.560 | 0.293 | 0.330 | 0 | 33.0 | +0 | frame p50 -1%, tick p50 -1% |
| debugger_10k_flight | 0.593 | 0.627 | 0.675 | 2.284 | 0.002 | 2.284 | 0.271 | 0.310 | 10000 | 37.2 | +0 | frame p50 +0%, tick p50 +0% |
| emitter_storm | 3.289 | 5.432 | 6.112 | 7.456 | 0.178 | 7.449 | 2.134 | 4.197 | 12532 | 55.4 | +0 | **REGRESSION**: frame_ms.p50 2.988->3.289 ms (+10%); factory_tick_ms.p50 1.930->2.134 ms (+11%) |
| factory_warm_spawn_5k | 13.078 | 16.378 | 17.734 | 18.178 | 4.246 | 15.862 | 3.338 | 5.130 | 90000 | 69.3 | +0 | frame p50 +4%, tick p50 +2% |
| flock_10k_flight | 4.827 | 5.264 | 6.641 | 6.798 | 0.008 | 6.796 | 4.425 | 6.235 | 10000 | 36.7 | +0 | frame p50 +0%, tick p50 +0% |
| flock_10k_interval | 2.650 | 2.798 | 4.379 | 4.554 | 0.006 | 4.552 | 2.252 | 3.954 | 10000 | 36.7 | +0 | frame p50 +0%, tick p50 +0% |
| flock_2k_swarm | 0.886 | 0.971 | 1.085 | 2.565 | 0.013 | 2.564 | 0.802 | 0.986 | 2000 | 34.0 | +0 | frame p50 -0%, tick p50 -0% |
| flock_5k_stacked | 2.607 | 2.690 | 4.284 | 4.380 | 0.013 | 4.379 | 2.388 | 4.061 | 5000 | 48.5 | +0 | frame p50 +0%, tick p50 -0% |
| flock_homing_bursts | 1.176 | 1.296 | 1.469 | 2.865 | 0.198 | 2.864 | 1.106 | 1.349 | 1466 | 34.4 | -5 | frame p50 +1%, tick p50 +1% |
| graze_10k_flight | 0.608 | 0.640 | 0.782 | 2.290 | 0.006 | 2.290 | 0.310 | 0.348 | 10000 | 36.7 | +0 | frame p50 +0%, tick p50 +0% |
| graze_64_targets | 0.681 | 0.712 | 0.749 | 2.384 | 0.072 | 2.355 | 0.373 | 0.415 | 10000 | 36.8 | +0 | frame p50 -0%, tick p50 +0% |
| graze_storm | 0.999 | 4.818 | 9.051 | 17.346 | 1.278 | 17.345 | 0.266 | 1.530 | 7867 | 42.5 | +0 | frame p50 +1%, tick p50 +1% |
| hit_handlers_2k | 1.257 | 1.868 | 2.800 | 3.403 | 0.375 | 3.332 | 0.327 | 0.627 | 1870 | 40.2 | +318 | frame p50 +7%, tick p50 +12% |
| homing_2k_moving_targets | 0.151 | 0.159 | 0.173 | 0.376 | 0.004 | 0.375 | 0.084 | 0.097 | 2000 | 34.1 | +0 | frame p50 +1%, tick p50 +0% |
| kitchen_sink | 0.508 | 0.632 | 0.854 | 2.292 | 0.011 | 2.291 | 0.301 | 0.385 | 7459 | 37.1 | +162 | frame p50 +1%, tick p50 +2% |
| laser_beams_256 | 0.424 | 0.454 | 0.476 | 2.064 | 0.003 | 2.063 | 0.378 | 0.423 | 0 | 33.3 | +0 | frame p50 +3%, tick p50 +3% |
| laser_looks_256 | 0.271 | 0.283 | 0.311 | 1.799 | 0.002 | 1.797 | 0.182 | 0.216 | 0 | 33.5 | +0 | frame p50 +2%, tick p50 +4% |
| lifetime_signal_10k | 0.583 | 0.751 | 4.567 | 5.188 | 2.760 | 2.587 | 0.269 | 2.215 | 7375 | 42.7 | +0 | frame p50 -0%, tick p50 +0% |
| mass_expiry_10k | 0.581 | 0.752 | 4.275 | 5.824 | 3.520 | 2.592 | 0.268 | 0.808 | 7375 | 42.7 | +0 | frame p50 -1%, tick p50 +0% |
| multi_spawner_pooled_8x | 1.003 | 1.360 | 2.287 | 3.086 | 0.008 | 3.082 | 0.494 | 1.092 | 10054 | 41.8 | +0 | frame p50 +3%, tick p50 +5% |
| pickup_convert_5k | 0.788 | 1.543 | 5.203 | 7.223 | 3.728 | 3.696 | 0.225 | 1.294 | 3352 | 44.5 | +0 | frame p50 -1%, tick p50 +0% |
| pool_churn | 0.776 | 0.840 | 1.059 | 2.504 | 0.286 | 2.431 | 0.278 | 0.324 | 9000 | 37.8 | +0 | frame p50 +0%, tick p50 +0% |
| sound_flight_10k | 1.488 | 1.555 | 3.131 | 3.330 | 0.002 | 3.330 | 1.189 | 2.479 | 10000 | 36.7 | +5 | frame p50 -1%, tick p50 -1% |
| sound_hit_storm | 0.695 | 1.100 | 1.146 | 2.677 | 0.142 | 2.562 | 0.193 | 0.348 | 1400 | 34.9 | +0 | frame p50 +1%, tick p50 +10% |
| spawner_aimed_regen_2k | 2.787 | 3.404 | 4.600 | 4.739 | 0.669 | 4.333 | 1.237 | 1.903 | 36000 | 45.8 | +0 | frame p50 +2%, tick p50 +2% |
| spawner_moving_preview_1500 | 0.571 | 1.109 | 1.473 | 2.227 | 0.005 | 2.226 | 0.321 | 0.433 | 11465 | 37.5 | +12 | frame p50 -0%, tick p50 +0% |
| spawner_override_shots | 1.935 | 2.339 | 3.258 | 4.169 | 3.152 | 1.814 | 0.333 | 0.709 | 3840 | 40.2 | +0 | frame p50 +2%, tick p50 +6% |
| spawner_path_move_1500 | 0.876 | 1.514 | 2.309 | 2.678 | 0.002 | 2.678 | 0.488 | 0.727 | 17595 | 40.1 | +12 | frame p50 +1%, tick p50 +1% |
| spawner_spin_preview_1500 | 0.587 | 1.276 | 2.193 | 2.619 | 0.002 | 2.619 | 0.321 | 0.455 | 11465 | 45.7 | +12 | frame p50 +0%, tick p50 +0% |
| spawner_warm_shot_5k | 13.133 | 16.402 | 18.727 | 20.507 | 2.594 | 19.441 | 3.589 | 5.351 | 90000 | 161.9 | +0 | frame p50 +3%, tick p50 +2% |
| split_storm | 0.264 | 3.336 | 6.903 | 8.278 | 0.305 | 8.274 | 0.176 | 5.754 | 1675 | 64.2 | +0 | frame p50 -1%, tick p50 -1% |
| trails_fx_2k | 0.261 | 0.371 | 2.096 | 2.209 | 1.756 | 0.598 | 0.193 | 0.312 | 1967 | 35.1 | +0 | frame p50 -1%, tick p50 -1% |
| volley_10k_flight | 0.564 | 0.592 | 0.611 | 2.225 | 0.001 | 2.224 | 0.268 | 0.301 | 10000 | 36.6 | +0 | frame p50 -1%, tick p50 -1% |

## Scenario extras

- **clash_5k_bounce**: clash_contacts=448, clash_pass_usec=775
- **clash_laser_cut_2k**: clash_pass_usec=105
- **cold_spawn_scaling**: cold_1000_ms=0.341, cold_2000_ms=0.704, cold_4000_ms=1.537, cold_8000_ms=9.043, scaling_8k_over_1k=26.754
- **collision_storm**: records_per_frame=200.000
- **curvy_graze_300**: grazes=2447
- **curvy_lasers_256**: lasers=8
- **emitter_storm**: emitted=10212
- **flock_10k_flight**: flock_pass_usec=3445, neighbor_checks=327819
- **flock_10k_interval**: flock_pass_usec=1493, neighbor_checks=108825, queried_members=3330
- **flock_2k_swarm**: flock_pass_usec=742, neighbor_checks=82784
- **flock_5k_stacked**: flock_pass_usec=2012, neighbor_checks=160598
- **flock_homing_bursts**: flock_pass_usec=678, neighbor_checks=52024
- **graze_10k_flight**: grazes=500
- **graze_64_targets**: grazes=7178
- **graze_storm**: events=142000
- **hit_handlers_2k**: handler_calls=38157, healed=4769
- **laser_beams_256**: hits=8324
- **laser_looks_256**: hits=763
- **lifetime_signal_10k**: bullets_listed=30000, handler_calls=30
- **pickup_convert_5k**: conversions=7
- **spawner_override_shots**: override_empty_us=24.790, override_knob_us=65.410, plain_us=16.390
- **spawner_path_move_1500**: pattern_cache_hits=47, pattern_cache_misses=2, preview_rebuilds=1

## Scenarios

- **attachments_500**: 500 bullets with node attachments, refired every 90 frames
- **bounce_box_2k**: 2k bullets bouncing inside a box (bounce resolution every hit)
- **ccd_fast_shots_2k**: 2k fast bullets with continuous_collision among 24 thin targets
- **clash_5k_bounce**: 5k bullets bouncing off each other (clash pass)
- **clash_laser_cut_2k**: 16 sweeping beams cutting 2k bullets
- **cold_spawn_scaling**: cold (pool-miss) spawn time for 1k/2k/4k/8k-bullet volleys
- **cold_volleys_in_physics**: 40 cold monitorable volleys per wave spawned inside _physics_process
- **collision_storm**: 200-bullet volley/frame dying on walls (collision drain + pool churn)
- **colors_10k_flight**: 10k bullets in flight with per-bullet colors (stride 12)
- **curvy_graze_300**: 256 curvy lasers grazing among 300 targets (2-ring zone)
- **curvy_lasers_256**: 256 curvy tracking lasers (8 x 32), a wave every 2 s, 1.9 s lives
- **debugger_10k_flight**: 10k bullets in flight, collision debugger on
- **emitter_storm**: 256 emitter bullets firing 8-rings every 0.25 s (~8k children)
- **factory_warm_spawn_5k**: 5000-bullet TypedArray spawn every frame (script API), warm pool
- **flock_10k_flight**: 10k bullets in flight, 10 Per Volley flocks (dense, capped)
- **flock_10k_interval**: 10k bullets, 10 Per Volley flocks, steering refreshed every 3 ticks
- **flock_2k_swarm**: 2k bullets, one Shared flock (default rules)
- **flock_5k_stacked**: 5k bullets stacked on one point, one flock (cap bound)
- **flock_homing_bursts**: 55-bullet homing bursts every 0.15 s, 128 px random sizes, wobble, one default flock
- **graze_10k_flight**: 10k bullets in flight, graze armed (3 rings, 1 moving target)
- **graze_64_targets**: 10k bullets in flight, graze armed (3 rings, 64 moving targets)
- **graze_storm**: graze storm: 2k-bullet rings spawned on the player every 0.25 s
- **hit_handlers_2k**: 100-bullet volley/frame into walls, a GDScript hit handler per bullet (live emit + kill decision)
- **homing_2k_moving_targets**: 2k homing bullets chasing 4 moving targets
- **kitchen_sink**: 3 spawners (spin spiral, fan, homing ring) + moving player + walls
- **laser_beams_256**: 256 sweeping beams (8 lasers), walls, graze, 24 pierce targets
- **laser_looks_256**: 256 sweeping beams (8 lasers) with body, muzzle, tip and pierce animations
- **lifetime_signal_10k**: 10k bullets expiring on one frame with a live life_time_over handler per volley (3 waves)
- **mass_expiry_10k**: 10k bullets expiring on the same frame (3 waves)
- **multi_spawner_pooled_8x**: 8 auto-fire spawners (spin, homing, split, graze) into one warm pool, ~10k live
- **pickup_convert_5k**: 5k bullets converted to pickups every 60 frames, magnet to a target, collected on arrival
- **pool_churn**: one 300-bullet volley per frame, 0.5 s life (warm-pool spawn + expiry)
- **sound_flight_10k**: 10k bullets in flight, On Flight hum following every bullet
- **sound_hit_storm**: 200-bullet volley/frame dying on walls with an On Hit sound
- **spawner_aimed_regen_2k**: 2000-bullet aimed spawner regenerating its pattern every frame (uncacheable source)
- **spawner_moving_preview_1500**: 1500-bullet spawner on a moving parent, runtime preview on, firing 4/s
- **spawner_override_shots**: 40 spawners x shoot_once_with() per frame (empty / one-knob overrides)
- **spawner_path_move_1500**: 1500-bullet star spawner moving along a Path2D, preview on, firing 8/s
- **spawner_spin_preview_1500**: 1500-bullet heart spawner, spin + runtime preview, firing 4/s
- **spawner_warm_shot_5k**: 5000-bullet heart spawner, shoot_once every frame, warm pool
- **split_storm**: 500 parents -> 2000 children -> 4000 grandchildren (two-stage split)
- **trails_fx_2k**: 2k bullets with trail + spawn-flash layers, refired every 60 frames
- **volley_10k_flight**: 10k bullets in flight, no overlaps
