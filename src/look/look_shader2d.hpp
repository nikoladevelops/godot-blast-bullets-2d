#pragma once

#include <godot_cpp/variant/string.hpp>

#include <cstdint>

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

	uint32_t pictures = 0;
	int kinds = 0;
	int mode = FLIGHT;
	int layers = 0;
	int own_textures = 0;
	int gradient_mode = 0; // BulletLook2D.GradientMode, 0 while baked into the rows
	bool hue = false;

	uint64_t key() const {
		return (uint64_t)pictures | (uint64_t)kinds << 24 | (uint64_t)mode << 28 | (uint64_t)layers << 30 |
				(uint64_t)own_textures << 40 | (uint64_t)gradient_mode << 44 | (uint64_t)hue << 48;
	}
};

godot::String look_shader_code2d(const LookFeatures2D &features);

} // namespace BlastBullets2D
