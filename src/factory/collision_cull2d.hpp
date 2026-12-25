#pragma once

#include "factory/shape_footprint2d.hpp"

#include <godot_cpp/classes/physics_direct_space_state2d.hpp>
#include <godot_cpp/classes/physics_shape_query_parameters2d.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;
class BulletVolley2D;

// Keeps bullets that cannot hit anything out of Godot's physics broadphase
// (BulletFactory2D.collision_culling).
//
// The physics server re-sorts every enabled shape every step; with thousands
// of bullets that costs far more than moving them. Before a sweep moves any
// bullet, one map per collision mask marks the cells with something on that
// mask within `margin` px. A bullet that lands in a clear cell needs no shape
// this step: it is ASLEEP (its shape disabled), and wakes in the tick that
// places it in a marked cell.
//
// The maps are painted: a few queries over the whole area list every shape on
// any of the masks, and each one marks the cells it is near. Where a query
// could miss something (Godot looks at 2048 shapes per query) or lists too
// much, the maps are asked instead, box by box, coarse boxes first.
//
// Exact, not a guess: the queries see where every target stands right now, so
// a clear cell means nothing on the mask is within `margin` of the bullet.
// The coming step finds no overlap either, unless a target moves farther than
// collision_culling_margin in one step (a teleport, a body that just
// appeared): that one is hit one physics tick later, if it still touches the
// bullet then. Whatever the map does not cover counts as marked.
class CollisionCull2D {
public:
	static constexpr float CELL = 128.0f; // px, doubled while the bullets span more than MAX_SIDE cells
	static constexpr int MAX_SIDE = 256;
	static constexpr int MAX_GROUPS = 8; // more masks than this share one map
	// Painting gives up past these, and rests before it tries again.
	static constexpr int MAX_FOUND = 512; // shapes on the masks, per query
	static constexpr int MAX_CONTACTS = 1024; // with shapes on any layer, per query
	static constexpr int MAX_POINTS = 8192; // corners of what was found, per sweep
	static constexpr int MAX_PIECES = 8; // of an area crowded by awake bullets
	static constexpr int MAX_QUERIES = 512; // asking, per map and sweep: past it the rest counts as marked
	// Godot looks at 2048 shapes per query, picked before the mask. A box up
	// to TRUSTED_SIDE px wide only holds that many when they sit 7 px apart; a
	// larger one that found nothing also counts what it saw on every layer,
	// and is asked again in quarters when that is more than a few.
	static constexpr float TRUSTED_SIDE = 320.0f;
	static constexpr int MAX_OTHERS = 32;
	static constexpr int NEWBORN_PER_QUERY = 20; // new bullets that are worth one query of their own map
	static constexpr float MIN_PIECE = 40.0f; // px: a crowded box is not cut smaller

	// What a volley's tick reads: one byte per cell.
	struct View {
		const uint8_t *marked = nullptr;
		float min_x = 0.0f;
		float min_y = 0.0f;
		float inv_cell = 0.0f;
		float width = 0.0f; // in cells
		float height = 0.0f;
		int stride = 0;
		float max_reach = 0.0f; // a bullet reaching farther stays awake

		bool is_set() const { return marked != nullptr; }
		// True when nothing on the mask can touch a bullet placed here.
		_ALWAYS_INLINE_ bool clear_at(float x, float y) const {
			const float cx = (x - min_x) * inv_cell;
			const float cy = (y - min_y) * inv_cell;
			// NaN fails every comparison: not covered, awake.
			if (!(cx >= 0.0f && cy >= 0.0f && cx < width && cy < height)) {
				return false;
			}
			return marked[(int)cy * stride + (int)cx] == 0;
		}
	};

	// Where the bullets of one volley ended this tick (the next map's area).
	struct Bounds {
		float min_x = 3.4e38f;
		float min_y = 3.4e38f;
		float max_x = -3.4e38f;
		float max_y = -3.4e38f;
		_ALWAYS_INLINE_ void add(float x, float y) {
			min_x = x < min_x ? x : min_x;
			min_y = y < min_y ? y : min_y;
			max_x = x > max_x ? x : max_x;
			max_y = y > max_y ? y : max_y;
		}
		bool empty() const { return !(min_x <= max_x && min_y <= max_y); }
		bool inside(const View &v) const {
			return v.is_set() && !empty() && (min_x - v.min_x) * v.inv_cell >= 0.0f && (min_y - v.min_y) * v.inv_cell >= 0.0f && (max_x - v.min_x) * v.inv_cell < v.width && (max_y - v.min_y) * v.inv_cell < v.height;
		}
		void merge(const Bounds &o) {
			if (!o.empty()) {
				add(o.min_x, o.min_y);
				add(o.max_x, o.max_y);
			}
		}
	};

	~CollisionCull2D();

