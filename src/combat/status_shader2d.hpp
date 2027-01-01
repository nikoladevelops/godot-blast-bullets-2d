#pragma once

#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

// How many statuses are painted over one thing at once. More of them still do
// what they do, the oldest are only not seen.
inline constexpr int STATUS_LAYERS2D = 8;

// Old SwiftShader GLES cannot bind a material uniform block on a lit canvas item.
bool status_uses_texture2d();

// A hit with nothing else to paint.
godot::String flash_shader_code2d();

// The shader that paints statuses (BulletStatus2D's surfaces) over a picture.
// `surfaces`: a bit per BulletStatus2D::Surface it can paint; drivers take far
// longer than twice as long for twice as many. With `own` it holds all. `shell`: the one drawn around a bullet, which has no picture of its
// own. `own`: the code of the users' surfaces in the stack
// (`vec4 status_surface(vec4 color, vec2 spot, float time, float amount)`).
godot::String status_shader_code2d(bool shell, const std::vector<godot::String> &own, uint32_t surfaces);

inline constexpr uint32_t ALL_STATUS_SURFACES2D = ~0u;

// The include file for shaders of the user's own: `bb_status(COLOR, UV)`. The
// shipped shaders/status_surface.gdshaderinc is exactly this text.
godot::String status_include_code2d();
// What it reads per canvas item (CachedStringNames2D::status_instance): a head, then two
// vectors for each of the newest STATUS_INSTANCE_LAYERS2D statuses.
inline constexpr int STATUS_INSTANCE_LAYERS2D = 4;
inline constexpr int STATUS_INSTANCE_VECTORS2D = 1 + 2 * STATUS_INSTANCE_LAYERS2D;

} // namespace BlastBullets2D
