# Mobile (Vulkan)

Redmi Note 14 Pro 4G, Android 16, Mali-G57 MC2, 2400 × 1080 at 120 Hz.

1 January 2027 · Godot 4.8 debug template · release library `b8b868f2`.
We did not measure other phones or the release export template in this run.

Logic measures the factory tick only. It excludes the scene script and drawing. Bullets are the mean active count.
Half the ticks took at most the p50 time. For p95 the share is 95%.
A dash marks an invalid run. `spawner_override_shots` used an unknown setting.

| Scene | FPS | Logic p50 (ms) | Logic p95 (ms) | Draw calls | Bullets |
|---|---:|---:|---:|---:|---:|
| `actors_300` | 120.7 | 0.01 | 0.01 | 300 | 0 |
| `actors_500_crowd` | 59.8 | 0.01 | 0.01 | 500 | 0 |
| `actors_500_pile` | 73.2 | 0.01 | 0.02 | 500 | 0 |
| `attachments_500` | 64.2 | 1.02 | 1.73 | 1000 | 512 |
| `bounce_box_2k` | 90.8 | 1.03 | 1.78 | 10 | 2000 |
| `ccd_fast_shots_2k` | 22.6 | 0.02 | 76.29 | 0 | 300 |
| `clash_5k_bounce` | 60.3 | 8.32 | 8.77 | 50 | 5000 |
| `clash_laser_cut_2k` | 45.6 | 3.52 | 5.39 | 81 | 887 |
| `cold_spawn_scaling` | 45.9 | 0.02 | 0.03 | 0 | 0 |
| `cold_volleys_in_physics` | 59.0 | 0.79 | 2.19 | 40 | 1726 |
| `collision_storm` | 75.9 | 2.83 | 4.92 | 10 | 1771 |
| `colors_10k_flight` | 94.2 | 1.39 | 1.61 | 10 | 10000 |
| `culling_battle_10k` | 41.8 | 5.25 | 8.87 | 272 | 10879 |
| `curvy_graze_300` | 50.6 | 4.89 | 7.59 | 0 | 0 |
| `curvy_lasers_256` | 57.1 | 4.15 | 6.27 | 0 | 0 |
| `debugger_10k_flight` | 56.2 | 1.37 | 2.90 | 24 | 10000 |
| `emitter_storm` | 26.0 | 7.51 | 10.35 | 52 | 8336 |
| `escorts_2k_hunt` | 78.5 | 2.27 | 2.42 | 2 | 2400 |
| `explosions_2k` | 104.8 | 3.98 | 4.67 | 4 | 2019 |
| `factory_warm_spawn_5k` | 37.0 | 3.98 | 6.26 | 10 | 55775 |
| `flock_10k_flight` | 34.9 | 9.75 | 10.53 | 10 | 10000 |
| `flock_10k_interval` | 60.4 | 9.13 | 12.18 | 10 | 10000 |
| `flock_2k_swarm` | 55.0 | 5.76 | 6.02 | 20 | 2000 |
| `flock_5k_stacked` | 53.4 | 8.44 | 12.07 | 1 | 5000 |
| `flock_homing_bursts` | 42.3 | 4.77 | 5.81 | 17 | 929 |
| `formation_2k_orbit` | 79.7 | 2.12 | 2.48 | 20 | 2000 |
| `graze_10k_flight` | 118.3 | 1.73 | 2.08 | 10 | 10000 |
| `graze_64_targets` | 121.6 | 3.19 | 3.63 | 10 | 10000 |
| `graze_storm` | 61.5 | 1.64 | 11.35 | 4 | 8816 |
| `hit_handlers_2k` | 59.5 | 3.52 | 5.43 | 168 | 1845 |
| `homing_2k_moving_targets` | 63.5 | 1.13 | 2.98 | 20 | 2000 |
| `idle_features_10k` | 93.1 | 2.62 | 2.83 | 10 | 10000 |
| `kitchen_sink` | 108.8 | 0.89 | 1.35 | 46 | 3076 |
| `laser_beams_256` | 54.9 | 7.62 | 8.56 | 8 | 0 |
| `laser_looks_256` | 55.5 | 4.36 | 4.70 | 69 | 0 |
| `lifetime_signal_10k` | 93.4 | 1.33 | 1.56 | 10 | 10250 |
| `look_10k_flight` | 27.0 | 2.67 | 4.60 | 10 | 10000 |
| `look_bursts_2k` | 46.1 | 0.73 | 2.87 | 7 | 1350 |
| `mass_expiry_10k` | 74.7 | 1.35 | 3.04 | 10 | 9666 |
| `multi_spawner_pooled_8x` | 48.3 | 4.63 | 8.68 | 382 | 10101 |
| `pickup_convert_5k` | 70.0 | 3.55 | 6.09 | 2 | 4000 |
| `pickup_merge_1k` | 71.7 | 2.46 | 4.59 | 354 | 999 |
| `pool_churn` | 87.3 | 2.46 | 2.80 | 46 | 13080 |
| `sound_flight_10k` | 63.0 | 9.29 | 11.45 | 10 | 10000 |
| `sound_hit_storm` | 64.1 | 2.79 | 4.81 | 6 | 1581 |
| `spawner_aimed_regen_2k` | 40.7 | 3.54 | 3.91 | 13 | 24080 |
| `spawner_moving_preview_1500` | 60.6 | 1.44 | 2.48 | 13 | 11562 |
| `spawner_override_shots` | — | — | — | — | — |
| `spawner_path_move_1500` | 58.6 | 2.15 | 3.40 | 17 | 17500 |
| `spawner_spin_preview_1500` | 60.0 | 1.44 | 3.04 | 14 | 10875 |
| `spawner_warm_shot_5k` | 30.2 | 4.75 | 5.11 | 10 | 45000 |
| `spin_10k_interpolated` | 71.8 | 2.80 | 2.94 | 10 | 10000 |
| `split_storm` | 48.4 | 0.24 | 8.88 | 2 | 912 |
| `status_swarm_5k` | 49.1 | 2.14 | 2.38 | 8 | 5000 |
| `trails_fx_2k` | 44.4 | 0.70 | 3.27 | 0 | 1416 |
| `volley_10k_animated` | 55.1 | 2.75 | 3.28 | 100 | 10000 |
| `volley_10k_flight` | 60.4 | 1.36 | 3.49 | 10 | 10000 |
| `volley_10k_trail` | 76.6 | 2.50 | 3.15 | 20 | 10000 |
| `volley_10k_trail_dressed` | 64.3 | 3.08 | 3.45 | 20 | 10000 |
| `waves_500` | 66.3 | 0.01 | 0.02 | 471 | 0 |
| `waves_send_500` | 9.7 | 0.01 | 0.01 | 500 | 0 |
| `y_sort_10k_flight` | 60.4 | 0.80 | 1.25 | 701 | 10000 |
| `y_sort_volleys_800` | 32.3 | 2.19 | 2.87 | 839 | 3965 |
| `zones_10k_flight` | 45.2 | 5.27 | 6.30 | 20 | 10000 |