	// Measures the maps of this sweep (no user code). Off, or below the bullet
	// count that pays for it: wakes whatever still sleeps.
	void begin_sweep(BulletFactory2D &factory);
	// The map for a volley's mask; an unset one = everything stays awake.
	View view_for(const BulletVolley2D &volley) const;
	// Bullets that appear now. Thousands of shapes that join on one spot stall
	// Godot's broadphase, or crash it, so they never join just to be put to
	// sleep a moment later: whether a sweep still judges them before the next
	// physics step (they sleep until then) ...
	bool judges_before_step(const BulletFactory2D &factory, const BulletVolley2D &volley, float reach) const;
	// ... and, spawned in a physics frame after its sweep, the map that judges
	// them now: the sweep's, or one measured for them alone when they are many.
	View view_for_newborn(BulletFactory2D &factory, const BulletVolley2D &volley, const Bounds &bounds, float reach);
	// After a volley's tick: where its bullets are, how far they reach, how
	// many sleep and how many fell asleep or woke.
	void note_volley(uint32_t mask, const Bounds &bounds, float reach, int asleep, int switches);
	// Where new bullets are: the next map covers them.
	void note_newborn(uint32_t mask, const Bounds &bounds, float reach);
	// Every sleeping shape of the factory back into the space (a pause, the
	// switch turned off, the factory stopped processing).
	void wake_all(BulletFactory2D &factory);
	// Stops using the maps (a pause, the switch turned off, out of the tree).
	// Their memory stays until the next sweep: a volley may be reading one (a
	// script's transform notification can end up here from inside its move).
	void forget() {
		for (Group &g : groups) {
			g.measured = false;
			g.bounds = Bounds();
		}
		running = false;
		balance = 0;
	}
	// Tests: runs also where it costs more than it saves ...
	bool always = false;
	// ... and asks Godot again about every cell it calls clear.
	bool verify = false;
	bool is_running() const { return running; }
	// Whether a sleeping shape may be somewhere.
	bool may_sleep() const { return running || asleep_noted > 0; }

	Dictionary get_stats(const BulletFactory2D &factory) const;

private:
	struct Group {
		uint32_t mask = 0;
		uint32_t map_mask = 0; // the mask the map was measured for
		Bounds bounds; // measured by the last sweep's ticks
		float reach = 0.0f;
		bool measured = false;
		uint64_t frame = 0; // the physics frame the map was measured in
		std::vector<uint8_t> marked;
		View view;
	};
	struct Node {
		int x = 0;
		int y = 0;
	};

	std::vector<Group> groups;
	Group newborn; // measured for one spawn (view_for_newborn)
	RID space;
	RID box_shape;
	Vector2 box_half; // what box_shape holds
	Ref<PhysicsShapeQueryParameters2D> query; // on the map's mask
	Ref<PhysicsShapeQueryParameters2D> any_query; // on every layer
	Ref<PhysicsShapeQueryParameters2D> find_queries[2]; // bodies, areas (on every map's mask)
	Ref<PhysicsShapeQueryParameters2D> count_query; // on every layer
	const Variant rid_key = "rid"; // of a query's results
	const Variant shape_key = "shape";
	ShapeFootprint2D footprint;
	std::vector<Rect2> pieces;
	int paint_rest = 0; // sweeps until painting is tried again ...
	int next_paint_rest = PAINT_REST_SWEEPS; // ... longer each time it fails
	static constexpr int PAINT_REST_SWEEPS = 120;
	static constexpr int MAX_PAINT_REST_SWEEPS = 7680;
	std::vector<Node> open_nodes;
	std::vector<Node> next_nodes;
	bool running = false;
	uint64_t last_usec = 0;
	int last_queries = 0;
	int last_found = 0; // shapes painted
	bool last_painted = false;
	// Whether it pays, in broadphase updates of one bullet (about 45 ns): a
	// sleeping bullet saves one per step. Counted, never timed: the same game
	// culls the same way on every machine.
	static constexpr int QUERY_COST = 50;
	static constexpr int SWITCH_COST = 6;
	static constexpr int CONTACT_COST = 3;
	static constexpr int FOUND_COST = 20;
	static constexpr int POINTS_PER_COST = 4;
	int64_t work = 0; // of this sweep's maps
	static constexpr int BALANCE_SWEEPS = 16; // judged over this many sweeps
	static constexpr int REST_SWEEPS = 240; // then left alone for this many
	int64_t balance = 0;
	int balance_sweeps = 0;
	int rest_sweeps = 0;
	int asleep_noted = 0;
	int switches_noted = 0;
	int last_switches = 0;
	bool pays();
	static int live_bullets(const BulletFactory2D &factory);
	// Whether the next sweep would cull a volley that appears now.
	bool may_run_for(const BulletFactory2D &factory, const BulletVolley2D &volley, float reach) const;

	Group *group_for(uint32_t mask);
	void measure(BulletFactory2D &factory, Group *maps, int count, int budget);
	// How near something has to be to mark a cell.
	static double paint_pad(const BulletFactory2D &factory, const Group &group);
	bool lay_out(Group &group); // the empty map; false when it cannot have one
	// False when it cannot vouch for what it found: the maps have to ask.
	bool paint(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, Group *maps, int count);
	bool paint_piece(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, Group *maps, int count, const Rect2 &piece, int &points_left);
	void ask(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, Group &group, int budget);
	void check(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const Group &group);
	void set_box(const Vector2 &half);
	// Whether anything on the query's mask may be in the box. Cut into pieces
	// while bullets crowd it (a crowd kept awake by its own size would never
	// fall asleep again).
	bool something_in(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const Vector2 &center, const Vector2 &half, bool in_pieces, int budget);
	int queries = 0; // of the map being measured
};

} // namespace BlastBullets2D
