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

// The Compatibility renderer keeps these four as half floats: numbers up to
// 65504, whole ones exact up to 2048. So w holds 1 + the clock's whole seconds
// (0..31) + 32 x the seed's low part (0..15) + 512 x how
// steadily the bullet turns (0..3), negative once it is older than the clock is long; z holds
// 1 + the part of a second, negative for the seeds from 16 on.
inline void write_look_custom2d(float *out, const Vector2 &wake, float clock_sec, bool is_old, int seed, int steady) {
	constexpr float fastest = 60000.0f;
	const float whole = std::min(std::floor(clock_sec), (float)LOOK_CLOCK_SEC2D - 1.0f);
	const float w = 1.0f + whole + 32.0f * (float)(seed & 15) + 512.0f * (float)steady;
	const float z = 1.0f + (clock_sec - whole);
	out[0] = std::clamp((float)wake.x, -fastest, fastest);
	out[1] = std::clamp((float)wake.y, -fastest, fastest);
	out[2] = (seed & 16) != 0 ? -z : z;
	out[3] = is_old ? -w : w;
}

// What a bullet leaves in the air for a moment: its particles when it is gone
// (afterglow) or a LookBurst2D.
struct LookGhost2D {
	Vector2 axis_x; // as long as the bullet's size in px
	Vector2 axis_y;
	Vector2 origin;
	Vector2 wake;
	float clock_sec = 0.0f;
	bool is_old = false;
	int seed = 0;
	int number = 0; // makes its dice differ from its neighbors'
	Color color = Color(1, 1, 1, 1);
	int z_index = 0;
	bool z_as_relative = true;
	int visibility_layer = 1;
	int light_mask = 1;
};

} // namespace BlastBullets2D
