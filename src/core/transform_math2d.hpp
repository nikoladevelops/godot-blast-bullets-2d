#pragma once

#include "godot_cpp/core/math.hpp"
#include "godot_cpp/variant/aabb.hpp"
#include "godot_cpp/variant/transform2d.hpp"
#include "godot_cpp/variant/vector2.hpp"

#include <algorithm>
#include <limits>

namespace BlastBullets2D {
using namespace godot;

// Central transform-invertibility check. get_scale().length_squared()
// alone accepts singular bases like scale (0,1) (det == 0) whose
// affine_inverse() is garbage. Every conversion/validation path (volleys,
// patterns, the spawner) uses this one definition.
// Finite as a double AND as real_t: a finite double above FLT_MAX turns into
// INF when narrowed (float builds), so setters feeding real_t math refuse it
// up front instead of failing at every shot or every bullet.
inline bool is_finite_real2d(double v) {
	return Math::is_finite(v) && Math::is_finite((real_t)v);
}

// Same for values handed to the engine as 32-bit floats whatever real_t is
// (AudioStreamPlayer2D volume, distance, attenuation, panning).
inline bool is_finite_float2d(double v) {
	return Math::is_finite(v) && Math::is_finite((float)v);
}

// Fixed bounds for every multimesh the plugin draws (bullets, effect
// shards, debugger shapes). A 2D canvas item culls by the bounds it had when
// drawn, and instances move every tick: a box wider than any game world means
// nothing is ever culled by stale bounds (the old +-100000 px box made bullets
// and effects vanish past 100k px; the debugger had none and lost its shapes).
inline AABB never_culled_aabb2d() {
	constexpr real_t extent = (real_t)1.0e12;
	return AABB(Vector3(-extent, -extent, -1.0f), Vector3(2.0f * extent, 2.0f * extent, 2.0f));
}

// Finite parts can add up to INF: then the largest number of that sign, so
// whatever reads the sum stays finite.
_ALWAYS_INLINE_ Vector2 within_real2d(const Vector2 &sum) {
	constexpr real_t most = std::numeric_limits<real_t>::max();
	return Vector2(std::max(-most, std::min(most, sum.x)), std::max(-most, std::min(most, sum.y)));
}

// An angle wrapped into [-PI, PI) in constant time. Subtracting TAU in a loop
// never ends once TAU is below half the angle's ULP (~1e8 rad as a float, a
// huge spin or node rotation); a non-finite angle becomes 0.
inline double wrap_angle_pi2d(double angle) {
	if (!Math::is_finite(angle)) {
		return 0.0;
	}
	if (Math::abs(angle) <= 64.0 * Math::TAU) {
		// Ordinary angles: the classic loop (at most 64 steps), so results
		// stay bit-identical to the code this replaced.
		while (angle > Math::PI) {
			angle -= Math::TAU;
		}
		while (angle < -Math::PI) {
			angle += Math::TAU;
		}
		return angle;
	}
	return Math::fposmod(angle + Math::PI, Math::TAU) - Math::PI;
}

// v.normalized() that survives a vector whose squared length overflows a
// float (|v| ~1e20: normalized() divides by sqrt(INF) and returns (0, 0), a
// bullet then stalls for good). Ordinary vectors take exactly normalized()
// (bit-identical); only the overflowing ones are scaled down first. Zero or
// non-finite in, (0, 0) out.
// Inline on purpose: godot-cpp's Vector2::normalized() is an out-of-line call
// (a PLT call per bullet in the hot paths). The same operations as
// Vector2::normalize(), so the results are bit-identical.
inline Vector2 normalized_inline2d(const Vector2 &v, real_t l2) {
	const real_t l = Math::sqrt(l2);
	return Vector2(v.x / l, v.y / l);
}
inline Vector2 safe_normalized2d(const Vector2 &v) {
	const real_t l2 = v.x * v.x + v.y * v.y;
	if (Math::is_finite(l2)) {
		return l2 > (real_t)0.0 ? normalized_inline2d(v, l2) : Vector2();
	}
	const real_t big = MAX(Math::abs(v.x), Math::abs(v.y));
	if (!Math::is_finite(big) || !(big > (real_t)0.0)) {
		return Vector2();
	}
	const Vector2 scaled(v.x / big, v.y / big);
	return normalized_inline2d(scaled, scaled.x * scaled.x + scaled.y * scaled.y);
}

// The heading after a turn from `heading` towards `aim` by `most` radians at
// most (0 = all the way). Always a unit vector; without an aim it stays.
inline Vector2 turned_towards2d(const Vector2 &heading, const Vector2 &aim, real_t most) {
	const Vector2 to = safe_normalized2d(aim);
	if (to.x == (real_t)0.0 && to.y == (real_t)0.0) {
		return heading;
	}
	if (!(most > (real_t)0.0)) {
		return to;
	}
	const Vector2 from = safe_normalized2d(heading);
	const real_t turn = Math::atan2(from.x * to.y - from.y * to.x, from.x * to.x + from.y * to.y);
	if (Math::abs(turn) <= most) {
		return to;
	}
	const real_t c = Math::cos(most);
	const real_t s = turn > (real_t)0.0 ? Math::sin(most) : -Math::sin(most);
	return safe_normalized2d(Vector2(from.x * c - from.y * s, from.x * s + from.y * c));
}

inline bool is_transform_invertible_safe2d(const Transform2D &t) {
	if (!t.is_finite()) {
		return false;
	}
	const Vector2 x = t.columns[0];
	const Vector2 y = t.columns[1];
	if (!x.is_finite() || !y.is_finite()) {
		return false;
	}
	const real_t det = x.x * y.y - x.y * y.x;
	return Math::is_finite(det) && Math::abs(det) > (real_t)1e-8;
}

// A pose that is safe to hand to the physics server and the MultiMesh: every
// component finite, the basis columns' squares and the determinant finite
// (float32 overflows to infinity around 1.8e19 per component) and the basis
// not singular. Used where a setting multiplies a pose (spawner scale rolls,
// pickup scale) so a huge value falls back instead of corrupting a volley.
inline bool transform_is_sane2d(const Transform2D &t) {
	for (int c = 0; c < 3; ++c) {
		if (!Math::is_finite(t.columns[c].x) || !Math::is_finite(t.columns[c].y)) {
			return false;
		}
	}
	const real_t x_sq = t.columns[0].x * t.columns[0].x + t.columns[0].y * t.columns[0].y;
	const real_t y_sq = t.columns[1].x * t.columns[1].x + t.columns[1].y * t.columns[1].y;
	const real_t det = t.columns[0].x * t.columns[1].y - t.columns[0].y * t.columns[1].x;
	return Math::is_finite(x_sq) && Math::is_finite(y_sq) && Math::is_finite(det) && det != 0.0f;
}

// A pose spawn_volley accepts: sane (above) AND not near-singular (the same
// thresholds as the spawn validation). A tiny scale setting passes the sane
// test yet makes the spawn refuse the pose: a derived pose (split children,
// pickups) falls back on this instead of losing the spawn.
inline bool transform_is_spawnable2d(const Transform2D &t) {
	if (!transform_is_sane2d(t) || !is_transform_invertible_safe2d(t)) {
		return false;
	}
	const real_t x_sq = t.columns[0].x * t.columns[0].x + t.columns[0].y * t.columns[0].y;
	const real_t y_sq = t.columns[1].x * t.columns[1].x + t.columns[1].y * t.columns[1].y;
	return x_sq + y_sq >= (real_t)0.00000001;
}

// One MultiMesh 2D instance in the buffer layout set_buffer expects:
// row-major 2x4 (x.x, y.x, 0, origin.x, x.y, y.y, 0, origin.y).
_ALWAYS_INLINE_ void write_multimesh_transform2d(float *out, const Transform2D &t) {
	out[0] = t.columns[0][0];
	out[1] = t.columns[1][0];
	out[2] = 0;
	out[3] = t.columns[2][0];
	out[4] = t.columns[0][1];
	out[5] = t.columns[1][1];
	out[6] = 0;
	out[7] = t.columns[2][1];
}

// A pose between two others that differ by a turn: true and `r_pose` written
// when it is a small one (up to about 41 degrees) and the size stayed. No
// trigonometry: sin(t a) / sin(a) as a polynomial of cos(a) - 1, exact to
// the last bit or two of a float (D. Eberly, "A fast and accurate algorithm
// for computing SLERP").
inline bool blend_small_turn2d(const Transform2D &from, const Transform2D &to, real_t t, Transform2D &r_pose) {
	const Vector2 &ax = from.columns[0];
	const Vector2 &ay = from.columns[1];
	const Vector2 &bx = to.columns[0];
	const Vector2 &by = to.columns[1];
	const real_t ax_sq = ax.x * ax.x + ax.y * ax.y;
	const real_t ay_sq = ay.x * ay.x + ay.y * ay.y;
	const real_t bx_sq = bx.x * bx.x + bx.y * bx.y;
	const real_t by_sq = by.x * by.x + by.y * by.y;
	const real_t turn_x = ax.x * bx.x + ax.y * bx.y; // cos(turn) times the size squared
	const real_t turn_y = ay.x * by.x + ay.y * by.y;
	constexpr real_t SAME = 1.0e-4;
	const bool is_small_turn = Math::abs(ax_sq - bx_sq) <= SAME * ax_sq && Math::abs(ay_sq - by_sq) <= SAME * ay_sq && turn_x >= (real_t)0.75 * ax_sq && Math::abs(turn_x * ay_sq - turn_y * ax_sq) <= SAME * ax_sq * ay_sq;
	if (!is_small_turn || !(ax_sq > (real_t)0.0)) { // NaN and overflow end here too
		return false;
	}
	const real_t c = turn_x / ax_sq - (real_t)1.0;
	const auto share = [c](real_t part) {
		const real_t sq = part * part;
		const real_t b1 = (sq - (real_t)1.0) * (real_t)(1.0 / 3.0) * c;
		const real_t b2 = (sq * (real_t)(1.0 / 10.0) - (real_t)(2.0 / 5.0)) * c;
		const real_t b3 = (sq * (real_t)(1.0 / 21.0) - (real_t)(3.0 / 7.0)) * c;
		const real_t b4 = (sq * (real_t)(1.0 / 36.0) - (real_t)(4.0 / 9.0)) * c;
		const real_t b5 = (sq * (real_t)(1.0 / 55.0) - (real_t)(5.0 / 11.0)) * c;
		const real_t b6 = (sq * (real_t)(1.0 / 78.0) - (real_t)(6.0 / 13.0)) * c;
		return part * ((real_t)1.0 + b1 * ((real_t)1.0 + b2 * ((real_t)1.0 + b3 * ((real_t)1.0 + b4 * ((real_t)1.0 + b5 * ((real_t)1.0 + b6))))));
	};
	const real_t of_from = share((real_t)1.0 - t);
	const real_t of_to = share(t);
	r_pose.columns[0] = Vector2(ax.x * of_from + bx.x * of_to, ax.y * of_from + bx.y * of_to);
	r_pose.columns[1] = Vector2(ay.x * of_from + by.x * of_to, ay.y * of_from + by.y * of_to);
	r_pose.columns[2] = from.columns[2].lerp(to.columns[2], t);
	return true;
}

} //namespace BlastBullets2D
