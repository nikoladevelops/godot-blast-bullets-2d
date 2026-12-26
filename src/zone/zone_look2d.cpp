#include "zone/zone_look2d.hpp"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace BlastBullets2D {

void ZoneMarks2D::set(int bullet, int amount, uint64_t epoch, ZoneShape2D::Side side) {
	if ((int)bullets.size() < amount) {
		bullets.resize((size_t)amount);
	}
	Mark &mark = bullets[(size_t)bullet];
	if (mark.side == ZoneShape2D::SIDE_NONE) {
		++inside;
	}
	mark = Mark{ epoch, side };
}

void ZoneMarks2D::clear(int bullet) {
	if ((size_t)bullet < bullets.size() && bullets[(size_t)bullet].side != ZoneShape2D::SIDE_NONE) {
		bullets[(size_t)bullet] = Mark();
		--inside;
	}
}

void ZoneLook2D::set_path(const ZoneShape2D &p_before, const ZoneShape2D &p_now) {
	before = p_before;
	now = p_now;
	shift = std::hypot(now.center_x - before.center_x, now.center_y - before.center_y) + std::abs(now.reach() - before.reach());
	// A bullet's way is straight in the frame of a zone that only moves. One
	// that turns is followed in steps of a fiftieth of a radian, where the
	// curve leaves its chord by 0.05 px a thousand px from the center.
	double turn = 0.0;
	if (!now.circle) {
		turn = std::remainder(std::atan2(now.sin_angle, now.cos_angle) - std::atan2(before.sin_angle, before.cos_angle), 2.0 * 3.14159265358979323846);
	}
	turned = turn;
	path = poses(std::max(1, (int)std::ceil(std::abs(turn) / 0.02)));
}

std::vector<ZoneShape2D> ZoneLook2D::poses(int steps) const {
	const double start = std::atan2(now.sin_angle, now.cos_angle) - turned;
	std::vector<ZoneShape2D> out((size_t)steps + 1, now);
	for (int k = 0; k < steps; ++k) { // the last one is `now` itself
		const double share = (double)k / steps;
		ZoneShape2D &pose = out[(size_t)k];
		pose.center_x = before.center_x + (now.center_x - before.center_x) * share;
		pose.center_y = before.center_y + (now.center_y - before.center_y) * share;
		if (turned != 0.0) {
			pose.cos_angle = std::cos(start + turned * share);
			pose.sin_angle = std::sin(start + turned * share);
		}
	}
	return out;
}

std::vector<ZoneShape2D> ZoneLook2D::stops() const {
	const double thickness = now.circle ? now.radius - now.inner_radius : std::min(now.half_x, now.half_y) * 2.0;
	const double way = shift + std::abs(turned) * now.reach();
	return poses((int)std::clamp(std::ceil(way / std::max(thickness, 1.0)), 1.0, 256.0));
}

} // namespace BlastBullets2D
