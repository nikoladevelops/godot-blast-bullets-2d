#pragma once

#include "core/canvas_draw_item2d.hpp"
#include "core/emit_guard2d.hpp"
#include "core/variant_enum_cast2d.hpp"
#include "formation/formation_state2d.hpp"
#include "patterns/pattern_inputs2d.hpp"

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>

#include <memory>

namespace BlastBullets2D {
using namespace godot;

class BulletVolley2D;
class BulletFactory2D;

// Slots around a node that bullets fly into, ride along in, leave on command
// and come back to: shields that become a salvo, options, wingmen, a boss's
// halo. The node is where the formation is (a child of the player, a boss);
// the slots move with it and the factory flies the bullets. Everything a
// bullet needs in the tick lives in FormationState2D, shared with the volleys.
class BulletFormation2D : public Node2D {
	GDCLASS(BulletFormation2D, Node2D)

public:
	// All serialized: never renumber.
	enum Layout : int {
		LAYOUT_RING = FORMATION_LAYOUT_RING,
		LAYOUT_LINE = FORMATION_LAYOUT_LINE,
		LAYOUT_WINGS = FORMATION_LAYOUT_WINGS,
		LAYOUT_GRID = FORMATION_LAYOUT_GRID,
		LAYOUT_TRAIL = FORMATION_LAYOUT_TRAIL,
		LAYOUT_CUSTOM = FORMATION_LAYOUT_CUSTOM,
	};
	enum SlotChoice : int {
		SLOT_FIRST_FREE = FORMATION_SLOT_FIRST_FREE,
		SLOT_NEAREST = FORMATION_SLOT_NEAREST,
	};
	enum WhenFull : int {
		FULL_FLY_ON = FORMATION_FULL_FLY_ON,
		FULL_LAUNCH_OLDEST = FORMATION_FULL_LAUNCH_OLDEST,
	};
	enum Facing : int {
		FACE_OUTWARD = FORMATION_FACE_OUTWARD,
		FACE_INWARD = FORMATION_FACE_INWARD,
		FACE_TRAVEL = FORMATION_FACE_TRAVEL,
		FACE_FORWARD = FORMATION_FACE_FORWARD,
		FACE_KEEP = FORMATION_FACE_KEEP,
	};
	enum LaunchAim : int {
		LAUNCH_OUTWARD = FORMATION_LAUNCH_OUTWARD,
		LAUNCH_FORWARD = FORMATION_LAUNCH_FORWARD,
		LAUNCH_TRAVEL = FORMATION_LAUNCH_TRAVEL,
		LAUNCH_AT_TARGET = FORMATION_LAUNCH_AT_TARGET,
		LAUNCH_KEEP = FORMATION_LAUNCH_KEEP,
	};
	enum LaunchOrder : int {
		ORDER_SLOT = FORMATION_ORDER_SLOT,
		ORDER_OLDEST = FORMATION_ORDER_OLDEST,
		ORDER_NEAREST = FORMATION_ORDER_NEAREST,
	};
	enum AutoLaunch : int {
		AUTO_LAUNCH_OFF = FORMATION_AUTO_LAUNCH_OFF,
		AUTO_LAUNCH_INTERVAL = FORMATION_AUTO_LAUNCH_INTERVAL,
		AUTO_LAUNCH_WHEN_FULL = FORMATION_AUTO_LAUNCH_WHEN_FULL,
	};
	enum BulletPhase : int {
		PHASE_NONE = FORMATION_PHASE_NONE,
		PHASE_FLYING_IN = FORMATION_PHASE_FLYING_IN,
		PHASE_SEATED = FORMATION_PHASE_SEATED,
		PHASE_LAUNCHED = FORMATION_PHASE_LAUNCHED,
		PHASE_RETURNING = FORMATION_PHASE_RETURNING,
	};

