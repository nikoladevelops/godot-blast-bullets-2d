#pragma once

#include "combat/bullet_status2d.hpp"
#include "core/emit_guard2d.hpp"
#include "core/node_preview2d.hpp"
#include "core/variant_enum_cast2d.hpp"
#include "data/bullet_pickup_data2d.hpp"
#include "data/bullet_volley_data2d.hpp"
#include "zone/zone_look2d.hpp"

#include <godot_cpp/classes/node2d.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/node_path.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <cstdint>
#include <unordered_map>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class BulletFactory2D;

struct ZoneSettings2D {
	bool enabled = true;
	int shape = 0;
	double radius = 100.0;
	double inner_radius = 0.0;
	double arc_degrees = 360.0;
	Vector2 size = Vector2(200, 100);
	uint32_t can_hit_mask = 0;
	bool count_bullet_size = true;

	int response = 0;
	int reflect_mode = 0;
	double reflect_speed_scale = 1.0;
	NodePath collector_path;
	bool ends_lasers = false;
	int capacity = 0;

	double speed_scale = 1.0;
	double pull = 0.0;
	double swirl = 0.0;
	Vector2 wind;
};

// An area that does something to every bullet it touches: clears it, sends it
// back, turns it into a pickup, slows it, pulls it. Shields, bombs, parries,
// black holes, time bubbles. Every factory of its world looks at it once per
// physics step, after the bullets moved (bullet_factory2d_zone.cpp), and tests
// the whole way each bullet flew and the zone moved, without physics layers.
class BulletZone2D : public Node2D {
	GDCLASS(BulletZone2D, Node2D)

public:
	// All serialized: never renumber.
	enum Shape : int {
		SHAPE_CIRCLE = 0,
		SHAPE_RECTANGLE = 1,
	};
	enum Response : int {
		RESPONSE_CLEAR = 0,
		RESPONSE_REFLECT = 1,
		RESPONSE_PICKUPS = 2,
		RESPONSE_LET_THROUGH = 3,
	};
	enum ReflectMode : int {
		REFLECT_MIRROR = 0,
		REFLECT_BACK = 1,
		REFLECT_OUTWARD = 2,
		REFLECT_AT_SHOOTER = 3,
	};

	BulletZone2D() {}
	~BulletZone2D();

#define PROPERTY_TABLE "zone/zone_properties2d.inc"
#define PROPERTY_FIELD(name) settings.name
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE
	Vector2 get_size() const { return settings.size; }
	void set_size(const Vector2 &value);
	int64_t get_can_hit_mask() const { return settings.can_hit_mask; }
	void set_can_hit_mask(int64_t value);
	Ref<BulletVolleyData2D> get_reflected_data() const { return reflected_data; }
	void set_reflected_data(const Ref<BulletVolleyData2D> &value);
	Ref<BulletPickupData2D> get_pickup() const { return pickup; }
	void set_pickup(const Ref<BulletPickupData2D> &value);
	NodePath get_collector_path() const { return settings.collector_path; }
	void set_collector_path(const NodePath &value);
	Ref<BulletStatus2D> get_bullet_status() const { return bullet_status; }
	void set_bullet_status(const Ref<BulletStatus2D> &value);
	Vector2 get_wind() const { return settings.wind; }
	void set_wind(const Vector2 &value);
	NODE_PREVIEW_DECLARATIONS2D()

	// Answers every bullet in the area right now, once, whether the zone is
	// enabled or not (a parry, a bomb). Returns how many it answered.
	int pulse();
	// How many live bullets it touches right now (enabled or not).
	int count_bullets() const;
	bool contains_point(const Vector2 &position) const;
	// The zone was put somewhere else instead of moving there: what lies
	// between is not in its way (reset_physics_interpolation() says so too).
	void reset_sweep();

	// How many bullets it answered since the last refill(), and whether that
	// used its capacity up (it does nothing at all from then on).
	int get_taken_count() const { return taken; }
	bool is_used_up() const { return settings.capacity > 0 && taken >= settings.capacity; }
	void refill();

	PackedStringArray _get_configuration_warnings() const override;
	PackedStringArray get_setup_warnings() const { return _get_configuration_warnings(); }
	// {alive, visible, points, draws}.
	Dictionary debug_get_preview() const;

	// ---- For the factory ----
	// Every zone in a scene tree, in the order they entered it.
	static std::vector<BulletZone2D *> zones_in_tree;
	EmitGuardState2D emit_guard;
	const ZoneSettings2D &get_settings() const { return settings; }
	// In the tree, not dying, with room left; `on` = also enabled and allowed to
	// process (Disabled or a paused tree: a zone like that answers nobody).
	bool is_usable() const;
	bool is_on() const { return settings.enabled && is_usable() && can_process(); }
	// Something would come of a bullet that touches it.
	bool has_answer();
	bool has_field() const { return settings.speed_scale != 1.0 || settings.pull != 0.0 || settings.swirl != 0.0 || settings.wind != Vector2(); }
	// The area where the node stands now; false when it has no usable place.
	bool read_shape(ZoneShape2D &r_shape) const;
	bool read_field(ZoneFieldRules2D &r_rules) const;
	// This pass's look for one factory (false: nothing to look with), the
	// marks it keeps on that factory's volleys, and the end of the look.
	bool begin_look(uint64_t factory_id, uint64_t pass, double longest_way, ZoneLook2D &r_look);
	const ZoneMarks2D *find_marks(uint64_t factory_id, const ZoneVolley2D &seen, uint64_t pass);
	ZoneMarks2D &marks_for(uint64_t factory_id, const ZoneVolley2D &seen, uint64_t pass);
	void end_look(uint64_t factory_id, uint64_t pass);
	int room() const { return settings.capacity > 0 ? MAX(settings.capacity - taken, 0) : INT32_MAX; }
	void note_taken(int count) { taken = count > INT32_MAX - taken ? INT32_MAX : taken + count; }
	Node2D *collector() const;
	// What it makes of the bullets was refused (with its own error): nothing
	// more until a setting changes, instead of the same error every step.
	void note_refused() { refused = true; }

protected:
	static void _bind_methods();
	void _notification(int p_what);
	void _validate_property(PropertyInfo &property) const;

private:
	// What it knows about one factory's bullets (nearly always there is one).
	struct Sight {
		uint64_t factory_id = 0;
		uint64_t pass = 0;
		bool jumped = false; // reset_sweep(): where it was says nothing
		ZoneShape2D shape;
		std::unordered_map<uint64_t, ZoneMarks2D> volleys;
	};

	ZoneSettings2D settings;
	Ref<BulletVolleyData2D> reflected_data;
	Ref<BulletPickupData2D> pickup;
	Ref<BulletStatus2D> bullet_status;
	std::vector<Sight> sights;
	int taken = 0;
	bool refused = false;
	bool destroying = false;
	NodePreview2D preview{ Color(0.55f, 1.0f, 0.65f, 0.9f) };
	int preview_points = 0;

	Sight *sight_of(uint64_t factory_id);
	void on_setting_changed(bool gates);
	void queue_warm_up(); // what it gives, reflects or drops (BulletFactory2D::warm_up_new)
	void warm_up_gifts();
	bool warm_up_queued = false;
	uint64_t warm_up_factory_id = 0;
	void refresh_preview();
	void teardown();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletZone2D::Shape);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletZone2D::Response);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletZone2D::ReflectMode);
