# 38. Looks (`BulletLook2D`, `src/look/`)

A bullet drawn entirely by ONE shader from a few numbers per bullet and tick:
body, tail, particles, circling shapes, all in the volley's one draw call. The
CPU never knows a particle. Everything else (hits, homing, splits...) is the
plain bullet.

| Piece | Where | Notes |
|---|---|---|
| Resources | `look/bullet_look2d.*`, `look_layer2d.*`, `look_burst2d.*` + `look_*_properties2d.inc` | `BulletLook2D` (layers, bursts, coloring, `size`, `afterglow`), layers `LookBody2D` / `LookTail2D` / `LookParticles2D` / `LookSatellites2D`, `LookBurst2D` (triggers = `EffectLayerData2D` ids as bits, `every_sec`, sound). A serial goes up with every edit, a layer's included; `refresh()` (every spawn) notices arrays edited in place. A layer hands the shader its numbers through `plan()` |
| Presets | `look/look_presets2d.*`, `look_presets_elements2d.cpp`, `look_presets_things2d.cpp` | ordinary layers and bursts, never code paths of their own (`LookPresets2D::make` names the family of an id); `get_matching_preset` compares the resources |
| Pictures | `look/look_pictures2d.inc` (ONE row per picture: enum, bind, inspector name, where it comes from), `look_shapes2d.*` (the ATLAS tiles, painted by code: plain C++, one `case` per tile) | a new shape = a row + a `case` in `spot_at`; a new shader picture = a row (`CODE`) + a `BB_P<id>` part in `PICTURES` |
| Shader | `look/look_shader2d.*` (code per `LookFeatures2D`: only the pictures and kinds a look has are compiled; `in_code()` leaves out what never reaches the code, atlas pictures and the exact number of layers, so 59 presets need 42 shaders, not 57), `look_library2d.*` (one `Shader` per feature set, the shared shape atlas and noise, one per process while used) | the contract of the per-instance numbers is at the top of `look_shader2d.cpp`, written by `look_instance2d.hpp` |
| Own code | `look/look_own_code2d.*`, `settle_shader` in `look_paint2d.cpp` | the user's `ShaderInclude`s (`look_picture` per layer, `look_color` / `look_move` per look): files they include are pasted in (`look_code_of2d`) so that their names belong to the piece; kept apart by `#define`s (names like `x` or `rgb` in the text, `.x` stays), uniforms of one name shared, every global of ours starts with `bb_` / `BB_`, every local of ours is renamed, in front of them and behind them. A shader without uniforms did not compile (headless too): the piece at fault is found alone, reported once, remembered (`give_up_on`) and left out |
| Paint | `look/look_paint2d.*` | plans + coloring -> one `ArrayMesh` (all quads) and one `ShaderMaterial`; both objects survive every edit, so whatever draws with them follows live |
| Factory | `look/look_renderer2d.*`, `factory/bullet_factory2d_look.cpp` | `LookStage2D` per look (and turn of the texture), shared by its volleys; `LookGhosts2D` (`look_ghosts2d.*`): bursts and afterglow, blocks of up to 1024 in one MultiMesh, written once and aged by the shader; a clock of their own (bullet time); stages nobody used for 1200 sweeps are dropped |
| Paths | `look/look_paths2d.*` | `LookPaths2D`, one per `LookStage2D` that leaves something behind (a tail, particles with `follow` < 1): where every bullet really flew, 32 places on even moments of its own clock, a row per bullet in a texture array. A layer is one moment of all rows, so a tick uploads a layer or two. What a gone bullet left in the air (afterglow) takes its row over. `place_at` is the CPU twin of the shader's `bb_place` |
| Volley | `look/volley_look2d.hpp`, `bullet_volley/bullet_volley2d_look.cpp` | 36 bytes per bullet; `worn` (null = no look) is all a plain volley ever tests |

Rules and facts:
- Per bullet the shader gets: its axes as long as `texture_size`, its place, the
  way of its last tick (in the two floats of a 2D instance Godot fills but never
  reads: `MODEL_MATRIX[2].xy`, both renderers, 4.5 to 4.8), its path (a code of
  28 bits in two half floats, read with `packHalf2x16`) or, for a look that
  leaves nothing behind, its eased velocity, its clock (starts over at 32 s:
  `is_old`) and its dice (one of `LOOK_SEEDS2D` = 512).
  Never `INSTANCE_ID`: a y-sorted bullet has another number in
  every row (§40). The Compatibility renderer keeps INSTANCE_CUSTOM as HALF
  floats: whole numbers up to 2048 only, so clock and dice share the last two
  numbers (`look_instance2d.hpp` packs them).
- What a bullet leaves behind lies on the way it FLEW, never on one worked out
  from its velocity: guessed from an even turn, the smoke of a homing missile
  hung in the air in a wide wrong curve and swung around with every correction.
  Newest sample: the shader counts a sample only once the bullet's clock is
  surely past it (`floor(end - 0.08)`); one frame with an unwritten one smears
  the tail across the screen. A teleport starts a new path (`jump`): nothing is
  drawn between the two places. `tools/showcase/trail_pixels.gd` proves it in a
  window (every painted trail pixel lies on the flown way, both renderers).
  A tail is as many seconds long as its px take at the speed of now, but never
  longer than those px along the way (`bb_sec_back`: a bullet that brakes).
- A velocity becomes a wake only through `wake_of2d` (60000 px/s at most, same
  direction): half floats end at 65504 and the squares of absurd speeds leave float32.
