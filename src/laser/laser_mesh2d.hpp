#pragma once

#include "core/mesh_buffer2d.hpp"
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
	MeshBuffer2D<Vector2> points;
	MeshBuffer2D<Vector2> uvs; // empty: untextured
	MeshBuffer2D<Color> colors;
	MeshBuffer2D<int32_t> indices;
	// With rows to sort into: where on its line each point belongs, and a strip
	// has a section wherever it goes from one row into the next. clear() keeps
	// the wish.
	const YSortCuts2D *cuts = nullptr;
	MeshBuffer2D<Vector2> grounds;

	void clear() {
		points.clear();
		uvs.clear();
		colors.clear();
		indices.clear();
		grounds.clear();
	}
	// Connects the last ACROSS points, a section through a strip, to the ones
	// before them, the section before it.
	template <int ACROSS>
	void join() {
		size_t section = points.size() - ACROSS;
		size_t sections = cuts == nullptr ? 1 : 1 + cut_last_section(ACROSS);
		for (; sections > 0; --sections, section += ACROSS) {
			int32_t *quad = indices.add((ACROSS - 1) * 6);
			for (int i = 0; i < ACROSS - 1; ++i, quad += 6) {
				const int32_t to = (int32_t)section + i;
				const int32_t from = to - ACROSS;
				quad[0] = from;
				quad[1] = from + 1;
				quad[2] = to;
				quad[3] = from + 1;
				quad[4] = to + 1;
				quad[5] = to;
			}
		}
	}
	// Draws it on a canvas item (nothing while it is empty).
	void draw_on(const RID &item, const RID &texture) const;
	// {points, uvs, colors, indices}, for the debug readouts.
	Dictionary describe() const;

private:
	std::vector<double> shares;

	// Puts a section wherever the last two are in different rows; how many.
	size_t cut_last_section(size_t across);
};

} // namespace BlastBullets2D
