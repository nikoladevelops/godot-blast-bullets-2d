#pragma once

#include "formation/formation_layout2d.hpp"

#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletVolley2D;
class BulletFactory2D;

// Six steps of 1/60 s add up to 0.0999...: a timer that short of its time is
// due, not one step late.
constexpr double FORMATION_TIMER_SLACK = 1e-5;

// What a bullet is doing for its formation. The ids are
// BulletFormation2D.BulletPhase's.
enum FormationPhaseId2D : uint8_t {
	FORMATION_PHASE_NONE = 0, // no member
	FORMATION_PHASE_FLYING_IN = 1, // on its way to its slot
	FORMATION_PHASE_SEATED = 2, // in its slot
	FORMATION_PHASE_LAUNCHED = 3, // flying on its own
	FORMATION_PHASE_RETURNING = 4, // on its way back to a slot
};

// One bullet's membership, kept in its volley (BulletVolley2D::formation_seats).
// THE truth about who holds which slot: the slot table below is rebuilt from
// the seats of the live bullets, so a bullet that dies, freezes or changes its
// life needs no hook to free its slot.
struct FormationSeat2D {
	int32_t slot = -1; // -1: launched without a reserved slot, or waiting for one
	uint8_t phase = FORMATION_PHASE_NONE;
	int32_t returns = 0; // times it came back this life
	float time = 0.0f; // seconds in this phase
	float traveled = 0.0f; // px since the launch
	bool held() const { return phase == FORMATION_PHASE_FLYING_IN || phase == FORMATION_PHASE_SEATED || phase == FORMATION_PHASE_RETURNING; }
};

// Something a signal reports, recorded without user code and emitted by the
// factory after its bullets moved.
struct FormationEvent2D {
	uint64_t volley_id = 0;
	uint64_t epoch = 0; // the bullet's collision epoch: it changes when the bullet ends
	int life = 0;
	int bullet = -1;
	int slot = -1;
	bool launched = false; // else seated
	bool returned = false;
};

// Where a launch flies: the formation's own setting, a point or a node.
struct FormationAim2D {
	enum Kind : uint8_t {
		SETTING,
		POINT,
		NODE,
	};
	Kind kind = SETTING;
	Vector2 point;
	uint64_t node_id = 0;
};

// The plain half of a BulletFormation2D, shared (std::shared_ptr) by the node
// and every volley with a member: the bullets read it in the tick, where no
// user code runs, and it outlives the node (`alive` false: its members fly on).
// Volley pointers in it are only valid inside one operation that began with
// sync() (nothing that runs user code happens in between).
class FormationState2D {
public:
	struct Member {
		BulletVolley2D *volley = nullptr; // only inside a synced operation
		FormationSeat2D *seat = nullptr;
		uint64_t volley_id = 0; // 0 = nobody
		int bullet = -1;
		bool taken() const { return volley_id != 0; }
	};
	struct Pose {
		Vector2 center;
		double angle = 0.0;
	};
	// Everything a slot's place depends on, at one moment.
	struct Frame {
		Vector2 center;
		double node_angle = 0.0;
		double phase = 0.0; // the orbit's turn so far
		double pulse_clock = 0.0;
		double trail = 0.0; // distance flown
	};

	FormationSettings2D settings;
	bool alive = true;
	uint64_t node_id = 0;
	uint64_t factory_id = 0; // 0 until the first bullet joined
	uint64_t prepared_sweep = 0;
	// The settings moved the slots: their spots are laid out again.
	bool layout_dirty = true;

	// ---- The slot table (rebuilt by begin_sync / note_member / end_sync) ----
	std::vector<Member> slots;
	std::vector<Member> flying; // launched members without a slot
	int occupied = 0; // slots with an owner (a launched bullet's kept slot included)
	int seated = 0;
	double time_factor = -1.0; // of the slowest member volley, < 0 = no member
	void begin_sync();
	void note_member(BulletVolley2D *volley, uint64_t volley_id, int bullet, FormationSeat2D &seat);
	void end_sync();
	int capacity() const { return settings.capacity(); }
	int member_count() const { return occupied + (int)flying.size() + (int)waiting.size(); }
	// Slots a new bullet can get: with when_full Launch Oldest also those of
	// the bullets that would leave for it.
	int room() const;
	int free_slots() const { return MAX(capacity() - occupied, 0); }

