#include "laser/laser_body_strip2d.hpp"

#include "core/color_math2d.hpp"
#include "laser/laser_geometry2d.hpp"

#include <algorithm>
#include <cmath>

using namespace godot;

namespace BlastBullets2D {

namespace {
// A strip whose sides are not parallel (or whose color changes) is cut into
// pieces over its length: a triangle bends its picture otherwise.
constexpr int PIECES = 12;
// The math of a strip must stay finite, whatever the settings multiply to.
constexpr double WIDEST = 1.0e7;
constexpr double FARTHEST = 1.0e6;
} // namespace

void LaserBodyStrip2D::begin(const LaserBodySettings2D &settings, const Color &p_tint, const Ref<Gradient> &p_ramp, double width, double full_width, double p_end_fade) {
	mesh.clear();
	look = &settings;
	tint = p_tint;
	ramp = p_ramp.ptr();
	const double drawn = width * settings.width_scale * 0.5;
	half = std::isfinite(drawn) ? Math::clamp(drawn, 0.0, WIDEST) : 0.0;
	const double best = full_width * settings.width_scale;
	unit = std::isfinite(best) ? Math::clamp(best, 1.0e-3, WIDEST) : WIDEST;
	end_fade = p_end_fade;
}

Color LaserBodyStrip2D::color_at(double share) const {
	if (ramp == nullptr) {
		return tint;
	}
	const Color sampled = ramp->sample((float)share);
	return color_is_finite2d(sampled) ? tint * sampled : tint;
}

// A round end: the square around a disc, from `back` to `front` radii along
// `axis`. The shader finds its middle by the number in UV.y.
void LaserBodyStrip2D::add_round(const Vector2 &at, const Vector2 &axis, double radius, double back, double front, double place, const Color &color) {
	if (!(radius > 1.0e-3) || !(color.a > 0.0f)) {
		return;
	}
	const Vector2 ahead = axis * (real_t)std::min(radius, WIDEST);
	const Vector2 side(-ahead.y, ahead.x);
	const double number = 1.0 + std::floor(Math::fposmod(place, 4.0) * 256.0);
	const int32_t first = (int32_t)mesh.points.size();
	for (const double along : { back, front }) {
		for (const double across : { 1.0, -1.0 }) {
			mesh.points.push_back(at + ahead * (real_t)along + side * (real_t)across);
			mesh.uvs.push_back(Vector2((real_t)(place + along * 0.5), (real_t)(number * 8.0 + 0.5 - across * 0.5)));
			mesh.colors.push_back(color);
			if (mesh.cuts != nullptr) {
				mesh.grounds.push_back(at);
			}
		}
	}
	mesh.indices.insert(mesh.indices.end(), { first, first + 1, first + 2, first + 1, first + 3, first + 2 });
}

void LaserBodyStrip2D::add_beam(const std::vector<Vector2> &points, double place) {
	double total = 0.0;
	for (size_t k = 1; k < points.size(); ++k) {
		total += (double)segment_length2d(points[k - 1], points[k]);
	}
	if (look == nullptr || !(half > 1.0e-3) || !(total > 0.0) || !std::isfinite(total)) {
		return;
	}
	const double fade = std::min(end_fade, total * 0.5);
	const double first = look->muzzle_width;
	const double last = look->tip_width;
	const auto half_at = [&](double share) { return std::min(half * (first + (last - first) * share), WIDEST); };
	const auto place_at = [&](double walked) { return place + std::min(walked / unit, FARTHEST); };
	const auto section = [&](const Vector2 &at, const Vector2 &across, double walked, bool connect) {
		const double share = walked / total;
		Color color = color_at(share);
		if (fade > 0.0) {
			color.a *= (float)Math::clamp(std::min(walked, total - walked) / fade, 0.0, 1.0);
		}
		const Vector2 offset = across * (real_t)half_at(share);
		const real_t u = (real_t)place_at(walked);
		mesh.points.insert(mesh.points.end(), { at + offset, at, at - offset });
		mesh.uvs.insert(mesh.uvs.end(), { Vector2(u, 0.0f), Vector2(u, 0.5f), Vector2(u, 1.0f) });
		mesh.colors.insert(mesh.colors.end(), 3, color);
		if (mesh.cuts != nullptr) {
			mesh.grounds.insert(mesh.grounds.end(), 3, at);
		}
		if (connect) {
			mesh.join(3);
		}
	};

	const bool changes = ramp != nullptr || first != last;
	Vector2 start_axis;
	Vector2 axis;
	double walked = 0.0;
	Vector2 end;
	bool started = false;
	for (size_t k = 1; k < points.size(); ++k) {
		const Vector2 a = points[k - 1];
		const double length = (double)segment_length2d(a, points[k]);
		if (!(length > 0.0)) {
			continue;
		}
		const Vector2 next = (points[k] - a) / (real_t)length;
		const Vector2 normal(-next.y, next.x);
		if (!started) {
			started = true;
			start_axis = next;
			section(a, normal, walked, false);
		} else {
			const Vector2 before(-axis.y, axis.x);
			const real_t cos_turn = axis.x * next.x + axis.y * next.y;
			if (cos_turn >= (real_t)0.0) {
				section(a, (before + normal) / ((real_t)1.0 + cos_turn), walked, true);
			} else { // a reflection: too sharp for one section
				section(a, before, walked, true);
				section(a, normal, walked, false);
			}
		}
		// The places inside the segment where the strip bends, in order.
		double cuts[PIECES + 2];
		int n = 0;
		const int pieces = changes ? (int)Math::clamp(std::ceil(PIECES * length / total), 1.0, (double)PIECES) : 1;
		for (int p = 1; p < pieces; ++p) {
			cuts[n++] = length * p / pieces;
		}
		if (fade > 0.0) {
			for (const double at : { fade - walked, total - fade - walked }) {
				if (at > 0.0 && at < length) {
					cuts[n++] = at;
				}
			}
			std::sort(cuts, cuts + n);
		}
		for (int i = 0; i < n; ++i) {
			section(a + next * (real_t)cuts[i], normal, walked + cuts[i], true);
		}
		walked += length;
		axis = next;
		end = points[k];
	}
	if (!started) {
		return;
	}
	walked = std::min(walked, total);
	section(end, Vector2(-axis.y, axis.x), walked, true);

	const Vector2 front = points.front();
	const Color front_color = color_at(0.0);
	const Color end_color = color_at(1.0);
	if (look->round_ends && !(fade > 0.0)) {
		add_round(front, start_axis, half_at(0.0), -1.0, 0.0, place, front_color);
		add_round(end, axis, half_at(1.0), 0.0, 1.0, place_at(walked), end_color);
	}
	add_round(front, start_axis, half * look->muzzle_flare, -1.0, 1.0, place, front_color);
	add_round(end, axis, half * look->tip_flare, -1.0, 1.0, place_at(walked), end_color);
}

} // namespace BlastBullets2D
