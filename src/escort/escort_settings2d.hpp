#pragma once

#include <godot_cpp/variant/string_name.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// What an escort is doing (bound as BulletEscort2D.BulletPhase): never renumber.
enum EscortPhaseId2D : uint8_t {
	ESCORT_PHASE_NONE = 0, // an ordinary bullet
	ESCORT_PHASE_RIDING = 1, // in its place
	ESCORT_PHASE_JOINING = 2, // on its way to its place (back)
	ESCORT_PHASE_HUNTING = 3, // around a target
	ESCORT_PHASE_STAYING = 4, // around the spot where its leader ended
};

// BulletEscort2D's knobs (defaults = the inspector's).
struct EscortSettings2D {
	double spin_speed_degrees = 120.0;
	bool turn_with_leader = true;
	double turn_speed_degrees = 360.0;
	double flatness = 0.0;
	double tilt_degrees = 0.0;
	double tilt_step_degrees = 0.0;
	double pulse_amount = 0.0;
	double pulse_sec = 1.0;
	double pulse_spread = 0.0;
	int facing = 0;
	double travel_speed = 500.0;
	double smooth_sec = 0.25;
	bool hold_life_time = true;

	int when_leader_ends = 0;
	double launch_after_sec = 0.0;
	double launch_step_sec = 0.15;

	StringName hunt_group;
	double hunt_range = 200.0;
	int hunt_style = 0;
	double hunt_radius = 60.0;
	double hunt_search_sec = 0.1;
	double hunt_for_sec = 0.0;
	bool comes_back = true;
	double leash_range = 0.0;
	int max_hunts = 0;

	bool hunts() const { return !hunt_group.is_empty(); }
	bool circles() const { return hunts() && hunt_style == 0; }
};

} // namespace BlastBullets2D