- Interpolation is one uniform per look and frame (`back`); only bullets whose
  axes changed in the tick are written again per frame (`look->turned`).
- Colors: a layer's gradient is baked with the look's color, hue shift and
  saturation (CPU, once per edit); the bullet's own color, the look's gradient
  and random hues are the shader's. `Dye` (`look_paint2d.cpp`) says how a layer
  takes the color of its bullet: its hue replaced (light and dark stay, so a hot
  core stays white), multiplied (textures, gray layers) or not at all
  (`keep_colors`).
- `shader_parameters` have a serial of their own: setting one per frame paints
  nothing again.
- `BulletLook2D::refresh()` (hears arrays edited in place) runs `changed`
  handlers: user code. `BulletFactory2D::look_listen` runs it under the guard
  at the START of everything that dresses bullets (spawn, pool fill,
  `enable_volley`, `set_look`, `play_burst`), before anything is half built.
  Heard in the middle of a spawn, a handler freeing the factory crashed the
  volley's own `add_child`. Letting go of an unused look (`upkeep`) runs its
  script's farewell under the guard. Ticking, throwing and ghosts run none.
- Warm-up (`factory/warm_up2d.*`, `bullet_factory2d_warm_up.cpp`): a renderer
  finishes a shader at its first DRAW (35 to 50 ms per look in Compatibility),
  so `DrawWarmUp2D` draws every new shader once as nothing, with a material of
  its own, one per frame once the level runs. Flash and status shaders fill 4 transparent
  pixels in the middle of the screen (`fill_once`): software renderers finish a
  shader only for pixels it fills, per kind of texture (1121 -> 15 ms). Spawners queue it when they come
  in or get other data (`queue_warm_up`, `collect_warm_up`), scripts call
  `BulletFactory2D.warm_up(resource)`. Spawners in
  waiting wave templates ask together before their first arrival (`BulletWave2D::warm_up_templates`). Zones, hurtboxes and actors (their
  states) ask with `warm_up_new`: each resource once until a reset, a crowd costs
  one look. Y-sorted rows give tinted bullets a color each (`WarmUpList2D::tinted`). A new way to draw something (a shader, a
  resource with frames) = a line in `WarmUpList2D::add`. The shaders themselves
  live in `LookLibrary2D` until the plugin is unloaded: 13 to 24 ms per look
  after every reset or level change otherwise.
- `fire_event(trigger, ...)` stands BEFORE the disable at every event site: the
  last bullet's disable ends the life. A new trigger site needs it next to
  `sound_fire`.
- The format (custom data) is part of the pool key (`use_look`).
- A dressed volley's `mesh` and `material` are the look's; the bullet's texture
  is there as `PICTURE_BULLET_TEXTURE`. Without art and size a bullet is as big
  as its hitbox.
- `set_look(null)` gives the volley's own mesh, material and shader parameters
  back: `VolleyLook2D::plain_mesh` / `plain_material`, read with
  `get_plain_mesh()` (null = its own quad, which nobody else may hold: the next
  life resizes it). Children of a split take them along.
- Look at it: `tools/showcase/looks.sh` draws every preset in a window and saves the sheets;
  `laser_looks.gd` and `weapons.gd` next to it do it for beams and weapons.

Tests: `test_project/tests/look/` (`test_look_shaders`: every picture in every
layer compiles, own code; `test_look_paths`: the remembered way against the
flown one), the `look` feature of FeatureMix, the chaos
fuzz, the API storm. New layer property = a row in its `.inc`, a number in
`plan()`, its use in the shader. A class of Godot's used for the first time must
be in `build_profiles/build_profile.json` (its header is generated from it).

Renderers: `tools/renderer_check.py` (§18) draws every look, beam, status and
effect in each renderer and driver. What it taught:
- Shaders roll dice with whole numbers (`bb_roll`, `bb_dice`), never with the
  last bits of `sin()`: those are each driver's own, other pictures on every card.
- INSTANCE_CUSTOM is a half float in Compatibility: no time that grows in there.
  A clock starts over (looks 32 s, lasers 64 s) or rides in MODEL_MATRIX[2]
  (statuses, 4096 s), and every speed is a whole number of turns in that time.
- MultiMesh colors are linear light in an HDR 2D viewport of Forward+ and
  Mobile: `instance_color2d` (`core/instance_color2d.hpp`).
- Forward+ and Mobile blend in linear light with HDR 2D, Compatibility in sRGB:
  see-through and additive pictures differ there, plain sprites too.
- radeonsi builds a shader once more for numbers it branches on, here Godot's
  batch flags in Compatibility: whether a MultiMesh carries colors and custom
  data. The stand-in of a warm-up needs the exact format (`DrawnAs2D`), or the
  first shot waits 13 ms. See it: `AMD_DEBUG=vs,nir`, `opt.inline_uniforms`.
- Undefined GLSL that happens to work here need not on a phone: falling edges go through `bb_smooth` (smoothstep needs its
  first edge smaller), angles through `bb_angle` (atan of the middle), pow only of numbers >= 0
  (`look/test_look_shaders`). Android emulator with `-gpu swiftshader_indirect` (SwiftShader GLES 4.0.0.1): looks are huge or
  gone, a fault of that driver: in plain Godot shaders too a uniform array that is not the first of its block, read with a
  computed index, is garbage, and so is every uniform in `fragment()` (2027-01-01). Judge pictures with `-gpu host`.
