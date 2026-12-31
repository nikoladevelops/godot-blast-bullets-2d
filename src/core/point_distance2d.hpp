#pragma once

#include <godot_cpp/variant/vector2.hpp>

namespace BlastBullets2D {

// Compare and rank points without squaring in float: two distinct distances
// could otherwise both become infinity, or both round down to zero.
inline double squared_distance2d(const godot::Vector2 &a, const godot::Vector2 &b) {
	const double dx = (double)a.x - (double)b.x;
	const double dy = (double)a.y - (double)b.y;
	return dx * dx + dy * dy;
}

} // namespace BlastBullets2D
