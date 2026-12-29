#pragma once

// Who touches whom among the armed bullets and beams of one sweep
// (BulletFactory2D::run_clash_pass drives it: gather, meet, settle, then the
// answers, which run user code). Plain math on plain data, no engine calls.
//
// A bullet is a circle that flew from `from` to `at` during the tick. Two of
// them that overlap when the tick ends touch then; two that met on the way and
// parted again touched at the moment they met. Paths are cut into pieces of
// about a bullet's size and the pieces hashed into a grid; what two bullets do
// at one moment is looked at in the one pair of pieces they are in just then,
// so every pair is found once.

#include "combat/bullet_status2d.hpp"
#include "factory/clash_pair_set2d.hpp"

#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

class BulletVolley2D;
class LaserVolley2D;

// The VALUES of a BulletClash2D at gather time: a handler may replace or free
// the resource during the pass (an edit applies from the next tick).
struct ClashRules2D {
	uint32_t clash_layer = 0;
	uint32_t clash_mask = 0;
	int response = 0;
	int durability = 1;
	godot::real_t bounce_strength = 1.0;
	bool with_same_volley = false;
	bool with_same_spawner = true;
};

// What the bullets of one volley share.
struct ClashGroup2D {
	BulletVolley2D *volley = nullptr;
	uint64_t volley_id = 0;
	uint64_t owner_id = 0;
	uint32_t life = 0;
	ClashRules2D rules;
	std::vector<godot::Ref<BulletStatus2D>> gives_statuses;

	bool reacts_to(uint32_t layer, uint64_t id, uint64_t owner) const {
		if ((rules.clash_mask & layer) == 0) {
			return false;
		}
		if (volley_id == id) {
			return rules.with_same_volley;
		}
		return rules.with_same_spawner || owner_id == 0 || owner_id != owner;
	}
};

struct ClashBody2D {
	godot::Vector2 from;
	godot::Vector2 at;
	godot::real_t radius = 0.0;
	godot::real_t way = 0.0; // px flown
	int group = 0;
	int bullet = 0;
	int hits_left = 1; // clashes until it is destroyed

	godot::Vector2 place(double t) const { return t >= 1.0 ? at : from + (at - from) * (godot::real_t)t; }
};

struct ClashBeam2D {
	LaserVolley2D *laser = nullptr;
	uint64_t laser_id = 0;
	uint64_t owner_id = 0;
	uint32_t life = 0;
	int beam = -1;
	uint32_t clash_layer = 0;
	godot::real_t half = 0.0; // half its width
	std::vector<godot::Ref<BulletStatus2D>> gives_statuses;
};

struct ClashContact2D {
	int self = -1; // the reacting body
	int other = -1; // the other bullet's body (-1: a beam)
	int beam = -1; // of beams()
	godot::Vector2 normal; // away from what it touched
	godot::real_t push = 0.0; // how far it moves out
	godot::Vector2 point; // where they touch
	godot::Vector2 place; // where the body was then
	double t = 1.0; // when in the tick
	uint64_t pair = 0; // who the two are, across sweeps
	bool fresh = false; // they started touching this pass
	// Met on the way: what the body did after `t` it does only if this
	// contact did not end its flight.
	bool passed = false;
};

// Who is there at all: whom nobody could clash with is never looked at.
class ClashCensus2D {
public:
	void add(uint32_t layer, uint32_t mask) {
		shared_layers |= layers & layer;
		layers |= layer;
		shared_masks |= masks & mask;
		masks |= mask;
	}
	// `rules` was added too: only what somebody else brought counts, or its
	// own volley with with_same_volley.
	bool concerns(uint32_t layer, uint32_t mask, bool with_itself) const {
		const uint32_t their_layers = shared_layers | (layers & ~layer);
		const uint32_t their_masks = shared_masks | (masks & ~mask);
		return (mask & their_layers) != 0 || (layer & their_masks) != 0 || (with_itself && (mask & layer) != 0);
	}

private:
	uint32_t layers = 0;
	uint32_t shared_layers = 0; // on two of them or more
	uint32_t masks = 0;
	uint32_t shared_masks = 0;
};

