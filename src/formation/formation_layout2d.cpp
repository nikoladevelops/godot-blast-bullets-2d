#include "formation/formation_layout2d.hpp"

#include <godot_cpp/core/math.hpp>

#include <cmath>

using namespace godot;

namespace BlastBullets2D {

namespace {

Vector2 at_angle(double radius, double angle) {
	return Vector2((real_t)(radius * std::cos(angle)), (real_t)(radius * std::sin(angle)));
}

// `count` slots over concentric rings, inner ring first; what does not divide
// evenly goes to the outer rings (they have the room).
void ring_layout(const FormationSettings2D &s, int count, std::vector<FormationSpot2D> &r_spots) {
	const int rings = MIN(s.ring_count, MAX(count, 1));
	const int base = count / rings;
	const int extra = count % rings;
	const bool closed = s.arc_degrees >= 360.0;
	const double arc = Math::deg_to_rad(s.arc_degrees);
	for (int r = 0; r < rings; ++r) {
		const int here = base + (r >= rings - extra ? 1 : 0);
		const double radius = s.radius + s.ring_spacing * r;
		// A full ring starts ahead; an arc spreads around ahead, both ends used.
		const double step = closed ? Math::TAU / MAX(here, 1) : (here > 1 ? arc / (here - 1) : 0.0);
		const double start = closed || here < 2 ? 0.0 : -0.5 * arc;
		for (int k = 0; k < here; ++k) {
			FormationSpot2D spot;
			spot.local = at_angle(radius, start + step * k);
			spot.reversed = s.alternate_rings && (r & 1) != 0;
			r_spots.push_back(spot);
		}
	}
}

} // namespace

void formation_layout2d(const FormationSettings2D &s, int count, std::vector<FormationSpot2D> &r_spots) {
	r_spots.clear();
	if (count <= 0) {
		return;
	}
	r_spots.reserve((size_t)count);
	if (s.layout == FORMATION_LAYOUT_RING) {
		ring_layout(s, count, r_spots);
		return;
	}
	const double angle = Math::deg_to_rad(s.wing_angle_degrees);
	const int columns = CLAMP(s.columns, 1, count); // more would be one row, too
	const int rows = (count + columns - 1) / columns;
	for (int k = 0; k < count; ++k) {
		FormationSpot2D spot;
		switch (s.layout) {
			case FORMATION_LAYOUT_LINE: // across the forward axis, centered
				spot.local = Vector2(0, (real_t)((k - 0.5 * (count - 1)) * s.spacing));
				break;
			case FORMATION_LAYOUT_WINGS: { // left, right, left, ... behind the leader
				const double along = (k / 2 + 1) * s.spacing;
				const double side = (k & 1) != 0 ? 1.0 : -1.0;
				spot.local = Vector2((real_t)(-along * std::cos(angle)), (real_t)(side * along * std::sin(angle)));
			} break;
			case FORMATION_LAYOUT_GRID: { // front row first, every row centered
				const int row = k / columns;
				const int in_row = MIN(columns, count - row * columns);
				spot.local = Vector2((real_t)((0.5 * (rows - 1) - row) * s.spacing), (real_t)((k % columns - 0.5 * (in_row - 1)) * s.spacing));
			} break;
			case FORMATION_LAYOUT_CUSTOM:
				spot.local = k < s.custom_slots.size() ? s.custom_slots[k] : Vector2();
				break;
			default: // Trail: placed on the path
				break;
		}
		r_spots.push_back(spot);
	}
}

void FormationTrail2D::start(const Vector2 &center, const Vector2 &forward) {
	samples.clear();
	first = 0;
	samples.push_back({ center, 0.0 });
	head = center;
	back = -forward;
}

double FormationTrail2D::head_distance() const {
	if (samples.empty()) {
		return 0.0;
	}
	const Sample &last = samples.back();
	return last.at + std::hypot((double)head.x - last.position.x, (double)head.y - last.position.y);
}

void FormationTrail2D::move_to(const Vector2 &center, double grain, double reach) {
	head = center;
	const double at = head_distance();
	if (!samples.empty() && std::isfinite(at) && at - samples.back().at >= grain) {
		samples.push_back({ center, at });
	}
	// The sample before the reach stays: the last slot stands on its segment.
	while (first + 1 < samples.size() && samples[first + 1].at < at - reach) {
		++first;
	}
	if (first > 64 && first * 2 > samples.size()) {
		samples.erase(samples.begin(), samples.begin() + (std::ptrdiff_t)first);
		first = 0;
	}
}

void FormationTrail2D::place(double from, double spacing, int count, std::vector<Vector2> &r_points) const {
	r_points.resize((size_t)MAX(count, 0));
	if (samples.empty()) {
		return;
	}
	// Walked once from the head back: the slots come in that order.
	size_t next = samples.size(); // the newer end of the segment (size = the head)
	Vector2 newer = head;
	double newer_at = head_distance();
	for (int k = 0; k < count; ++k) {
		const double at = from - spacing * (k + 1);
		while (next > first && samples[next - 1].at > at) {
			--next;
			newer = samples[next].position;
			newer_at = samples[next].at;
		}
		if (next == first) { // before the first sample: straight back
			r_points[(size_t)k] = samples[first].position + back * (real_t)(samples[first].at - at);
			continue;
		}
		const Sample &older = samples[next - 1];
		const double length = newer_at - older.at;
		const double share = length > 0.0 ? CLAMP((at - older.at) / length, 0.0, 1.0) : 0.0;
		r_points[(size_t)k] = older.position + (newer - older.position) * (real_t)share;
	}
}

} // namespace BlastBullets2D
