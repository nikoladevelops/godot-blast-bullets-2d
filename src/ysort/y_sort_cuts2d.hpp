#pragma once

#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>

namespace BlastBullets2D {

// The rows of a y-sorted node as somebody sees them who draws in a space of
// their own: at which height a point is, and where a line goes from one row
// into the next.
struct YSortCuts2D {
	// Rows per px of that space; row n is at n <= height < n + 1.
	double of_x = 0.0;
	double of_y = 0.0;
	double start = 0.0;

	YSortCuts2D() = default;
	YSortCuts2D(const godot::Transform2D &to_root, double offset, double step) :
			of_x(to_root.columns[0].y / step), of_y(to_root.columns[1].y / step), start((to_root.columns[2].y + offset) / step) {}

	double height(const godot::Vector2 &at) const {
		return of_x * at.x + of_y * at.y + start;
	}
	// Calls fn(share of the way) at every edge between two points, in order.
	template <typename F>
	void between(const godot::Vector2 &a, const godot::Vector2 &b, F &&fn) const {
		// One that goes through more rows gets longer pieces.
		constexpr double MOST = 4096.0;
		constexpr double FARTHEST = 1.0e9;
		const double from = height(a);
		const double to = height(b);
		const double way = to - from;
		if (!(std::abs(from) < FARTHEST && std::abs(to) < FARTHEST) || std::abs(way) < 1.0e-6) {
			return;
		}
		const double turn = way > 0.0 ? 1.0 : -1.0;
		const double every = turn * std::max(1.0, std::ceil(std::abs(way) / MOST));
		for (double edge = turn > 0.0 ? std::floor(from) + 1.0 : std::ceil(from) - 1.0; (to - edge) * turn > 0.0; edge += every) {
			fn((edge - from) / way);
		}
	}
};

} // namespace BlastBullets2D
