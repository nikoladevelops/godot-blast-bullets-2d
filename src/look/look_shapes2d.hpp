#pragma once

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

// The small pictures every look shares, painted by code: one atlas of square
// tiles, two numbers per pixel (how bright it is, how much of it is there).
// The tiles are the ATLAS rows of look/look_pictures2d.inc.
struct LookShapes2D {
	static constexpr int TILE = 64; // px
	static constexpr int COLUMNS = 8;
	static constexpr int ROWS = 4;

	// TILE * COLUMNS x TILE * ROWS pixels, two bytes each.
	static std::vector<uint8_t> paint();
};

// Smooth noise in 0..1 that repeats after `size` pixels.
std::vector<float> look_cloud2d(int size, int cells, int octaves, uint64_t seed);

} // namespace BlastBullets2D
