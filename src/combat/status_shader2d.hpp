#pragma once

#include <godot_cpp/variant/string.hpp>

#include <vector>

namespace BlastBullets2D {

// How many statuses are painted over one thing at once. More of them still do
// what they do, the oldest are only not seen.
inline constexpr int STATUS_LAYERS2D = 8;

// The shader that paints statuses (BulletStatus2D's surfaces) over a picture.
// One shader for all of them, so a new mix never compiles in the middle of a
// fight. `shell`: the one drawn around a bullet, which has no picture of its
// own. `own`: the code of the users' surfaces in the stack
// (`vec4 status_surface(vec4 color, vec2 spot, float time, float amount)`).
godot::String status_shader_code2d(bool shell, const std::vector<godot::String> &own);

} // namespace BlastBullets2D
