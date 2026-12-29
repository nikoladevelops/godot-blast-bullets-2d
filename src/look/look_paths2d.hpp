#pragma once

#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {

using namespace godot;

// Where the bullets of a look really flew, for its shader: a tail bends along
// it, smoke and sparks stay where they were left, whatever the bullet did since
// (homing, orbits, bounces, curves, jumps).
//
// Every bullet has a row: its place at even moments of its own clock, the
// newest SAMPLES of them as a ring. One layer of the texture holds one moment of
// all rows, so a tick hands Godot a layer or two, not every bullet's whole past.
// What a gone bullet left in the air (its afterglow) takes the row over: nobody
// writes it any more, so it costs nothing.
//
// A path is named by a code the shader reads out of INSTANCE_CUSTOM.xy: the row,
// the layer its ring begins at, whether an older path (before a jump) is still
// in it. 0: no path. Runs no user code.
class LookPaths2D {
public:
	static constexpr int SAMPLES = 32;

	LookPaths2D() = default;
	~LookPaths2D();
	LookPaths2D(const LookPaths2D &) = delete;
	LookPaths2D &operator=(const LookPaths2D &) = delete;

	// How long something stays in the air, 0: nothing does. Another one voids
	// every path (`epoch`).
	void set_window(double window_sec);
	bool is_used() const { return rate > 0; }
	int get_rate() const { return rate; } // samples per second
	uint32_t get_epoch() const { return epoch; }

	uint32_t begin(const Vector2 &place, float clock_sec);
	// Nothing led to its new place: what it left stays behind.
	uint32_t jump(uint32_t code, const Vector2 &place, float clock_sec);
	void end(uint32_t code, uint32_t of_epoch);
	// One tick: `share` of the world's step was the bullet's own.
	void follow(uint32_t code, const Vector2 &from, const Vector2 &to, float clock_before, float delta, float share) {
		const float a = clock_before * (float)rate;
		const float b = (clock_before + delta) * (float)rate;
		const int last = (int)std::floor(b);
		int k = (int)std::floor(a) + 1;
		if (k <= last) {
			k = k < last - SAMPLES + 1 ? last - SAMPLES + 1 : k;
			for (; k <= last; ++k) {
				const float part = ((float)k - a) / (b - a);
				write(code, k, Vector2(from.x + (to.x - from.x) * part, from.y + (to.y - from.y) * part));
			}
		}
		if (std::abs(starts[row_of(code)].share - share) > 0.0005f) {
			set_share(code, share);
		}
	}
	// The clock started over: the path began that much earlier.
	void turn_clock_back(uint32_t code, float by_sec);

	bool has_news() const { return news != 0 || is_new_size; }
	std::vector<RID> samplers; // the materials that read it
	void show_to_samplers() const;
	// Hands Godot what changed.
	void upload();

	int count() const { return taken; }
	// The shader's own answer (bb_path in look/look_shader2d.cpp), for tests.
	Vector2 place_at(uint32_t code, const Vector2 &head, float clock_sec, float moment) const;

	static void write_code(float *out, uint32_t code);

private:
	static constexpr int WIDTH = 256;
	static constexpr int LAYERS = SAMPLES + 1; // the last: when each path began, its share of the world's time
	static constexpr uint32_t ROW_MASK = (1u << 22) - 1;
	static constexpr uint32_t HAS_OLDER = 1u << 27;

	struct Start {
		float clock_sec = 0.0f;
		float share = 1.0f;
	};
	int rate = 0;
	uint32_t epoch = 0;
	std::vector<PackedByteArray> layers; // LAYERS of them, WIDTH x height texels of two floats
	std::vector<float *> texels; // into `layers`, null until written to
	std::vector<Start> starts; // per row
	std::vector<uint32_t> free_rows;
	int height = 0;
	int taken = 0;
	int newest_layer = 0;
	uint64_t news = 0; // a bit per layer
	bool is_new_size = false;
	RID texture;

	static size_t row_of(uint32_t code) { return (size_t)(code & ROW_MASK); }
	float *layer(int index) {
		news |= 1ull << index;
		if (texels[(size_t)index] == nullptr) {
			texels[(size_t)index] = reinterpret_cast<float *>(layers[(size_t)index].ptrw());
		}
		return texels[(size_t)index];
	}
	void write(uint32_t code, int sample, const Vector2 &place) {
		newest_layer = (int)((uint32_t)(sample + (int)(code >> 22 & 31u)) & 31u);
		float *at = layer(newest_layer) + row_of(code) * 2;
		at[0] = (float)place.x;
		at[1] = (float)place.y;
	}
	void set_share(uint32_t code, float share);
	void write_start(uint32_t code);
	void grow();
	void clear();
};

} // namespace BlastBullets2D
