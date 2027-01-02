# Compatibility (OpenGL ES)

Redmi Note 14 Pro 4G, Android 16, Mali-G57 MC2, 2400 × 1080 at 120 Hz.

1 January 2027 · Godot 4.8 debug template · release library `fd3d4bb0`.
We did not measure other phones or the release export template in this run.

Logic measures the factory tick only. It excludes the scene script and drawing. Bullets are the mean active count.
Half the ticks took at most the p50 time. For p95 the share is 95%.
A dash marks an invalid run. `spawner_override_shots` used an unknown setting.

| Scene | FPS | Logic p50 (ms) | Logic p95 (ms) | Draw calls | Bullets |
|---|---:|---:|---:|---:|---:|
| `actors_300` | 120.6 | 0.01 | 0.01 | 300 | 0 |
| `actors_500_crowd` | 103.6 | 0.01 | 0.01 | 500 | 0 |
| `actors_500_pile` | 80.5 | 0.01 | 0.01 | 500 | 0 |
| `attachments_500` | 104.8 | 0.73 | 1.02 | 1005 | 729 |
| `bounce_box_2k` | 121.5 | 1.09 | 1.80 | 10 | 2000 |
| `ccd_fast_shots_2k` | 90.7 | 4.95 | 17.76 | 20 | 2733 |
| `clash_5k_bounce` | 123.2 | 5.17 | 6.59 | 50 | 5000 |
| `clash_laser_cut_2k` | 117.5 | 3.43 | 4.31 | 140 | 1642 |
| `cold_spawn_scaling` | 122.8 | 0.02 | 0.02 | 0 | 0 |
| `cold_volleys_in_physics` | 121.0 | 0.92 | 5.32 | 40 | 3157 |
| `collision_storm` | 120.3 | 2.02 | 4.45 | 15 | 2900 |
| `colors_10k_flight` | 121.5 | 2.02 | 2.15 | 10 | 10000 |
| `culling_battle_10k` | 73.3 | 4.90 | 5.44 | 458 | 12594 |
| `curvy_graze_300` | 105.3 | 5.74 | 7.11 | 8 | 0 |
| `curvy_lasers_256` | 106.7 | 3.87 | 5.60 | 8 | 0 |
| `debugger_10k_flight` | 113.0 | 1.47 | 1.72 | 20 | 10000 |
| `emitter_storm` | 25.3 | 6.67 | 11.46 | 116 | 7280 |
| `escorts_2k_hunt` | 121.9 | 2.14 | 2.26 | 2 | 2400 |
| `explosions_2k` | 121.7 | 4.08 | 4.63 | 4 | 2024 |
| `factory_warm_spawn_5k` | 43.0 | 3.91 | 5.21 | 14 | 63925 |
| `flock_10k_flight` | 119.5 | 9.89 | 11.46 | 10 | 10000 |
| `flock_10k_interval` | 118.7 | 8.09 | 12.33 | 10 | 10000 |
| `flock_2k_swarm` | 121.2 | 5.34 | 5.57 | 20 | 2000 |
| `flock_5k_stacked` | 109.1 | 7.91 | 10.08 | 1 | 5000 |
| `flock_homing_bursts` | 43.6 | 5.54 | 6.42 | 18 | 1024 |
| `formation_2k_orbit` | 121.6 | 2.19 | 2.48 | 20 | 2000 |
| `graze_10k_flight` | 121.4 | 1.82 | 2.13 | 10 | 10000 |
| `graze_64_targets` | 121.7 | 3.36 | 3.78 | 10 | 10000 |
| `graze_storm` | 113.2 | 2.70 | 14.09 | 7 | 13783 |
| `hit_handlers_2k` | 110.0 | 3.35 | 4.39 | 180 | 2645 |
| `homing_2k_moving_targets` | 121.9 | 1.22 | 1.39 | 20 | 2000 |
| `idle_features_10k` | 121.5 | 2.62 | 2.76 | 10 | 10000 |
| `kitchen_sink` | 121.6 | 1.05 | 1.43 | 42 | 2991 |
| `laser_beams_256` | 102.4 | 7.47 | 8.25 | 8 | 0 |
| `laser_looks_256` | 121.6 | 4.01 | 4.29 | 57 | 0 |
| `lifetime_signal_10k` | 121.1 | 1.43 | 2.78 | 10 | 13166 |
| `look_10k_flight` | 31.0 | 3.42 | 3.76 | 10 | 10000 |
| `look_bursts_2k` | 52.8 | 0.88 | 1.16 | 5 | 1516 |
| `mass_expiry_10k` | 121.4 | 1.43 | 2.72 | 10 | 13166 |
| `multi_spawner_pooled_8x` | 72.6 | 4.12 | 11.51 | 424 | 9875 |
| `pickup_convert_5k` | 119.6 | 3.56 | 11.54 | 2 | 6595 |
| `pickup_merge_1k` | 120.9 | 2.34 | 3.14 | 354 | 999 |
| `pool_churn` | 120.6 | 3.61 | 3.83 | 62 | 18230 |
| `sound_flight_10k` | 121.8 | 7.50 | 7.75 | 10 | 10000 |
| `sound_hit_storm` | 98.6 | 2.41 | 4.75 | 16 | 2343 |
| `spawner_aimed_regen_2k` | 44.0 | 4.29 | 4.57 | 14 | 25970 |
| `spawner_moving_preview_1500` | 121.4 | 0.85 | 1.24 | 12 | 6800 |
| `spawner_override_shots` | — | — | — | — | — |
| `spawner_path_move_1500` | 121.5 | 1.61 | 2.29 | 17 | 12750 |
| `spawner_spin_preview_1500` | 121.2 | 0.94 | 1.22 | 11 | 6750 |
| `spawner_warm_shot_5k` | 40.4 | 4.68 | 5.86 | 13 | 59750 |
| `spin_10k_interpolated` | 121.8 | 2.78 | 2.93 | 10 | 10000 |
| `split_storm` | 73.5 | 0.31 | 10.67 | 2 | 1258 |
| `status_swarm_5k` | 50.9 | 2.54 | 2.79 | 8 | 5000 |
| `trails_fx_2k` | 119.5 | 1.72 | 4.33 | 8 | 3900 |
| `volley_10k_animated` | 122.4 | 2.80 | 3.15 | 100 | 10000 |
| `volley_10k_flight` | 121.6 | 1.40 | 1.55 | 10 | 10000 |
| `volley_10k_trail` | 121.5 | 3.11 | 4.21 | 20 | 10000 |
| `volley_10k_trail_dressed` | 121.5 | 3.77 | 4.62 | 20 | 10000 |
| `waves_500` | 96.3 | 0.01 | 0.01 | 472 | 0 |
| `waves_send_500` | 10.3 | 0.01 | 0.01 | 500 | 0 |
| `y_sort_10k_flight` | 115.6 | 0.43 | 0.50 | 670 | 10000 |
| `y_sort_volleys_800` | 33.5 | 2.12 | 2.56 | 843 | 3830 |
| `zones_10k_flight` | 122.0 | 5.17 | 5.64 | 20 | 10000 |