class ClashSolver2D {
public:
	// `max_contacts`: between bullets, at most (0 = no cap). A pile of n bullets
	// has n * n of them: 23000 on one spot asked for 16 GB.
	void begin(int bounce_response, int destroy_response, int max_contacts = 0);
	int add_group(const ClashGroup2D &group);
	void add_body(const ClashBody2D &body);
	// Bullets against bullets (lays out the grid: before any beam).
	void meet_bodies();
	void begin_beam(const ClashBeam2D &beam);
	// One segment of the beam as it stood when the part of the tick from
	// `since` to `until` ended.
	void meet_segment(const godot::Vector2 &p0, const godot::Vector2 &p1, double since, double until);
	void end_beam();
	// Puts the contacts in order, drops those that never came about because one
	// of the two had bounced off or was used up before, and picks each body's
	// bounce. Remembers who touches for the next sweep.
	void settle();
	void forget_pairs() { known.clear(); }
	// Drops status Refs held by groups/beams so nothing outlives the sweep.
	void drop_statuses() {
		for (ClashGroup2D &g : groups) {
			g.gives_statuses.clear();
		}
		for (ClashBeam2D &b : beams) {
			b.gives_statuses.clear();
		}
	}

	const std::vector<ClashGroup2D> &get_groups() const { return groups; }
	const std::vector<ClashBody2D> &get_bodies() const { return bodies; }
	const std::vector<ClashBeam2D> &get_beams() const { return beams; }
	const ClashGroup2D &group_of(int body) const { return groups[(size_t)bodies[(size_t)body].group]; }
	// Fresh ones only (the signals and Destroy), in the order they came about.
	const std::vector<ClashContact2D> &get_contacts() const { return contacts; }
	const std::vector<ClashContact2D> &get_bounces() const { return bounces; }
	// Used up on the way: the bodies and where.
	const std::vector<ClashContact2D> &get_ends() const { return ends; }
	bool has_passed() const { return any_passed; }
	godot::real_t get_smallest_radius() const { return min_radius; }
	uint64_t get_pairs_tested() const { return pairs_tested; }
	int get_contacts_found() const { return found; }
	bool is_full() const { return full; } // max_contacts reached: the search stopped there

private:
	struct Piece {
		int body = 0;
		int part = 0;
	};
	struct Cell {
		int64_t x = 0;
		int64_t y = 0;
		int begin = 0;
		int count = 0;
	};
	struct Reactions {
		bool a = false;
		bool b = false;
	};

	void lay_out();
	int64_t cell_coord(double v) const;
	int find_cell(int64_t x, int64_t y) const; // -1: empty
	int cell_at(int64_t x, int64_t y); // made when there is none
	void grow_table();
	int parts_of(const ClashBody2D &body) const;
	Reactions reactions(int group_a, int group_b) const;
	size_t group_end(size_t from, size_t end) const;
	void meet_groups(size_t a, size_t a_end, size_t b, size_t b_end);
	void meet(const Piece &a, const Piece &b, Reactions who);
	void meet_close(const Piece &a, const Piece &b, Reactions who, bool overlap_now);
	void meet_beam(int body, const godot::Vector2 &p0, const godot::Vector2 &p1, double since, double until);
	uint64_t pair_key(const ClashBody2D &a, const ClashBody2D &b) const;
	void add(const ClashContact2D &contact);

	std::vector<ClashGroup2D> groups;
	std::vector<ClashBody2D> bodies;
	std::vector<ClashBeam2D> beams;
	std::vector<ClashContact2D> contacts;
	std::vector<ClashContact2D> bounces;
	std::vector<ClashContact2D> ends;
	std::vector<ClashContact2D> deepest; // per body: its deepest contact at the end of the tick
	std::vector<double> over; // per body: when its flight ended (scratch of settle)
	ClashPairSet2D known; // who touched in the last sweep
	ClashPairSet2D touching;
	godot::real_t max_radius = 0.0;
	godot::real_t min_radius = 0.0;
	bool any_passed = false;
	int bounce_id = 0;
	int destroy_id = 0;
	uint64_t pairs_tested = 0;
	int found = 0;
	int limit = 0; // contacts between bullets, 0: no cap
	bool full = false;

	// The grid: cells through an open-addressed table, their pieces in one array.
	double inv_cell = 1.0;
	double piece_length = 1.0;
	double piece_reach = 0.0; // a piece's middle to its ends, at most
	std::vector<Piece> pieces;
	std::vector<int> piece_cells;
	std::vector<Piece> members; // the pieces by cell
	std::vector<Cell> cells;
	std::vector<int> table; // index into cells + 1, 0: free
	std::vector<int> distant; // bodies that flew too far to be cut up

	// The beam being met.
	std::vector<uint8_t> group_reacts;
	std::vector<ClashContact2D> beam_best; // per body: its first contact with the beam
	std::vector<int> beam_touched;
	std::vector<uint32_t> looked_at; // per body: the last segment it was tested on
	uint32_t segment = 0;
};

} // namespace BlastBullets2D
