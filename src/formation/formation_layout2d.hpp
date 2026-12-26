#pragma once

#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/string_name.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cstddef>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// The settings of a BulletFormation2D and the pure math that turns them into
// slot positions (no node, no bullet, no engine call): the runtime, the
// editor preview and get_slot_transform() all place slots through it.

// The ids are BulletFormation2D's bound enums (serialized: never renumber).
enum FormationLayoutId2D : int {
	FORMATION_LAYOUT_RING = 0,
	FORMATION_LAYOUT_LINE = 1,
	FORMATION_LAYOUT_WINGS = 2,
	FORMATION_LAYOUT_GRID = 3,
	FORMATION_LAYOUT_TRAIL = 4,
	FORMATION_LAYOUT_CUSTOM = 5,
};
enum FormationFacingId2D : int {
	FORMATION_FACE_OUTWARD = 0,
	FORMATION_FACE_INWARD = 1,
	FORMATION_FACE_TRAVEL = 2,
	FORMATION_FACE_FORWARD = 3,
	FORMATION_FACE_KEEP = 4,
};
enum FormationLaunchAimId2D : int {
	FORMATION_LAUNCH_OUTWARD = 0,
	FORMATION_LAUNCH_FORWARD = 1,
	FORMATION_LAUNCH_TRAVEL = 2,
	FORMATION_LAUNCH_AT_TARGET = 3,
	FORMATION_LAUNCH_KEEP = 4,
};
enum FormationLaunchOrderId2D : int {
	FORMATION_ORDER_SLOT = 0,
	FORMATION_ORDER_OLDEST = 1,
	FORMATION_ORDER_NEAREST = 2,
};
enum FormationSlotChoiceId2D : int {
	FORMATION_SLOT_FIRST_FREE = 0,
	FORMATION_SLOT_NEAREST = 1,
};
enum FormationWhenFullId2D : int {
	FORMATION_FULL_FLY_ON = 0,
	FORMATION_FULL_LAUNCH_OLDEST = 1,
};
enum FormationAutoLaunchId2D : int {
	FORMATION_AUTO_LAUNCH_OFF = 0,
	FORMATION_AUTO_LAUNCH_INTERVAL = 1,
	FORMATION_AUTO_LAUNCH_WHEN_FULL = 2,
};

struct FormationSettings2D {
	// Slots
	int layout = FORMATION_LAYOUT_RING;
	int slot_count = 8;
	double radius = 80.0;
	double arc_degrees = 360.0;
	int ring_count = 1;
	double ring_spacing = 32.0;
	double spacing = 32.0;
	int columns = 4;
	double wing_angle_degrees = 45.0;
	PackedVector2Array custom_slots;
	Vector2 slots_offset;
	bool close_ranks = false;
	int slot_choice = FORMATION_SLOT_FIRST_FREE;
	int when_full = FORMATION_FULL_FLY_ON;
	// Motion
	double orbit_speed_degrees = 90.0;
	bool alternate_rings = false;
	bool follow_rotation = true;
	double follow_smoothing_sec = 0.0;
	double pulse_amount = 0.0;
	double pulse_period_sec = 2.0;
	// Joining
	double travel_speed = 500.0;
	double swing_in_sec = 0.3;
	bool hold_life_time = true;
	int facing = FORMATION_FACE_OUTWARD;
	double facing_turn_speed_degrees = 1080.0;
	// Launching
	int launch_aim = FORMATION_LAUNCH_OUTWARD;
	StringName launch_target_group;
	int launch_order = FORMATION_ORDER_SLOT;
	double launch_speed = 0.0;
	double launch_interval_sec = 0.0;
	double launch_min_hold_sec = 0.0;
	double launched_life_time_sec = 0.0;
	int auto_launch = FORMATION_AUTO_LAUNCH_OFF;
	double auto_launch_interval_sec = 1.0;
	int auto_launch_count = 1;
	// Returning
	double return_after_sec = 0.0;
	double return_after_distance = 0.0;
	bool return_on_hit = false;
	int max_returns = 0;
	bool reserve_slots = true;

	int capacity() const { return layout == FORMATION_LAYOUT_CUSTOM ? (int)custom_slots.size() : slot_count; }
	bool returns_by_itself() const { return return_after_sec > 0.0 || return_after_distance > 0.0 || return_on_hit; }
};

// One slot of a layout before it turns: its spot around the center and which
// way its ring turns (every second one the other way with alternate_rings).
struct FormationSpot2D {
	Vector2 local;
	bool reversed = false;
};

// The spots of `count` slots (r_spots gets exactly `count`). A Trail has no
// spots: its slots stand on the path the center flew (FormationTrail2D).
void formation_layout2d(const FormationSettings2D &s, int count, std::vector<FormationSpot2D> &r_spots);

// Where the center flew, by the distance flown: a slot stands a fixed distance
// behind the head. Before the first move the path runs straight back.
class FormationTrail2D {
	struct Sample {
		Vector2 position;
		double at = 0.0; // distance flown
	};
	std::vector<Sample> samples;
	size_t first = 0; // samples before it are out of reach (dropped in bulk)
	Vector2 back; // direction of the path before the first sample
	Vector2 head;

public:
	void start(const Vector2 &center, const Vector2 &forward);
	// The center moved: a new sample past `grain` px, samples more than
	// `reach` px behind the head go.
	void move_to(const Vector2 &center, double grain, double reach);
	double head_distance() const;
	// The points `spacing`, 2 x `spacing`, ... behind the distance `from`.
	void place(double from, double spacing, int count, std::vector<Vector2> &r_points) const;
	int get_sample_count() const { return (int)(samples.size() - first); }
};

} // namespace BlastBullets2D
