#pragma once

#include "look/look_layer2d.hpp"

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <algorithm>
#include <cmath>

namespace BlastBullets2D {

// The time a bullet's velocity takes to reach its wake (WAKE in
// look/look_shader2d.cpp).
inline constexpr float LOOK_WAKE_SEC2D = 0.08f;

// The fastest wake, in px per second: half floats end at 65504, and the squares
// of absurd speeds leave float32.
inline constexpr float LOOK_FASTEST_WAKE2D = 60000.0f;

// As fast as a wake may be, the way `way` leads (nowhere: not at all).
inline Vector2 fastest_wake2d(const Vector2 &way) {
	const double length = std::hypot((double)way.x, (double)way.y);
	if (!(length > 0.0) || !std::isfinite(length)) {
		return Vector2();
	}
	const double scale = (double)LOOK_FASTEST_WAKE2D / length;
	return Vector2((real_t)(way.x * scale), (real_t)(way.y * scale));
}

// The wake something of this velocity starts with.
inline Vector2 wake_of2d(const Vector2 &velocity) {
	return std::hypot((double)velocity.x, (double)velocity.y) <= (double)LOOK_FASTEST_WAKE2D ? velocity : fastest_wake2d(velocity);
}

// One MultiMesh instance the look shader draws: Godot's eight transform
// floats, whose third and seventh it never reads itself (`spare`), and the
// four of INSTANCE_CUSTOM.
inline void write_look_pose2d(float *out, const Vector2 &axis_x, const Vector2 &axis_y, const Vector2 &origin, const Vector2 &spare) {
	out[0] = axis_x.x;
	out[1] = axis_y.x;
	out[2] = spare.x;
	out[3] = origin.x;
	out[4] = axis_x.y;
	out[5] = axis_y.y;
	out[6] = spare.y;
	out[7] = origin.y;
}

// How many bullets differ in what they roll in the shader (never INSTANCE_ID:
// y-sorted, a bullet has another one in every row).
inline constexpr int LOOK_SEEDS2D = 512;

// The Compatibility renderer keeps these four as half floats: ten bits behind
// the first one, numbers up to 65504. So w holds 1 + the clock's whole seconds
// (0..31) + 32 x the seed's lowest four bits, negative once it is older than
// the clock is long; z holds
// 1 + the part of a second, times two to the power of the seed's highest four
// bits, negative for the one between.
inline void write_look_custom2d(float *out, const Vector2 &wake, float clock_sec, bool is_old, int seed) {
	const float whole = std::min(std::floor(clock_sec), (float)LOOK_CLOCK_SEC2D - 1.0f);
	const float w = 1.0f + whole + 32.0f * (float)(seed & 15);
	// Rounded up to 2 it would be another seed.
	const float z = std::ldexp(1.0f + std::clamp(clock_sec - whole, 0.0f, 1023.0f / 1024.0f), (seed >> 5) & 15);
	out[0] = (float)wake.x;
	out[1] = (float)wake.y;
	out[2] = (seed & 16) != 0 ? -z : z;
	out[3] = is_old ? -w : w;
}

// What a bullet leaves in the air for a moment: its particles when it is gone
// (afterglow) or a LookBurst2D.
struct LookGhost2D {
	Vector2 axis_x; // as long as the bullet's size in px
	Vector2 axis_y;
	Vector2 origin;
	Vector2 wake; // no faster than LOOK_FASTEST_WAKE2D: wake_of2d
	float clock_sec = 0.0f;
	bool is_old = false;
	int seed = 0;
	uint32_t path = 0; // of LookPaths2D, handed over by the bullet
	int number = 0; // makes its dice differ from its neighbors'
	Color color = Color(1, 1, 1, 1);
	int z_index = 0;
	bool z_as_relative = true;
	int visibility_layer = 1;
	int light_mask = 1;
	float y_sort_offset = 0.0f; // px farther down than it is drawn
	double delay_sec = 0.0; // until it is seen
};

} // namespace BlastBullets2D
