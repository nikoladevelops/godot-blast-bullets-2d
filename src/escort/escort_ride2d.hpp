#pragma once

#include "escort/bullet_escort2d.hpp"

#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

class BulletVolley2D;
struct GrazeTargetList2D;

// Escorts (BulletEscort2D): the plain data of a volley whose bullets fly
// around the bullets of another volley, and the math of their places.
// bullet_volley2d_escort.cpp drives it, BulletVolley2D::step_escort moves the
// bullets.

// Timers count float seconds: a tick this near its end is on it.
constexpr double ESCORT_TIMER_SLACK = 1e-5;

enum EscortEventKind2D : uint8_t {
	ESCORT_EVENT_BROKE_AWAY,
	ESCORT_EVENT_RETURNED,
	ESCORT_EVENT_LEADER_LOST,
};

struct EscortEvent2D {
	uint64_t epoch = 0;
	uint64_t target_id = 0;
	int bullet = 0;
	EscortEventKind2D kind = ESCORT_EVENT_BROKE_AWAY;
	bool dives = false; // it flies at its target as an ordinary bullet
};

// One escort. Its leader is a bullet of the volley the ride names, in the life
// it had when they met; -1 once that ended (it never comes back).
struct EscortSeat2D {
	uint64_t leader_epoch = 0;
	uint64_t target_id = 0;
	Vector2 place; // from what it circles, x ahead of the leader
	Vector2 ahead{ 1, 0 }; // which way that is now (unit, eased after the leader)
	Vector2 center; // what it circled at its last tick
	Vector2 last_goal; // and where its place was
	Vector2 drift; // the velocity it had when it set out (fades over smooth_sec)
	Vector2 jumps_seen; // how far its leader had been teleported in all
	int leader = -1;
	int number = 0; // among its leader's escorts
	uint32_t target_slot = 0;
	int hunts = 0; // how often it broke away
	float time = 0.0f; // in this phase
	float age = 0.0f; // with its leader
	EscortPhaseId2D phase = ESCORT_PHASE_NONE;
	bool settled = false; // last_goal is its place around the same center
	bool away = false; // it hunts, or is on its way back from it

	// Its place around a target: where it stands around its leader, at
	// hunt_radius (0 = as far as from the leader).
	Vector2 hunting_place(const EscortSettings2D &settings) const;
};

// What one tick reads for every escort of the volley (looked up by id right
// before the move loop, which runs no user code).
struct EscortTick2D {
	const EscortSettings2D *settings = nullptr;
	const BulletVolley2D *leaders = nullptr; // null: their volley is gone
	const GrazeTargetList2D *targets = nullptr; // null: nobody to hunt
	Vector2 spin{ 1, 0 }; // unit: the turn of all places
	Vector2 tilt{ 1, 0 }; // unit
	double clock = 0.0;
	double delta = 0.0;
	real_t cos_turn = -1.0; // how far `ahead` may turn this tick (-1: all the way)
	real_t sin_turn = 0.0;
	bool slots_mapped = false; // EscortRide2D::target_at_slot is this tick's
};

struct EscortRide2D {
	Ref<BulletEscort2D> escort; // never null
	uint64_t leaders_id = 0;
	int leaders_life = 0;
	uint32_t jumps_serial = 0; // the leaders' teleports this volley followed
	std::vector<EscortSeat2D> seats; // one per bullet of the volley
	int members = 0; // seats in use, frozen bullets included
	double spin_angle = 0.0; // degrees
	double clock = 0.0;
	EscortTick2D tick;
	std::vector<int> target_at_slot; // slot -> index in tick.targets, -1 = none

	// Each bullet looks for a target once per hunt_search_sec, every bullet
	// at another moment.
	bool search_is_due(int bullet_index) const;
	// Starts a tick of `delta` seconds (its leaders and targets come after).
	void advance(double delta);
	// The index of the seat's target in this tick's list, -1 when it is gone.
	int target_of(const EscortSeat2D &seat);
};

inline Vector2 turned_by2d(const Vector2 &v, const Vector2 &turn) {
	return Vector2(v.x * turn.x - v.y * turn.y, v.x * turn.y + v.y * turn.x);
}
inline Vector2 turned_back_by2d(const Vector2 &v, const Vector2 &turn) {
	return Vector2(v.x * turn.x + v.y * turn.y, v.y * turn.x - v.x * turn.y);
}

// Where the place `place` of escort `number` is, seen from what it circles.
Vector2 escort_place2d(const EscortTick2D &tick, const Vector2 &place, const Vector2 &ahead, int number);

// `ahead` turned toward the unit vector `wanted` by at most this tick's turn.
Vector2 escort_turned2d(const EscortTick2D &tick, const Vector2 &ahead, const Vector2 &wanted);

// The usable target nearest to `from` within `range` (and within `leash` of
// `post`, when given): its index in the list, -1 when there is none.
int nearest_target_within2d(const GrazeTargetList2D &list, const Vector2 &from, double range, const Vector2 *post = nullptr, double leash = 0.0);

} // namespace BlastBullets2D
