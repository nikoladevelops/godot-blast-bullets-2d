# 30. Sprite animations (`src/sprite/`)

Every system that plays a [SpriteFrames] goes through this module: bullet
volleys (spawn and `play_sprite_animation`), pickups (they spawn a volley),
effect layers (trails, one-shots, `spawn_layer_effect`), the laser body and
the five `LaserSpriteLook2D` slots (each names its animation). A new consumer uses it too; never read `get_frame_texture` and hand
the texture to a draw yourself.

| Piece | Where | Notes |
|---|---|---|
| Name rule | `resolve_sprite_animation2d` | pure: NULL_FRAMES / NO_ANIMATIONS / NO_FRAMES_ANYWHERE / RESOLVED / FELL_BACK. Empty or "default" = "default" when it has frames, else the first animation with frames (silent: the empty "default" of a fresh SpriteFrames never hides frames); a missing or empty explicit name falls back to the first animation with frames (the caller errors). Callers print their own class-prefixed texts (`BulletVolley2D:`, `EffectLayerData2D:`, `LaserData2D.<property>:`; pickups warn) |
| Timing rule | `sprite_anim_fps2d`, `sprite_frame_sec2d` | speed 0 = held (frame 0, never finishes; a one-shot effect has no playable time and is refused), NaN/INF/negative = 1 fps + one error; a non-finite duration = 0 s + one error (SpriteFrames stores NaN and INF as given) |
| Bake loop | `bake_sprite_animation2d` | THE frame loop: timing, null frames (refuse), every frame through `FrameTextureCache2D` (DRAWABLE, or WHITENED for `override_frame_color`); a `SpriteAnimBakeReport2D` carries what went wrong for the caller's texts. One `FrameImageReader2D` per bake |
| `SpriteAnim2D` | `sprite_anim2d.hpp` | frames, secs, ends (prefix sums), total, loop, held; `frame_at_looped` / `frame_for_local` (O(log F), the trail tick inlines them), `frame_at` / `texture_at` (lasers: loop or hold the last frame) |
| Size rule | `frame_draw_size2d` | `Texture2D::get_size()` (region + margin; zero region = the atlas) for the bullet quad, effect shards, pickups, laser point frames |
| Reader | `frame_image2d.*` | `FrameImageReader2D::read`: RGBA8 pixels as Godot draws the frame: rounded region (zero size = whole atlas per axis) at `margin.position` inside a `region + margin` box (cut at the box), nested atlases (depth 16), compressed images decompressed, mipmaps regenerated when the sheet had them; null when unreadable (non-finite / outside / overflowing region, non-finite or empty or > 16384 px box, undecodable format). A sheet is decoded once per reader (per bake) |
| Cache | `frame_texture_cache2d.*` | owned by `BulletFactory2D` (`frame_cache`; volleys reach it through `frame_cache()`, effect layers through their caller, lasers through `factory`). DRAWABLE: a plain texture is itself (no entry, identity kept); an AtlasTexture is baked into an ImageTexture of what it draws, because a mesh draw (MultiMesh, triangle array) hands the engine `get_rid()` and an AtlasTexture's RID is its whole atlas drawn with 0..1 UVs. WHITENED: `whiten_image_copy` of the drawn pixels. Keyed by source instance id, validated by `frame_signature2d` (atlas ids, regions, margins, base size: an edited region rebuilds), null entry = unreadable, bakes of freed sources dropped as the cache grows (`prune_freed`: a sweep past a mark that doubles what is left, so a session of level reloads keeps only live art), wholesale clear past 4096 per kind, full `reset()` clears. Readouts: `debug_get_frame_cache_stats()`, `debug_read_frame(texture, whiten)` |
| Shared cuts | `shared_frames2d.*` | characters only (they may have no factory yet): the ImageTexture cut from an AtlasTexture frame is one for all of them, checked by `frame_signature2d` and `clear_epoch`, held by `shared_ptr` in each character, freed with the last one. SpriteFrames itself is read at every assignment: it sends no `changed` for speed, loop, names or `animations =` (probed on 4.8), and that costs 8 us for 48 plain frames against 69 us for cutting 48 |

Contract (pinned by `integration/test_sprite_frames_contract.gd`, one table
of consumers; whiten cases in `volley/test_volley_fx_layers.gd`):
- A consumer row covers every rule at once: add a new system as a row of
  `CONSUMERS` (+ `PREFIXES`, `_build`, `_drawn`).
- An unreadable atlas frame draws the original texture with one warning per
  SpriteFrames and frame (`WarnOnce2D`, code 27: the data, not the spawn).
  Lasers bake per shot and latch every report per SpriteFrames and property
  (code 26).
- Bakes run at spawn / play / pool reuse; the tick never touches SpriteFrames.
  Per spawn: one resolve, one cast + one signature (atlas frames) + one hash
  lookup per frame. A miss costs one GPU readback per sheet per bake (and per
  region an O(region) blit): `populate_bullets_pool` takes it before the first
  shot.
- A texture repainted in place (same size) keeps its cached copy until a full
  `reset()`; a region, margin, atlas or size edit rebuilds on the next bake.
- Effect layers cache their bake on the layer (`bake_cache`, keyed by
  animation; setters invalidate, `set_trigger` too: a held trail draws, a held
  one-shot cannot). Edits inside the SpriteFrames itself are not seen by a
  cached layer bake (call `set_effect_layers` / reassign the frames).
