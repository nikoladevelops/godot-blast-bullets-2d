#pragma once

#include "core/emit_guard2d.hpp"
#include "core/native_callbacks2d.hpp"
#include "core/node_preview2d.hpp"
#include "core/variant_enum_cast2d.hpp"

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/classes/physics_ray_query_parameters2d.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class PatternSpawner2D;

struct TurretSettings2D {
	bool enabled = true;

	int target_source = 0;
	StringName target_group;
	StringName filter_group;
	NodePath target_path;
	int pick = 0;
	String pick_property;
	bool keep_target = true;
	double max_range = 0.0;
	double min_range = 0.0;
	uint32_t wall_mask = 0;
	double search_interval_sec = 0.1;

	double turn_speed_degrees = 360.0;
	double arc_degrees = 360.0;
	bool lead_target = false;
	double lead_speed = 0.0;
	bool return_to_rest = false;

	bool guns_need_target = true;
	double fire_angle_degrees = 8.0;
};

// Turns itself toward a target and lets the spawners under it (its guns) shoot
// only while it points at one: tower defense towers, turrets, the arm of a
// player who aims with the mouse. It picks among the members of a group by
// distance, by turn or by any property of theirs, inside its range, its arc
// and its line of sight. A gun finds the turret it is under when it enters the
// tree and asks it before every shot (PatternSpawner2D::held_by_turret).
class BulletTurret2D : public Node2D {
	GDCLASS(BulletTurret2D, Node2D)

public:
	// All serialized: never renumber.
	enum TargetSource : int {
		SOURCE_NODE_GROUP = 0,
		SOURCE_NODE_PATH = 1,
		SOURCE_MOUSE = 2,
	};
	enum Pick : int {
		PICK_NEAREST = 0,
		PICK_FARTHEST = 1,
		PICK_LEAST_TURN = 2,
		PICK_HIGHEST_VALUE = 3,
		PICK_LOWEST_VALUE = 4,
		PICK_RANDOM = 5,
	};

	BulletTurret2D() {}
	~BulletTurret2D();

#define PROPERTY_TABLE "turret/turret_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE
	StringName get_target_group() const { return settings.target_group; }
	void set_target_group(const StringName &value);
	StringName get_filter_group() const { return settings.filter_group; }
	void set_filter_group(const StringName &value);
	NodePath get_target_path() const { return settings.target_path; }
	void set_target_path(const NodePath &value);
	String get_pick_property() const { return settings.pick_property; }
	void set_pick_property(const String &value);
	int64_t get_wall_mask() const { return settings.wall_mask; }
	void set_wall_mask(int64_t value);
	NODE_PREVIEW_DECLARATIONS2D()

	// Whom it aims at: null when at nobody or at a point (the mouse).
	Node2D *get_target() const;
	bool has_target() const { return aim.found; }
	// Where it points once it has turned: the target, or ahead of a moving one.
	Vector2 get_aim_position() const { return aim.at; }
	// It has a target and points at it (fire_angle_degrees).
	bool is_on_target() const { return on_target; }
	// Before every other target while it can reach it: a Node2D, a Vector2 (a
	// place), null for none.
	void focus(const Variant &target);
	Variant get_focus() const;
	// The direction it has now becomes its rest direction (the middle of its
	// arc). It starts with the one it enters the tree with.
	void rest_here();
	// The spawners it holds.
	TypedArray<Node2D> get_guns() const;

	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
	// {alive, visible, points, draws}.
	Dictionary debug_get_preview() const;

	// ---- For its guns ----
	// The nearest turret above `node`, null without one.
	static BulletTurret2D *above(const Node &node);
	void add_gun(uint64_t gun_id);
	void remove_gun(uint64_t gun_id);
	// A Node2D, a place (Vector2), or null.
	Variant get_target_or_place() const;
	bool holds_fire() const { return settings.enabled && settings.guns_need_target && !on_target; }

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &property) const;

private:
	// A node by id, or a place.
	struct Mark {
		bool found = false;
		uint64_t id = 0; // 0: a place
		Vector2 at;
	};
	struct Candidate {
		uint64_t id = 0;
		Vector2 at;
		double score = 0.0;
	};
	// Everybody in a group as of this frame: turrets that search in one frame
	// share the walk over it.
	struct RollCall {
		StringName group;
		StringName filter;
		const World2D *world = nullptr;
		std::vector<Candidate> members;
	};
	static std::vector<RollCall> roll_calls;
	static uint64_t roll_call_frame;
	static int turrets_in_tree;

	TurretSettings2D settings;
	Mark target;
	Mark focused;
	// Where it aims now; `found` = there is a target.
	Mark aim;
	bool on_target = false;
	double search_left = 0.0;
	// Where the target was `target_seen_tick` physics steps into the game, and
	// how fast it goes.
	Vector2 target_seen_at;
	uint64_t target_seen_tick = 0;
	Vector2 target_velocity;
	bool target_velocity_known = false;
	bool rest_known = false;
	double rest_angle = 0.0;
	std::vector<uint64_t> gun_ids;
	std::vector<Candidate> in_reach; // scratch
	Ref<PhysicsRayQueryParameters2D> ray_query;
	NativeCallbacks2D callbacks;
	EmitGuardState2D emit_guard;
	bool destroying = false;
	NodePreview2D preview{ Color(1.0f, 0.75f, 0.3f, 0.8f) };
	int preview_points = 0;
	Vector2 preview_at;
	double preview_angle = 0.0;

	void on_setting_changed(bool gates);
	void refresh_loop();
	bool steps_in_physics() const;
	PatternSpawner2D *first_gun() const;

	void run_frame(double delta);
	// False: a script's getter freed the turret.
	bool search();
	bool read_values(std::vector<Candidate> &r_list);
	const std::vector<Candidate> &call_roll(const World2D *world) const;
	bool find(Mark &r_mark) const;
	bool in_range(const Vector2 &at) const;
	bool sees(const Mark &mark);
	bool is_own(Node2D &node);
	void take(const Mark &mark);
	void drop();
	void follow_target();
	Vector2 lead() const;
	void forget_velocity();
	double turn(double delta);
	bool local_angle_to(const Vector2 &at, double &r_angle) const;
	double angle_now() const;
	void report(uint64_t target_was, bool had_target, bool was_on);
	void refresh_preview(bool changed);
	void refresh_preview() { refresh_preview(true); }
	void leave_tree();
	void teardown();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletTurret2D::TargetSource);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletTurret2D::Pick);
