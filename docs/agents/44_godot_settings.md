# 44. Godot 4.8 settings

For a busy game, start at 60 physics ticks/s with interpolation and the Safe render thread.
Measure collisions and frame time on the target before raising the tick rate. Keep caches on.
Let spawners prepare their data. While loading, call `factory.warm_up(resource)` for the
weapons and statuses that only scripts know about (§38). This trades loading time for fewer
first-use stalls. Check a fresh user folder and a second launch.

| Setting | Works? | Tested by | Advice |
|---|---|---|---|
| Physics interpolation off, on, live switch, tick rate, Engine.time_scale | Yes | test_tick_rates (20–240), test_refresh_rates, showcase/refresh_rates.gd, motion check below | Let the factory follow the tree |
| Max physics steps per frame, jitter fix, low processor mode, max FPS | Motion matched | Motion check, steps 1–4, jitter 0–0.75, cap 30/45/60 | A match per tick says nothing about wall-clock speed under load |
| V-Sync disabled, enabled, adaptive, mailbox | Driver dependent | Motion matched for all requests, GL reported disabled, Vulkan enabled or mailbox | Read back the active mode |
| Physics 2D on a separate thread | Covered headless | tools/showcase/physics_thread.sh | Run it after changes to space queries |
| HDR 2D, MSAA 2D, snap transforms and vertices | Covered | renderer_check.py HDR pairs, msaa, snap, between, sorted, lit, plus individual snap checks below | Compare HDR in the same color space |
| Canvas texture filter and repeat, ETC2 and ASTC | Matched | Image check, all 4 × 3 defaults and two compressed images | Size the reference by the compressed texture dimensions |
| Stretch mode, aspect, scale, integer scaling | Matched | Image check, disabled, canvas_items and viewport, all five aspects, fractional and integer | Check the actual window size |
| CanvasLayer, SubViewport, transparent and second native windows | Matched on Safe | Image check with per-pixel transparency enabled | Check desktop compositing separately |
| `rendering/driver/threads/thread_model` = Separate | Engine errors | Plain second window on X11 under gamescope, GLX failed to bind, Vulkan complained at shutdown | Prefer Safe |
| 2D batching | Small scene matched | Image check with item_buffer_size 128 and uniform_set_cache_size 256 | Keep defaults unless profiling |
| `shader_compiler/shader_cache/enabled` and `rendering_device/pipeline_cache/enable` off | Drew on both | First magma shot and freeze with and without warm_up | Give parallel launches separate user folders (§31.2) |
| Ubershaders, pipeline precompilation | No dedicated project toggle found | Vulkan canvas compilation count rose 2→3→4 on first use, stayed at 7 after preparation | Measure canvas pipelines separately from draw and specialization counters |
| Export `shader_baker/enabled` | Linux debug smoke only | Control shader and eight warm-up draws on both renderers | Baking of generated variants unverified |
| Web without threads | Separate preset | tools/runtime_check/export_presets.cfg, Web, variant/thread_support=false | Use the matching extension build |
| Stripped engine, encrypted scripts | Unverified | Need custom templates | Run the load check with the actual shipping template |

Manual checks used 640×360 llvmpipe with GL Compatibility and Vulkan Mobile, Safe and Separate.
For images, alternate a single textured bullet and a Sprite2D at the same fractional position.
Compare viewport readbacks in RGBA8. All 28 cases per configuration differed by at most one
channel step. For motion, move the sprite by speed × physics delta and compare the bullet's
physics position after each settings change. These checks cover sampled combinations only.
