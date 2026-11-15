#pragma once

#include "core/graze_targets2d.hpp"
#include "data/graze_zone2d.hpp"

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// One ring as a graze preview draws it (plain values, never a node pointer).
struct GrazePreviewCircle2D {
	Vector2 center;
	real_t radius = 0.0;
	Color color;
	int zone_index = 0;
	int ring_index = 0;
	uint64_t target_id = 0;
	bool operator==(const GrazePreviewCircle2D &o) const {
		return center == o.center && radius == o.radius && color == o.color && zone_index == o.zone_index && ring_index == o.ring_index && target_id == o.target_id;
	}
};

// The graze ring preview (BulletSpawner2D's editor preview, and at runtime
// with graze_preview_during_runtime) is a RenderingServer canvas item the
// spawner owns (PatternSpawner2D::refresh_graze_preview): it stores these
// plain values and repaints only when they changed.

// Appends the rings of `zone` around each of `targets` (resolved by the
// zone's graze detector, so a preview draws exactly what the runtime
// tests). Inner rings use the zone's preview_color, each larger ring 0.7x
// fainter.
inline void append_graze_zone_circles2d(const GrazeZone2D &zone, int zone_index, const GrazeTarget2D *targets, int count, std::vector<GrazePreviewCircle2D> &r_circles) {
	const int rings = CLAMP(zone.ring_count, 1, GrazeZone2D::MAX_RINGS);
	for (int r = 0; r < rings; ++r) {
		int rank = 0;
		for (int o = 0; o < rings; ++o) {
			if (zone.ring_radii[o] < zone.ring_radii[r] || (zone.ring_radii[o] == zone.ring_radii[r] && o < r)) {
				++rank;
			}
		}
		Color color = zone.preview_color;
		color.a *= (float)std::pow(0.7, (double)rank);
		for (int k = 0; k < count; ++k) {
			GrazePreviewCircle2D circle;
			circle.center = targets[k].position;
			circle.radius = zone.ring_radii[r];
			circle.color = color;
			circle.zone_index = zone_index;
			circle.ring_index = r;
			circle.target_id = graze_is_point_target2d(targets[k].id) ? 0 : targets[k].id; // a point is no node
			r_circles.push_back(circle);
		}
	}
}

} // namespace BlastBullets2D
