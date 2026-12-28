#pragma once

#include "core/transform_math2d.hpp"
#include <godot_cpp/variant/transform2d.hpp>

#include <vector>

namespace BlastBullets2D {
using namespace godot;

// Turns a pattern into a shape that grows (or shrinks) and stays itself: every
// bullet flies away from the pattern's middle (or into it), as fast as it is
// far from it. All the places scale by the same factor at every moment, so a
// heart stays that heart. Plain math on the posed slots of one shot.
struct ShapeBurst2D {
	// Serialized ids (BulletSpawner2D.shape_burst_mode): never renumber.
	enum Mode : int {
		OFF = 0,
		GROW = 1,
		SHRINK = 2,
	};
	int mode = OFF;
	double angle_degrees = 0.0; // turned off the straight way: the shape turns while it grows
	double start_scale = 1.0; // where the bullets start: 1 = on the pattern, 0 = all in the middle

	bool active() const { return mode != OFF; }

	// Aims the slots and moves them to where they start. r_shares gets every
	// bullet's share of the speed (the farthest one has 1); it stays empty
	// when the whole pattern sits in the middle (nothing to grow: untouched).
	void apply(const Vector2 &middle, std::vector<Transform2D> &slots, std::vector<real_t> &r_shares) const;
};

} // namespace BlastBullets2D