	BulletFormation2D();
	~BulletFormation2D();

#define FORMATION_GROUP(title)
#define FORMATION_ENUM(name, Enum, last_id, hint, gates)           \
	Enum get_##name() const { return (Enum)state->settings.name; } \
	void set_##name(Enum value);
#define FORMATION_BOOL(name, gates)                          \
	bool get_##name() const { return state->settings.name; } \
	void set_##name(bool value);
#define FORMATION_REAL(name, hint, ok, text)                   \
	double get_##name() const { return state->settings.name; } \
	void set_##name(double value);
#define FORMATION_INT(name, hint, ok, text)                     \
	int64_t get_##name() const { return state->settings.name; } \
	void set_##name(int64_t value);
#define FORMATION_OWN(info, name)
#include "formation/formation_properties2d.inc"
	PackedVector2Array get_custom_slots() const { return state->settings.custom_slots; }
	void set_custom_slots(const PackedVector2Array &value);
	Vector2 get_slots_offset() const { return state->settings.slots_offset; }
	void set_slots_offset(const Vector2 &value);
	StringName get_launch_target_group() const { return state->settings.launch_target_group; }
	void set_launch_target_group(const StringName &value);

	bool get_preview_enabled() const { return preview_enabled; }
	void set_preview_enabled(bool value);
	bool get_preview_during_runtime() const { return preview_during_runtime; }
	void set_preview_during_runtime(bool value);
	Color get_preview_color() const { return preview_color; }
	void set_preview_color(const Color &value);
	int get_preview_z_index() const { return preview_item.z_index; }
	void set_preview_z_index(int64_t value);
	bool get_preview_z_as_relative() const { return preview_item.z_as_relative; }
	void set_preview_z_as_relative(bool value);

	// ---- Bullets in and out (each returns how many bullets it moved) ----
	// Gives a volley's flying bullets (or one of them) slots while there are
	// free ones; when_full decides about the rest.
	int join(const Variant &volley, int bullet_index = -1);
	// Seated bullets leave: `count` of them in launch_order (0 = all), toward
	// `at` (a Vector2 or Node2D; null = launch_aim).
	int launch(int count = 0, const Variant &at = Variant());
	bool launch_slot(int slot, const Variant &at = Variant());
	// Every launched bullet still flying turns back.
	int recall();
	// Every member flies on as an ordinary bullet.
	int release_all();
	// join() without its reports (BulletSpawner2D arms a fresh volley with
	// it); -1: the formation holds bullets of another factory.
	int join_volley(BulletVolley2D &volley, int first_bullet, int last_bullet);

	int get_capacity() const { return state->capacity(); }
	int get_member_count() const;
	int get_seated_count() const;
	int get_free_slot_count() const;
	bool is_full() const;
	int get_room() const; // FormationState2D::room
	Transform2D get_slot_transform(int slot) const;
	PackedVector2Array get_slot_positions() const;
	// {volley, bullet_index, phase} of a slot's owner, empty for a free slot.
	Dictionary get_slot_bullet(int slot) const;

	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
	// {alive, visible, slots, draws}.
	Dictionary debug_get_preview() const;

	// ---- For the factory ----
	EmitGuardState2D emit_guard;
	const std::shared_ptr<FormationState2D> &get_state() const { return state; }
	// Where the node stands; false while it is out of the tree or its
	// transform is broken (the formation stays where it was).
	bool read_pose(FormationState2D::Pose &r_pose) const;
	void emit_bullet_seated(BulletVolley2D *volley, int bullet_index, int slot, bool returned);
	void emit_bullet_launched(BulletVolley2D *volley, int bullet_index, int slot);
	void emit_fill_state(bool filled);
	void refresh_runtime_preview();

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &property) const;

private:
	std::shared_ptr<FormationState2D> state;
	bool destroying = false;
	bool preview_enabled = true;
	bool preview_during_runtime = false;
	Color preview_color = Color(0.45f, 0.85f, 1.0f, 0.9f);
	CanvasDrawItem2D preview_item;
	int preview_slots = 0;

	BulletFactory2D *factory() const;
	// The factory with the slot table brought up to date, null before the
	// first bullet joined.
	BulletFactory2D *synced_factory() const;
	// The slots where they are now (laid out from the node before the first
	// bullet joined).
	const FormationState2D &placed_state() const;
	bool slot_valid(int slot, const char *function_name) const;
	static bool read_aim(const Variant &at, const char *function_name, FormationAim2D &r_aim);
	void on_setting_changed(bool gates);
	bool preview_wanted() const;
	void refresh_preview();
	void teardown();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::Layout);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::SlotChoice);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::WhenFull);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::Facing);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::LaunchAim);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::LaunchOrder);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::AutoLaunch);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletFormation2D::BulletPhase);
