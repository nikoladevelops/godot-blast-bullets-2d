#pragma once

#include "laser/laser_geometry2d.hpp"

#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/typed_array.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;
class BulletVolley2D;

// Physics queries that never lose a target behind the plugin's own bullets
// (laser hits and walls, continuous collision, sound occlusion).
//
// Every bullet is a shape in the physics space, and Godot's space queries
// have two limits a bullet cloud fills up:
//   - a query looks at no more than 2048 shapes its box (a ray: its line)
//     touches, picked BEFORE the collision mask is applied: a target can be
//     cut off by bullets the query could never hit;
//   - max_results counts every match, and a bullet area on the query's mask
//     is one (it carries no instance: never a target).
// The crowd counts the live bullets once per sweep, and only past SAFE_SHAPES
// of them: per volley first (one box each), per coarse cell once a query meets
// too many of those. So a query can be cut into pieces small enough to be
// complete. It hands the bullet areas over as the query's exclude list when
// they used up its results. Below SAFE_SHAPES bullets every call is the plain
// Godot query.
class BulletCrowd2D {
public:
	static constexpr int QUERY_LIMIT = 2048; // GodotSpace2D::INTERSECTION_QUERY_MAX
	// Bullets a query may meet: the rest is for the game's own shapes and for
	// bullets that moved since the physics server last read them.
	static constexpr int SAFE_SHAPES = QUERY_LIMIT / 2;
	// A piece this short is asked as it is: more than QUERY_LIMIT bullets
	// stacked on one spot are Godot's own limit.
	static constexpr real_t MIN_PIECE = 16.0;

	// Counts the bullets in `factory`'s physics space unless this sweep did.
	void refresh(const BulletFactory2D &factory);
	// Counts again at the next query (the bullets moved since).
	void forget() { counted_sweep = UINT64_MAX; }
	// Bullet shapes that entered the space just now (spawned or woken up): the
	// next query counts again once they are many.
	static void note_new_shapes(int amount) { new_shapes += (uint64_t)amount; }

	// The areas of the volleys with awake bullets (a query's exclude list).
	TypedArray<RID> list_awake_areas(const BulletFactory2D &factory) const;

	// Whether a query box / ray surely sees everything it touches.
	bool fits(const Rect2 &box) { return total <= SAFE_SHAPES || count_volleys(box) <= SAFE_SHAPES || count_in_box(box) <= SAFE_SHAPES; }
	bool fits_line(const Vector2 &from, const Vector2 &to) { return total <= SAFE_SHAPES || count_volleys(piece_box(from, to, 0.0)) <= SAFE_SHAPES || count_on_line(from, to) <= SAFE_SHAPES; }

	// The first wall along from -> to, like intersect_ray (which it is, once,
	// unless the line is crowded). Sets the query's from and to.
	Dictionary intersect_ray(PhysicsDirectSpaceState2D *space, const Ref<PhysicsRayQueryParameters2D> &query, const Vector2 &from, const Vector2 &to) {
		int cuts = useful_cuts();
		return ray_in_pieces(space, query, from, to, cuts);
	}

	// intersect_shape whose results are never used up by bullet areas (they
	// go into the query's exclude list, which it keeps).
	TypedArray<Dictionary> intersect_shape(const BulletFactory2D &factory, PhysicsDirectSpaceState2D *space, const Ref<PhysicsShapeQueryParameters2D> &query, int max_results);

	// Runs piece(a, b) over from -> to, a box `half_width` wide on each side:
	// the whole of it at once, or halves of halves while one is too crowded.
	template <typename Piece>
	void for_pieces(const Vector2 &from, const Vector2 &to, real_t half_width, const Piece &piece) {
		int cuts = useful_cuts();
		cut_line(from, to, half_width, cuts, piece);
	}

	// Runs tile(box) over the parts of `box`: all of it at once, or quarters
	// of quarters while one is too crowded.
	template <typename Tile>
	void for_tiles(const Rect2 &box, const Tile &tile) {
		int cuts = useful_cuts();
		cut_box(box, cuts, tile);
	}

private:
	struct Cell {
		int32_t x = 0;
		int32_t y = 0;
		int count = 0; // 0 = a free slot of the table
	};

