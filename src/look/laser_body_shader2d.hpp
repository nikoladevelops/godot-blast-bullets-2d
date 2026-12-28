#pragma once

#include <godot_cpp/variant/string.hpp>

namespace BlastBullets2D {

// LaserBodyLook2D's shader for one of its patterns. `hue`: its colors turn
// along the beam or with time.
godot::String laser_body_shader_code2d(int pattern, bool adds, bool hue);

} // namespace BlastBullets2D
