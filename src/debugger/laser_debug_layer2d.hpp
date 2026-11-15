#pragma once

#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// One box a laser's contact query tests this tick (laser_query_box2d): its
// pose and half extents, and the laser and beam it belongs to. The collision
// debugger's laser overlay (BulletFactory2D::refresh_laser_debug_layer, a
// canvas item) draws these as a translucent fill with an outline.
struct LaserDebugBox2D {
	Transform2D pose;
	Vector2 extents;
	uint64_t laser_id = 0;
	int beam = 0;
};

} // namespace BlastBullets2D
