# Compatibility without threads

Headless Chromium, Radeon 780M, 1280 × 720 project in a 1280 × 863 browser window, 60 Hz frame limit.

1 January 2027 · Godot 4.8 release template · release library `b8b868f2`.
We did not measure Firefox, Safari or a physical display's refresh rate.

Logic measures the factory tick only. It excludes the scene script and drawing. Bullets are the mean active count.
Half the ticks took at most the p50 time. For p95 the share is 95%.
A dash marks an invalid run. `spawner_override_shots` used an unknown setting.

| Scene | FPS | Logic p50 (ms) | Logic p95 (ms) | Draw calls | Bullets |
|---|---:|---:|---:|---:|---:|
| `actors_300` | 60.2 | 0.01 | 0.02 | 300 | 0 |
| `actors_500_crowd` | 60.2 | 0.01 | 0.02 | 500 | 0 |
| `actors_500_pile` | 60.8 | 0.01 | 0.04 | 500 | 0 |
| `attachments_500` | 60.3 | 0.38 | 0.89 | 500 | 437 |
| `bounce_box_2k` | 60.3 | 0.38 | 0.72 | 10 | 2000 |
| `ccd_fast_shots_2k` | 59.6 | 4.78 | 27.77 | 20 | 2000 |
| `clash_5k_bounce` | 60.2 | 2.99 | 3.44 | 50 | 5000 |
| `clash_laser_cut_2k` | 60.2 | 2.34 | 3.36 | 139 | 1129 |
| `cold_spawn_scaling` | 60.3 | 0.01 | 0.04 | 0 | 0 |
| `cold_volleys_in_physics` | 60.8 | 0.47 | 1.40 | 0 | 1735 |
| `collision_storm` | 60.1 | 0.90 | 1.46 | 8 | 1400 |
| `colors_10k_flight` | 60.3 | 0.73 | 1.13 | 10 | 10000 |
| `culling_battle_10k` | 60.3 | 3.92 | 4.58 | 331 | 10266 |
| `curvy_graze_300` | 60.1 | 1.99 | 2.50 | 0 | 0 |
| `curvy_lasers_256` | 60.2 | 1.46 | 1.92 | 0 | 0 |
| `debugger_10k_flight` | 60.3 | 0.58 | 0.82 | 24 | 10000 |
| `emitter_storm` | 60.7 | 4.76 | 5.26 | 1540 | 12534 |
| `escorts_2k_hunt` | 60.2 | 0.84 | 1.37 | 2 | 2400 |
| `explosions_2k` | 60.2 | 1.02 | 1.59 | 3 | 2012 |
| `factory_warm_spawn_5k` | 60.2 | 3.73 | 4.31 | 19 | 90000 |
| `flock_10k_flight` | 60.2 | 7.96 | 9.60 | 10 | 10000 |
| `flock_10k_interval` | 60.2 | 5.21 | 5.78 | 10 | 10000 |
| `flock_2k_swarm` | 60.2 | 2.10 | 2.54 | 20 | 2000 |
| `flock_5k_stacked` | 60.1 | 4.20 | 5.62 | 1 | 5000 |
| `flock_homing_bursts` | 60.2 | 2.81 | 3.32 | 25 | 1417 |
| `formation_2k_orbit` | 60.3 | 0.95 | 1.24 | 20 | 2000 |
| `graze_10k_flight` | 60.3 | 0.88 | 1.17 | 10 | 10000 |
| `graze_64_targets` | 60.3 | 1.52 | 2.02 | 10 | 10000 |
| `graze_storm` | 60.3 | 0.74 | 3.17 | 4 | 7866 |
| `hit_handlers_2k` | 60.2 | 2.04 | 2.72 | 165 | 1726 |
| `homing_2k_moving_targets` | 60.2 | 0.43 | 0.77 | 20 | 2000 |
| `idle_features_10k` | 60.3 | 1.11 | 1.61 | 10 | 10000 |
| `kitchen_sink` | 60.3 | 1.18 | 1.99 | 81 | 5847 |
| `laser_beams_256` | 60.2 | 1.69 | 2.33 | 8 | 0 |
| `laser_looks_256` | 60.1 | 0.96 | 1.47 | 63 | 0 |
| `lifetime_signal_10k` | 60.2 | 0.45 | 0.77 | 0 | 7375 |
| `look_10k_flight` | 60.2 | 1.28 | 1.84 | 10 | 10000 |
| `look_bursts_2k` | 60.2 | 0.42 | 0.68 | 6 | 1800 |
| `mass_expiry_10k` | 60.3 | 0.51 | 0.92 | 0 | 7375 |
| `multi_spawner_pooled_8x` | 60.2 | 2.27 | 3.50 | 421 | 10095 |
| `pickup_convert_5k` | 60.2 | 0.70 | 1.66 | 1 | 3352 |
| `pickup_merge_1k` | 60.3 | 1.72 | 2.63 | 354 | 999 |
| `pool_churn` | 60.2 | 0.78 | 1.37 | 31 | 9000 |
| `sound_flight_10k` | 60.1 | 3.82 | 4.45 | 10 | 10000 |
| `sound_hit_storm` | 60.2 | 1.19 | 1.64 | 8 | 1400 |
| `spawner_aimed_regen_2k` | 60.2 | 2.02 | 2.68 | 19 | 36000 |
| `spawner_moving_preview_1500` | 60.3 | 0.69 | 1.08 | 13 | 10812 |
| `spawner_override_shots` | — | — | — | — | — |
| `spawner_path_move_1500` | 60.2 | 0.80 | 1.22 | 17 | 17362 |
| `spawner_spin_preview_1500` | 60.3 | 0.56 | 1.03 | 13 | 10812 |
| `spawner_warm_shot_5k` | 60.2 | 2.90 | 3.88 | 19 | 90000 |
| `spin_10k_interpolated` | 60.3 | 1.02 | 1.51 | 10 | 10000 |
| `split_storm` | 61.1 | 1.74 | 6.55 | 2 | 1675 |
| `status_swarm_5k` | 60.3 | 0.95 | 1.38 | 8 | 5000 |
| `trails_fx_2k` | 60.3 | 0.47 | 1.14 | 8 | 1966 |
| `volley_10k_animated` | 60.3 | 2.12 | 2.60 | 100 | 10000 |
| `volley_10k_flight` | 60.4 | 0.62 | 0.91 | 10 | 10000 |
| `volley_10k_trail` | 60.2 | 1.15 | 1.75 | 20 | 10000 |
| `volley_10k_trail_dressed` | 60.2 | 1.31 | 1.75 | 20 | 10000 |
| `waves_500` | 60.1 | 0.01 | 0.02 | 476 | 0 |
| `waves_send_500` | 45.8 | 0.01 | 0.01 | 500 | 0 |
| `y_sort_10k_flight` | 60.3 | 0.59 | 0.74 | 700 | 10000 |
| `y_sort_volleys_800` | 60.4 | 2.19 | 2.63 | 953 | 5894 |
| `zones_10k_flight` | 60.2 | 1.74 | 2.33 | 20 | 10000 |
