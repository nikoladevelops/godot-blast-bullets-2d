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
// appeared). Those are found right after the step, where it tested them
// (look_after_step), and the hits Godot missed are reported when Godot reports
// its own (deliver_late). Whatever the map does not cover counts as marked.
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
		// The cell of a place, -1 outside the map.
		_ALWAYS_INLINE_ int cell_at(float x, float y) const {
			const float cx = (x - min_x) * inv_cell;
			const float cy = (y - min_y) * inv_cell;
			// NaN fails every comparison: not covered.
			return cx >= 0.0f && cy >= 0.0f && cx < width && cy < height ? (int)cy * stride + (int)cx : -1;
		}
		// True when nothing on the mask can touch a bullet placed here.
		_ALWAYS_INLINE_ bool clear_at(float x, float y) const {
			const int cell = cell_at(x, y);
			return cell >= 0 && marked[cell] == 0;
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

	// A frame starts (process or physics): when it is the first one after a
	// physics step, every target still stands where the step tested it.
	// Measures the maps of the next sweep, and looks for the overlaps the step
	// would have found had no bullet been asleep. No user code.
	void look_after_step(BulletFactory2D &factory);
	// A physics frame starts, before any sweep. While the tree is paused Godot
	// steps no physics and holds back what the last step found: until then
	// nothing sleeps or wakes (is_holding), see begin_sweep. Bullets no sweep
	// moved before a step wake (the factory's processing was switched off: what
	// walks into them must find them).
	void note_physics_frame(BulletFactory2D &factory);
	// Right after it, Godot reported its overlaps: reports what look_after_step
	// found, or keeps it as long as Godot holds its own back. Runs user code (a
	// hit target's getters): the factory may be gone after it.
	void deliver_late(BulletFactory2D &factory);
	// The maps of this sweep (no user code): the ones of look_after_step,
	// measured again when new bullets appeared outside them. Off, or below the
	// bullet count that pays for it: wakes whatever still sleeps.
	// Holding, there are no maps and every bullet stays as it is: a shape that
	// joins or leaves the space makes Godot look at all its pairs again and
	// drop the held hit of any two that have parted. Should a step come after
	// all (the tree unpaused later in this frame), look_after_step finds what
	// the sleeping ones touched, wherever they are.
	void begin_sweep(BulletFactory2D &factory);
	bool is_holding() const { return holding; }
	// A sleeping bullet was put at `at` (or got another mask): the next map
	// covers it. False: none will, wake it.
	bool note_placed(const BulletVolley2D &volley, const Vector2 &at, double reach);
	// What look_after_step took since the last call (part of the tick).
	uint64_t take_look_usec() {
		const uint64_t usec = look_usec;
		look_usec = 0;
		return usec;
	}
	// An overlap deliver_late already reported, which Godot finds one step
	// later once the bullet is awake: true once per overlap.
	bool is_known(const BulletVolley2D &volley, int bullet, const RID &target, int target_shape) {
		return !known.empty() && forget_known(volley, bullet, target, target_shape);
	}
	// deliver_late reported that overlap, and the two still touch.
	bool has_reported(const BulletVolley2D &volley, int bullet, uint64_t target_id) const;
	// Godot reports that a contact ended. When it did because the bullet fell
	// asleep, and the look found the two touching all the same (continuous
	// collision stopped the bullet there again, the target jumped after it), it
	// never ended for a bullet that stays awake: deliver_late reports no second
	// hit.
	void note_parted(const BulletVolley2D &volley, int bullet, const RID &target, int target_shape) {
		if (!late.empty() || (step_unseen && asleep_noted > 0)) {
			parted.push_back({ &volley, bullet, target, target_shape });
		}
	}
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
	void forget();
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
		uint64_t frame = 0; // the physics frame the map is for
		std::vector<uint8_t> marked;
		// The cells a target may touch a bullet in (no margin): filled by
		// look_after_step only.
		std::vector<uint8_t> near;
		bool any_near = false; // some cell of `near` is set
		View view;
	};
	// A target shape and the bullet it touches.
	struct Overlap {
		uint64_t volley_id = 0;
		BulletVolley2D *volley = nullptr;
		int life = 0;
		uint64_t epoch = 0;
		int bullet = 0;
		RID target;
		uint64_t target_id = 0;
		int target_shape = 0;
		bool is_area = false;
		bool is_same(const Overlap &o) const {
			return volley_id == o.volley_id && life == o.life && epoch == o.epoch && bullet == o.bullet && target == o.target && target_shape == o.target_shape;
		}
	};
	// A shape of a body the last step moved. The step tests a body where it
	// finds it and moves it afterwards: `motion` leads back there.
	struct MovedShape {
		RID body;
		uint64_t body_id = 0;
		int shape = 0;
		Vector2 motion;
		ShapeFootprint2D::Box box;
	};
	struct Node {
		int x = 0;
		int y = 0;
	};

	std::vector<Group> groups;
	Group newborn; // measured for one spawn (view_for_newborn)
	std::vector<Overlap> late; // found by look_after_step, not delivered yet
	std::vector<Overlap> known; // delivered, not reported by Godot yet
	struct Contact {
		const BulletVolley2D *volley = nullptr; // compared, never read
		int bullet = 0;
		RID target;
		int target_shape = 0;
	};
	std::vector<Contact> parted; // Godot reported their end in this frame
	std::vector<MovedShape> moved; // found by the last look
	bool looking = false; // look_after_step measures: `near` and `moved` too
	bool step_unseen = false; // a physics step ran (or runs) since the last look
	uint64_t step_frame = 0; // the physics frame of that step
	bool unswept_step = false; // a step ran without a sweep before it
	bool reports_held = false; // Godot reported nothing at the start of this frame
	bool holding = false; // this sweep leaves every bullet as it is
	// Whether physics rests in a paused tree: not when the game keeps it on
	// (PhysicsServer2D.set_active). Godot does not tell, so a body without a
	// shape turns a little in every step. It only exists while paused.
	RID turning_body;
	RID turning_space;
	double turned_to = 0.0;
	bool stepped_paused = false; // it turned in the last frame
	bool step_ran(BulletFactory2D &factory); // since the last look
	void drop_turning_body();
	double turning_body_angle() const;
	bool measured_ahead = false; // by look_after_step, for the coming sweep
	int last_late = 0; // overlaps the last look found
	uint64_t look_usec = 0;
	double step_sec = 0.0; // of the last step
	RID space;
	RID box_shape;
	Vector2 box_half; // what box_shape holds
	Ref<PhysicsShapeQueryParameters2D> query; // on the map's mask
	Ref<PhysicsShapeQueryParameters2D> any_query; // on every layer
	Ref<PhysicsShapeQueryParameters2D> find_queries[2]; // bodies, areas (on every map's mask)
	Ref<PhysicsShapeQueryParameters2D> count_query; // on every layer
	Ref<PhysicsShapeQueryParameters2D> touch_query; // one bullet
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
	void measure_groups(BulletFactory2D &factory);
	bool covers_every_bullet() const; // the maps measured ahead
	void measure(BulletFactory2D &factory, Group *maps, int count, int budget);
	// The bullets asleep in cells a target may touch them in.
	void list_late(const BulletVolley2D &volley, std::vector<int> &r_bullets) const;
	// Every target shape a bullet touched in the last step, as Godot would
	// report it.
	void list_touching(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, BulletVolley2D &volley, int bullet, std::vector<Overlap> &r_found);
	// What touches a bullet's hitbox moved by `shift`.
	TypedArray<Dictionary> query_bullet(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const BulletVolley2D &volley, int bullet, const Vector2 &shift);
	bool touched(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state, const BulletVolley2D &volley, int bullet, const RID &target, int target_shape, const Vector2 &motion);
	// What the last step moved a body by, after it tested it.
	Vector2 step_motion(const RID &body, uint64_t body_id) const;
	void drop_parted(BulletFactory2D &factory, PhysicsDirectSpaceState2D *state);
	static bool is_same_life(const Overlap &o);
	bool forget_known(const BulletVolley2D &volley, int bullet, const RID &target, int target_shape);
	// How near something has to be to mark a cell.
	static double paint_pad(const Group &group, double margin);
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
