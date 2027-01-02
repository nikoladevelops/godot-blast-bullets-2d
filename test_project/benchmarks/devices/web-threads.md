# Compatibility with threads

Headless Chromium, Radeon 780M, 1280 × 720 project in a 1280 × 863 browser window, 60 Hz frame limit.

1 January 2027 · Godot 4.8 release template · release library `b8b868f2`.
We did not measure Firefox, Safari or a physical display's refresh rate.

Logic measures the factory tick only. It excludes the scene script and drawing. Bullets are the mean active count.
Half the ticks took at most the p50 time. For p95 the share is 95%.
A dash marks an invalid run. `spawner_override_shots` used an unknown setting.

| Scene | FPS | Logic p50 (ms) | Logic p95 (ms) | Draw calls | Bullets |
|---|---:|---:|---:|---:|---:|
| `actors_300` | 60.2 | 0.01 | 0.02 | 300 | 0 |
| `actors_500_crowd` | 60.1 | 0.01 | 0.02 | 500 | 0 |
| `actors_500_pile` | 60.8 | 0.01 | 0.03 | 500 | 0 |
| `attachments_500` | 60.3 | 0.35 | 0.47 | 500 | 429 |
| `bounce_box_2k` | 60.2 | 0.56 | 0.84 | 10 | 2000 |
| `ccd_fast_shots_2k` | 58.5 | 5.09 | 29.46 | 20 | 1933 |
| `clash_5k_bounce` | 60.2 | 2.70 | 3.34 | 50 | 5000 |
| `clash_laser_cut_2k` | 60.1 | 1.96 | 2.98 | 139 | 1129 |
| `cold_spawn_scaling` | 60.3 | 0.01 | 0.01 | 0 | 0 |
| `cold_volleys_in_physics` | 60.6 | 0.42 | 1.76 | 0 | 1735 |
| `collision_storm` | 60.2 | 1.20 | 1.72 | 8 | 1400 |
| `colors_10k_flight` | 60.3 | 0.95 | 1.22 | 10 | 10000 |
| `culling_battle_10k` | 60.2 | 2.56 | 3.75 | 331 | 10266 |
| `curvy_graze_300` | 60.2 | 2.50 | 3.00 | 0 | 0 |
| `curvy_lasers_256` | 60.2 | 1.66 | 2.23 | 0 | 0 |
| `debugger_10k_flight` | 60.2 | 0.69 | 0.82 | 24 | 10000 |
| `emitter_storm` | 60.7 | 5.54 | 6.26 | 1540 | 12534 |
| `escorts_2k_hunt` | 60.2 | 0.94 | 1.03 | 2 | 2400 |
| `explosions_2k` | 60.2 | 0.99 | 1.23 | 3 | 2012 |
| `factory_warm_spawn_5k` | 60.2 | 2.87 | 3.47 | 19 | 90000 |
| `flock_10k_flight` | 60.1 | 7.47 | 9.10 | 10 | 10000 |
| `flock_10k_interval` | 60.2 | 5.22 | 5.81 | 10 | 10000 |
| `flock_2k_swarm` | 60.2 | 2.34 | 2.74 | 20 | 2000 |
| `flock_5k_stacked` | 60.1 | 5.75 | 6.33 | 1 | 5000 |
| `flock_homing_bursts` | 60.1 | 3.32 | 3.64 | 25 | 1417 |
| `formation_2k_orbit` | 60.3 | 0.82 | 1.23 | 20 | 2000 |
| `graze_10k_flight` | 60.2 | 0.85 | 1.06 | 10 | 10000 |
| `graze_64_targets` | 60.1 | 1.51 | 1.91 | 10 | 10000 |
| `graze_storm` | 60.2 | 0.80 | 4.17 | 4 | 7866 |
| `hit_handlers_2k` | 60.2 | 1.80 | 2.24 | 165 | 1726 |
| `homing_2k_moving_targets` | 60.2 | 0.68 | 0.73 | 20 | 2000 |
| `idle_features_10k` | 60.2 | 1.30 | 1.43 | 10 | 10000 |
| `kitchen_sink` | 60.2 | 1.00 | 1.44 | 81 | 5847 |
| `laser_beams_256` | 60.1 | 2.02 | 2.38 | 8 | 0 |
| `laser_looks_256` | 60.1 | 1.41 | 1.72 | 63 | 0 |
| `lifetime_signal_10k` | 60.2 | 0.69 | 0.81 | 0 | 7375 |
| `look_10k_flight` | 60.2 | 1.51 | 1.92 | 10 | 10000 |
| `look_bursts_2k` | 60.2 | 0.45 | 0.63 | 6 | 1800 |
| `mass_expiry_10k` | 60.3 | 0.72 | 0.89 | 0 | 7375 |
| `multi_spawner_pooled_8x` | 60.3 | 2.66 | 3.60 | 421 | 10055 |
| `pickup_convert_5k` | 60.2 | 1.17 | 2.53 | 1 | 3352 |
| `pickup_merge_1k` | 60.2 | 1.70 | 2.78 | 354 | 999 |
| `pool_churn` | 60.2 | 0.99 | 1.26 | 31 | 9000 |
| `sound_flight_10k` | 60.1 | 3.96 | 4.62 | 10 | 10000 |
| `sound_hit_storm` | 60.1 | 1.24 | 1.59 | 8 | 1400 |
| `spawner_aimed_regen_2k` | 60.3 | 2.08 | 2.54 | 19 | 36000 |
| `spawner_moving_preview_1500` | 60.2 | 0.67 | 0.88 | 13 | 10812 |
| `spawner_override_shots` | — | — | — | — | — |
| `spawner_path_move_1500` | 60.2 | 0.97 | 1.32 | 17 | 17362 |
| `spawner_spin_preview_1500` | 60.2 | 0.77 | 0.97 | 13 | 10812 |
| `spawner_warm_shot_5k` | 60.2 | 3.53 | 4.05 | 19 | 90000 |
| `spin_10k_interpolated` | 60.2 | 1.27 | 1.53 | 10 | 10000 |
| `split_storm` | 60.9 | 1.99 | 7.80 | 2 | 1663 |
| `status_swarm_5k` | 60.2 | 1.03 | 1.24 | 8 | 5000 |
| `trails_fx_2k` | 60.2 | 0.48 | 0.97 | 8 | 1966 |
| `volley_10k_animated` | 60.2 | 1.33 | 2.08 | 100 | 10000 |
| `volley_10k_flight` | 60.2 | 0.68 | 0.80 | 10 | 10000 |
| `volley_10k_trail` | 60.2 | 1.50 | 1.89 | 20 | 10000 |
| `volley_10k_trail_dressed` | 60.2 | 1.61 | 2.05 | 20 | 10000 |
| `waves_500` | 60.1 | 0.01 | 0.02 | 476 | 0 |
| `waves_send_500` | 50.7 | 0.01 | 0.01 | 500 | 0 |
| `y_sort_10k_flight` | 60.3 | 0.60 | 0.67 | 699 | 10000 |
| `y_sort_volleys_800` | 60.4 | 2.44 | 3.17 | 953 | 5894 |
| `zones_10k_flight` | 60.1 | 1.70 | 2.17 | 20 | 10000 |
