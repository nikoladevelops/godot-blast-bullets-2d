#pragma once

#include "look/look_own_code2d.hpp"

#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <utility>

namespace BlastBullets2D {

// What one shader has to be able to do. Each set of features is compiled once
// (LookLibrary2D keeps it), so a look never pays for a picture it does not
// show: `pictures` has one bit per LookLayer2D.Picture, `kinds` one per
// LookLayerPlan2D::Kind.
struct LookFeatures2D {
	enum Mode : int {
		FLIGHT = 0, // on bullets
		AFTERGLOW = 1, // what a gone bullet leaves in the air
		BURST = 2, // LookBurst2D
	};
	static constexpr int MAX_OWN_TEXTURES = 6;

	uint64_t pictures = 0;
	int kinds = 0;
	int mode = FLIGHT;
	int layers = 0;
	int own_textures = 0;
	int gradient_mode = 0; // BulletLook2D.GradientMode, 0 while baked into the rows
	bool hue = false;
	bool leaves_behind = false; // a tail, or particles that stay in the world: it knows its path

	// What of this reaches the code: looks that differ in nothing else share one
	// shader, and Godot translates it once. Pictures of the atlas have no code of
	// their own (one of them stands for all), and the layers only size an array.
	LookFeatures2D in_code() const;

	std::pair<uint64_t, uint64_t> key() const {
		return { pictures, (uint64_t)kinds | (uint64_t)mode << 8 | (uint64_t)layers << 16 | (uint64_t)own_textures << 32 | (uint64_t)gradient_mode << 40 | (uint64_t)hue << 48 | (uint64_t)leaves_behind << 49 };
	}
};

// The number the shader knows a picture by: its id, 100 + the tile of the
// atlas, 200 + the place in LookOwnCode2D::pictures (which this one, knowing
// no look, cannot tell).
int look_picture_number2d(int picture);

godot::String look_shader_code2d(const LookFeatures2D &features, const LookOwnCode2D &own);

} // namespace BlastBullets2D
