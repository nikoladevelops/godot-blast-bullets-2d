#pragma once

#include "ysort/y_sort_cuts2d.hpp"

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
	// With rows to sort into: where on its line each point belongs, and a strip
	// has a section wherever it goes from one row into the next. clear() keeps
	// the wish.
	const YSortCuts2D *cuts = nullptr;
	std::vector<Vector2> grounds;

	void clear() {
		points.clear();
		uvs.clear();
		colors.clear();
		indices.clear();
		grounds.clear();
	}
	// Connects the last `across` points, a section through a strip, to the ones
	// before them, the section before it.
	void join(int across);
	// Draws it on a canvas item (nothing while it is empty).
	void draw_on(const RID &item, const RID &texture) const;
	// {points, uvs, colors, indices}, for the debug readouts.
	Dictionary describe() const;

private:
	std::vector<double> shares;
};

} // namespace BlastBullets2D