	// ---- Moving the slots ----
	// Puts the formation at `pose` with no motion (its first moment).
	void start(const Pose &pose);
	// One step of `delta` seconds toward `pose` (null: the node is out of the
	// tree and the formation stays where it is).
	void advance(const Pose *pose, double delta);
	// The node jumped (reset_physics_interpolation): the next step has no way between.
	bool running = true; // the node may process (as of the last pass)
	bool jump_noted = false;
	bool jumped = false; // this step: seated bullets are put into their slots
	bool is_started() const { return started; }
	// Lays the slots out again after a setting changed between two steps.
	void refresh_places();
	int get_placed_count() const { return (int)places.size(); }
	const Vector2 &slot_position(int slot) const { return places[(size_t)slot].now; }
	// What this step moved the slot.
	Vector2 slot_shift(int slot) const { return places[(size_t)slot].now - places[(size_t)slot].before; }
	// Where a bullet in the slot faces, (0, 0) = it keeps its heading.
	const Vector2 &slot_facing(int slot) const { return places[(size_t)slot].facing; }
	Vector2 outward_of(int slot) const;
	Vector2 travel_of(int slot) const;
	Vector2 forward() const;
	const Vector2 &get_center() const { return now.center; }

	// ---- Operations (after sync(); no user code) ----
	// Gives members waiting for a slot one, or lets them go.
	void seat_waiting(BulletFactory2D &factory);
	// Bullets of `volley` take free slots; returns how many did.
	int join(BulletFactory2D &factory, BulletVolley2D &volley, int first_bullet, int last_bullet);
	int launch(BulletFactory2D &factory, int count, const FormationAim2D &aim, int only_slot = -1);
	int recall();
	// The automatic and the staggered launches of this step.
	void run_launches(BulletFactory2D &factory, double delta);
	int pending_launches = 0; // launch_interval_sec: still to go
	FormationAim2D pending_aim;

	std::vector<FormationEvent2D> events;
	// Notes a formation_filled / formation_emptied that is due (after a sync).
	void note_fill();
	bool filled_due = false;
	bool emptied_due = false;

private:
	struct Place {
		Vector2 before;
		Vector2 now;
		Vector2 facing;
	};
	struct Placer;
	class SlotFinder;
	std::vector<Place> places;
	std::vector<FormationSpot2D> spots; // every slot filled
	std::vector<FormationSpot2D> closed_spots; // close_ranks: only the taken ones
	int closed_count = -1;
	std::vector<Vector2> trail_before;
	std::vector<Vector2> trail_now;
	FormationTrail2D trail;
	Frame before;
	Frame now;
	Vector2 anchor; // the center of the slots: center + slots_offset
	bool was_full = false;
	bool was_occupied = false;
	bool started = false;
	int placed_layout = -1;
	double interval_clock = 0.0; // launch_interval_sec
	double auto_clock = 0.0; // auto_launch
	std::vector<Member> previous; // the table before this sync: who keeps a contested slot
	std::vector<Member> waiting;

	void place_slots();
	Vector2 face_of(int slot) const;
	void take_slot(int slot, const Member &member);
	bool aim_point(BulletFactory2D &factory, const FormationAim2D &aim, bool &r_has_point, Vector2 &r_point) const;
	int launch_now(BulletFactory2D &factory, int count, const FormationAim2D &aim, int only_slot);
	void launch_member(const Member &member, int slot, const Vector2 &heading);
	void launch_oldest(BulletFactory2D &factory, int slot);
	Vector2 launch_heading(const Member &member, int slot, bool has_point, const Vector2 &point) const;
};

} // namespace BlastBullets2D
