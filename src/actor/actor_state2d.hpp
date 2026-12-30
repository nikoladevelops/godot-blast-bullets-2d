#pragma once
#include "core/emit_guard2d.hpp"
#include "core/variant_enum_cast2d.hpp"
#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
namespace BlastBullets2D {
using namespace godot;
class ActorState2D : public Node2D {
	GDCLASS(ActorState2D, Node2D)
	friend class BulletActor2D;
	struct Settings {
		int move = 0, path_mode = 0, next = 0;
		double speed_scale = 1, radius = 120, pause_sec = 0.5, min_distance = 80, max_distance = 160, distance = 200, windup_sec = 0;
		bool clockwise = true, teleport = false, guns_wait_for_windup = true;
		PackedVector2Array points;
		NodePath path;
		double below_health = 1, target_within = 0, target_beyond = 0, cooldown_sec = 0;
		int max_times = 0, priority = 0;
		double begins_on_hit_chance = 0, begins_at_once_below_health = 0;
		double duration_sec = 0, duration_random = 0;
		int ends_after_shots = 0;
		bool ends_on_target_lost = false;
		double weight = 1;
		StringName next_state;
	} cfg;
	// Per actor life. No candidate list is needed, even while all states are cooling down.
	uint64_t owner_id = 0, life = 0, times = 0;
	double ready_at = 0;
	bool interrupted = false;
	EmitGuardState2D guard;
	void on_setting_changed(bool gates);

protected:
	static void _bind_methods();
	void _notification(int what);
	void _validate_property(PropertyInfo &property) const;

public:
	enum Move : int { MOVE_STAY,
		MOVE_PATH,
		MOVE_PATROL,
		MOVE_WANDER,
		MOVE_CHASE,
		MOVE_KEEP_DISTANCE,
		MOVE_ORBIT,
		MOVE_DASH,
		MOVE_RETURN };
	enum PathMode : int { PATH_LOOP,
		PATH_PING_PONG,
		PATH_ONCE };
	enum Next : int { NEXT_IN_ORDER,
		NEXT_RANDOM,
		NEXT_NAMED };
#define PROPERTY_TABLE "actor/state_properties2d.inc"
#define PROPERTY_FIELD(name) cfg.name
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD
	NodePath get_path_to_curve() const { return cfg.path; }
	void set_path(const NodePath &value);
	PackedVector2Array get_points() const { return cfg.points; }
	void set_points(const PackedVector2Array &value);
	StringName get_next_state() const { return cfg.next_state; }
	void set_next_state(const StringName &value);
	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
};
} // namespace BlastBullets2D
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::ActorState2D::Move);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::ActorState2D::PathMode);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::ActorState2D::Next);
