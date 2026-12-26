#pragma once

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// What a laser draws in one call: built on the CPU, handed over whole.
struct LaserMesh2D {
	std::vector<Vector2> points;
	std::vector<Vector2> uvs; // empty: untextured
	std::vector<Color> colors;
	std::vector<int32_t> indices;

	void clear() {
		points.clear();
		uvs.clear();
		colors.clear();
		indices.clear();
	}
	// Draws it on a canvas item (nothing while it is empty).
	void draw_on(const RID &item, const RID &texture) const;
	// {points, uvs, colors, indices}, for the debug readouts.
	Dictionary describe() const;
};

} // namespace BlastBullets2D
