#include "patterns/shape_burst2d.hpp"

#include <cmath>

using namespace godot;

namespace BlastBullets2D {

void ShapeBurst2D::apply(const Vector2 &middle, std::vector<Transform2D> &slots, std::vector<real_t> &r_shares) const {
	r_shares.clear();
	if (!active() || slots.empty() || !middle.is_finite()) {
		return;
	}
	const size_t count = slots.size();
	r_shares.resize(count);
	// Doubles: the distance of two finite places never overflows here.
	double farthest = 0.0;
	for (size_t i = 0; i < count; ++i) {
		const Vector2 &at = slots[i].columns[2];
		const double distance = slots[i].is_finite() ? std::hypot((double)at.x - middle.x, (double)at.y - middle.y) : 0.0;
		farthest = MAX(farthest, distance);
	}
	// What float32 rounding alone puts between two equal places is no shape.
	const double noise = MAX(0.001, 1e-6 * (std::abs((double)middle.x) + std::abs((double)middle.y)));
	if (farthest <= noise) {
		r_shares.clear();
		return;
	}
	const double side = mode == SHRINK ? -1.0 : 1.0;
	const double radians = Math::deg_to_rad(angle_degrees);
	const double turn_cos = std::cos(radians) * side;
	const double turn_sin = std::sin(radians) * side;
	for (size_t i = 0; i < count; ++i) {
		Transform2D &slot = slots[i];
		if (!slot.is_finite()) {
			r_shares[i] = 1.0; // refused by the spawn, like without a burst
			continue;
		}
		const double dx = (double)slot.columns[2].x - middle.x;
		const double dy = (double)slot.columns[2].y - middle.y;
		const double distance = std::hypot(dx, dy);
		r_shares[i] = (real_t)(distance / farthest);
		if (distance > 0.0) {
			const double way_x = (dx * turn_cos - dy * turn_sin) / distance;
			const double way_y = (dx * turn_sin + dy * turn_cos) / distance;
			// The whole basis turns until its x axis points along the way: size
			// and mirroring stay.
			const double facing_x = slot.columns[0].x;
			const double facing_y = slot.columns[0].y;
			const double length = std::hypot(facing_x, facing_y);
			if (length > 0.0) {
				const double c = (facing_x * way_x + facing_y * way_y) / length;
				const double s = (facing_x * way_y - facing_y * way_x) / length;
				for (int axis = 0; axis < 2; ++axis) {
					const Vector2 column = slot.columns[axis];
					slot.columns[axis] = Vector2((real_t)(column.x * c - column.y * s), (real_t)(column.x * s + column.y * c));
				}
			}
		}
		if (start_scale != 1.0) {
			const Vector2 start((real_t)(middle.x + dx * start_scale), (real_t)(middle.y + dy * start_scale));
			if (start.is_finite()) {
				slot.columns[2] = start;
			}
		}
	}
}

} // namespace BlastBullets2D