	static constexpr uint64_t NEW_SHAPES = 512; // that many may go uncounted
	static uint64_t new_shapes; // since the start, of every factory
	uint64_t counted_new_shapes = 0;
	uint64_t counted_sweep = UINT64_MAX;
	int total = 0;
	struct VolleyBox { // where a volley's awake bullets reach
		Vector2 lo;
		Vector2 hi;
		int count = 0;
	};
	std::vector<VolleyBox> volley_boxes;
	const BulletFactory2D *counted_factory = nullptr; // the owner, set by refresh
	bool cells_counted = false; // this sweep (on demand)
	real_t cell_size = 32.0;
	real_t reach = 0.0; // the largest bullet in the cells, plus what it may have moved
	std::vector<Cell> table; // open addressing, at most half full
	// Its occupied slots, side by side (the scans below run over all of them).
	std::vector<float> cell_center_x;
	std::vector<float> cell_center_y;
	std::vector<int> cell_bullets;
	// Counted one by one: bullets that reach farther than MAX_CELL_REACH (a few
	// huge ones never make every piece look crowded, thousands of them do), and
	// all of them in a world so large that the cells would get coarser than
	// MAX_CELL (one full cell would make all of its pieces look crowded).
	static constexpr real_t MAX_CELL_REACH = 128.0;
	static constexpr real_t MAX_CELL = 1024.0;
	static constexpr real_t MOVED = 16.0; // since the physics server read them
	std::vector<float> single_x;
	std::vector<float> single_y;
	std::vector<float> single_reach;
	TypedArray<RID> areas; // every active volley's area (listed on demand)
	bool areas_listed = false;

	void count_singly(const BulletVolley2D &volley);

	// A bullet lies in two halves at most, so few of the pieces of one size
	// meet more than SAFE_SHAPES of them, and pieces come in some 40 sizes. A
	// query that wants more cuts than that meets bullets as large as a map:
	// every piece would meet them all.
	int useful_cuts() const { return 64 + total / 8; }

	template <typename Piece>
	void cut_line(const Vector2 &from, const Vector2 &to, real_t half_width, int &r_cuts, const Piece &piece) {
		if (!fits(piece_box(from, to, half_width)) && segment_length2d(from, to) > MIN_PIECE && r_cuts-- > 0) {
			const Vector2 mid = from + (to - from) * (real_t)0.5;
			if (mid.is_finite() && mid != from && mid != to) {
				cut_line(from, mid, half_width, r_cuts, piece);
				cut_line(mid, to, half_width, r_cuts, piece);
				return;
			}
		}
		piece(from, to);
	}

	template <typename Tile>
	void cut_box(const Rect2 &box, int &r_cuts, const Tile &tile) {
		if (Math::min(box.size.x, box.size.y) > MIN_PIECE && !fits(box) && r_cuts-- > 0) {
			const Vector2 half = box.size * (real_t)0.5;
			for (int k = 0; k < 4; ++k) {
				cut_box(Rect2(box.position + Vector2(k & 1 ? half.x : (real_t)0.0, k & 2 ? half.y : (real_t)0.0), half), r_cuts, tile);
			}
			return;
		}
		tile(box);
	}

	Dictionary ray_in_pieces(PhysicsDirectSpaceState2D *space, const Ref<PhysicsRayQueryParameters2D> &query, const Vector2 &from, const Vector2 &to, int &r_cuts);

	template <typename Visit>
	static void each_volley(const BulletFactory2D &factory, const Visit &visit);
	size_t find_slot(int32_t x, int32_t y) const; // the cell's, or the free one it would take
	void ensure_cells();
	// False when the bullets sit in more cells than the table takes.
	bool count_cells(const BulletFactory2D &factory);
	int count_volleys(const Rect2 &box) const; // the bullets of every volley that reaches into it
	void list_areas(const BulletFactory2D &factory);
	int count_in_box(const Rect2 &box);
	int count_on_line(const Vector2 &from, const Vector2 &to);

	static Rect2 piece_box(const Vector2 &a, const Vector2 &b, real_t half_width);
};

} // namespace BlastBullets2D
