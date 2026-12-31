#pragma once

#include "core/fx_shard2d.hpp"
#include "look/look_instance2d.hpp"
#include "look/look_paint2d.hpp"
#include "look/look_paths2d.hpp"

#include <godot_cpp/variant/packed_float32_array.hpp>

#include <memory>
#include <vector>

namespace BlastBullets2D {

class YSortStage2D;

// Everything one paint has in the air: blocks of instances, each its own
// canvas item. A ghost is written once, the shader plays it and hides it when
// it is over, so a running one costs the CPU nothing. A block that is full
// passes on to the next; one whose ghosts are all over is taken again. Runs no
// user code.
class LookGhosts2D {
public:
	LookPaint2D paint;
	LookPaths2D *paths = nullptr; // where the bullets flew that leave these ghosts

	bool add(CanvasItem *parent, const LookGhost2D &ghost, double now_sec);
	// Hands what is new to Godot and puts blocks away that are over. `world`
	// is where the parent stands: ghosts stay where they were left.
	void update(const Transform2D &world, double now_sec);
	void set_now(double now_sec);
	void follow_color_space(bool linear); // of what is in the air (core/instance_color2d.hpp)
	// Every ghost still to be seen, for a factory that sorts by height.
	void draw_y_sorted(YSortStage2D &stage, const TextureSettings2D &settings, double now_sec) const;
	bool is_empty() const { return used_blocks == 0; }
	int count() const; // slots taken by ghosts that may still be seen
	int block_count() const { return (int)blocks.size(); }
	int count_paths() const; // held for them
	Array describe() const;
	void clear();
	void turn_clock_back(double by_sec);

private:
	struct Block {
		FXShard2D item;
		PackedFloat32Array floats;
		std::vector<float> offsets; // each ghost's y_sort_offset
		std::vector<double> over; // when each is
		std::vector<uint32_t> path_codes;
		uint32_t path_epoch = 0;
		Transform2D world;
		int size = 0;
		int used = 0;
		bool is_new = false; // holds ghosts Godot has not seen
		double over_at = 0.0;
	};
	std::vector<std::unique_ptr<Block>> blocks;
	int used_blocks = 0;

	void let_go_of_paths(Block &block);
	Block *block_for(CanvasItem *parent, const LookGhost2D &ghost);
};

} // namespace BlastBullets2D
