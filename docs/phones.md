# On phones

Start with the Compatibility renderer and try your busiest fight on the slowest phone you support. Check the first shot separately from a minute of continuous fire. A pause on the first shot and a low frame rate throughout a fight have different fixes.

## Prepare the first shot

Spawners prepare their resources when they enter the level. For shots that only a script fires, call `warm_up` on a factory in the scene tree while the level loads. Give it time to draw the shaders before the fight starts.

```gdscript
@export var boss_shot: BulletVolleyData2D

func _ready() -> void:
    $BulletFactory2D.warm_up(boss_shot)
```

Assign the shot in the inspector. Prepare any statuses that only a script applies in the same way, before the first hit.

Prepare what comes next, not everything. Each shader costs time while the level loads, whether its weapon is ever fired or not. On a Radeon 780M laptop with OpenGL and an empty shader cache, preparing a whole arsenal at once moved the first picture from 755 to 3,835 ms. Firing one of those weapons unprepared would have cost a single frame of 78 ms. Prepare the weapon in hand and the next wave, then the following ones during a quiet moment.

Forgot one? While you run the game from the editor, tick `is_debugger_enabled` on the factory. It names every look, beam and effect with a shader of its own that was drawn unprepared, and how long that frame took. Open it before the first shot.

## Draw fewer particles

Set **Looks → Look Detail** on the factory, or choose a starting value in code.

```gdscript
factory.look_detail = 0.5 if OS.has_feature("mobile") else 1.0
```

At 1.0 every layer draws in full. At 0.5 about half the particles and satellites remain. Even 0.0 keeps one per layer. At 0.0 a few looks made entirely of particles get very faint, Steam for example, so look at your own effects before you choose a low value. It also affects afterglow and bursts. Bodies, tails, movement and hits stay the same.

The setting also thins out looks built from these layers with your own textures and shader code. It never changes a volley's own `material` or attached scenes, so your game decides what to draw there.

## When the whole fight is slow

- Fire a pattern in one volley when its bullets can share the same data. The renderer pays for each draw. In one Mobile test, drawing 1,000 plain bullets in 50 volleys took 7.3 ms of GPU time, compared with 1.5 ms in one volley.
- Share one look resource between shots that look the same, and prefer a few big volleys to many small ones. Every copy of a look brings a material of its own. With 50 volleys of 20 Fireball bullets on the phone below, one shared look took 9.3 ms per frame in Compatibility and 50 copies took 11.5 ms. In Mobile the GPU time was the same, about 14.4 ms.
- Try the same pattern with a plain sprite. If that helps, reduce the number or size of overlapping particles. Large smoke puffs can cover more pixels than the rest of the look combined.
- Try a smaller 2D viewport and scale it up to the display. Keep the aspect ratio and check that bullets and text still read clearly. Going from 2400 × 1080 to 1600 × 720 gives the renderer about 44% as many pixels to shade.

## One Android phone

These measurements used Godot 4.8 on a Redmi Note 14 Pro 4G with a Mali-G57 MC2 at 2400 × 1080 and 120 Hz. The frame rates are ranges across 20-second samples of continuous fire with mixed looks. The first-shot timings come from a separate test.

| Test | Compatibility (OpenGL ES) | Mobile (Vulkan) |
| --- | ---: | ---: |
| First shot without preparation | 473 ms | 426 ms |
| First shot after warm_up | 21 ms | 34 ms |
| About 600 bullets with looks | 96–107 FPS | 51–56 FPS |
| About 2,000 bullets with looks | 46–51 FPS | 30–36 FPS |

Use these numbers as a starting point. The size of the bullets, the layers in each look and the rest of the scene all affect the result. The tested Android arm64 library uses 16 KB alignment for its loadable segments. iOS checks so far used the Simulator. Measure on an iPhone before choosing an iOS budget.
