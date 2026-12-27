#pragma once

#include "core/transform_math2d.hpp"

#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>

namespace BlastBullets2D {
using namespace godot;

// Seconds until something fired now at `speed` px/s from the end of a barrel
// `barrel` px long meets a target that is `way` away from the barrel's pivot
// and moves at `velocity`; -1 when it never does.
inline double seconds_to_meet2d(const Vector2 &way, const Vector2 &velocity, double speed, double barrel) {
	// |way + velocity t| = barrel + speed t
	const double a = (double)velocity.x * velocity.x + (double)velocity.y * velocity.y - speed * speed;
	const double b = 2.0 * ((double)way.x * velocity.x + (double)way.y * velocity.y - barrel * speed);
	const double c = (double)way.x * way.x + (double)way.y * way.y - barrel * barrel;
	if (c <= 0.0) {
		return 0.0; // nearer than the muzzle
	}
	if (std::abs(a) < 1.0e-9) {
		return b < 0.0 ? -c / b : -1.0;
	}
	const double root = b * b - 4.0 * a * c;
	if (!(root >= 0.0)) {
		return -1.0;
	}
	const double q = std::sqrt(root);
	const double early = std::min((-b - q) / (2.0 * a), (-b + q) / (2.0 * a));
	const double late = std::max((-b - q) / (2.0 * a), (-b + q) / (2.0 * a));
	return early >= 0.0 ? early : (late >= 0.0 ? late : -1.0);
}

// `now` turned toward `wanted` by at most `step` (all radians, 0 = the rest
// direction), never through the part `half_arc` leaves out.
inline double turn_in_arc2d(double now, double wanted, double step, double half_arc) {
	now = wrap_angle_pi2d(now);
	wanted = wrap_angle_pi2d(wanted);
	double way = wanted - now;
	if (half_arc < Math::PI) {
		way = std::clamp(wanted, -half_arc, half_arc) - now;
	} else {
		way = wrap_angle_pi2d(way);
	}
	return now + std::clamp(way, -step, step);
}

} // namespace BlastBullets2D
