#pragma once

#include <cmath>

namespace BlastBullets2D {
// A deadline on a tick boundary may be a rounding error away after repeated subtractions.
constexpr double PERIODIC_EPSILON2D = 1e-9;

// After one due event, keep its phase but skip any other deadlines crossed
// by this tick. The usual case is a single addition, even on a late tick.
inline double next_periodic_wait2d(double left, double interval) {
	if (interval <= 0.0) {
		return 0.0;
	}
	const double next = left + interval;
	if (next > PERIODIC_EPSILON2D) {
		return next;
	}
	const double wait = interval - std::fmod(-left, interval);
	return wait > PERIODIC_EPSILON2D ? wait : interval;
}
} // namespace BlastBullets2D
