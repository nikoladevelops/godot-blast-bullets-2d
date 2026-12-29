#pragma once

#include "data/laser_data2d.hpp"
#include "data/shot_modifiers2d.hpp"

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/array.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// Upgrades for a laser gun, the laser's own twin of BulletModifiers2D: more
// beams, wider, longer, faster, hitting more often, piercing, chaining,
// reflecting, a faster trigger. A LaserSpawner2D lists any number of them
// (`modifiers`) and works them into every shot; its settings and its laser
// data stay as they are. Scales multiply, extras add up. Lasers in flight keep
// what they were fired with. Every accepted change emits `changed`.
class LaserModifiers2D : public Resource {
	GDCLASS(LaserModifiers2D, Resource)

public:
	bool enabled = true;
	double beams_scale = 1.0;
	int extra_beams = 0;
	double spread_scale = 1.0;
	double min_beam_angle_degrees = 0.0;
	double fire_rate_scale = 1.0;
	double width_scale = 1.0;
	double length_scale = 1.0;
	double speed_scale = 1.0;
	double charge_time_scale = 1.0;
	double active_time_scale = 1.0;
	double damage_scale = 1.0;
	Ref<Resource> custom_data;
	double hit_rate_scale = 1.0;
	int extra_pierces = 0;
	int extra_chain_jumps = 0;
	int extra_reflections = 0;
	uint32_t reflect_mask = 0;

#define PROPERTY_TABLE "data/laser_modifier_properties2d.inc"
#define PROPERTY_FIELD(name) name
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_FIELD
#undef PROPERTY_TABLE

	Ref<Resource> get_custom_data() const { return custom_data; }
	void set_custom_data(const Ref<Resource> &value);
	int64_t get_reflect_mask() const { return (int64_t)reflect_mask; }
	void set_reflect_mask(int64_t value);

protected:
	static void _bind_methods();

private:
	void on_setting_changed(bool gates) { emit_changed(); }
};

// What modifiers make of one laser: LaserVolley2D reads its data through this,
// so the data stays the user's (and its live edits still reach the laser).
struct LaserTuning2D {
	double width_scale = 1.0;
	double length_scale = 1.0;
	double speed_scale = 1.0;
	double charge_time_scale = 1.0;
	double active_time_scale = 1.0;
	double hit_rate_scale = 1.0;
	double damage_scale = 1.0;
	int64_t extra_pierces = 0;
	int64_t extra_chain_jumps = 0;
	int64_t extra_reflections = 0;
	uint32_t reflect_mask = 0;
	uint64_t custom_data_id = 0; // the last one set wins; an id, so it never keeps a Resource

	double width(const LaserData2D &d) const { return scaled(d.width, width_scale); }
	double length(const LaserData2D &d) const { return scaled(d.length, length_scale); }
	double speed(const LaserData2D &d) const { return scaled(d.speed, speed_scale); }
	double charge_sec(const LaserData2D &d) const { return scaled(d.charge_sec, charge_time_scale); }
	double active_sec(const LaserData2D &d) const { return scaled(d.active_sec, active_time_scale); } // 0 stays "until ended"
	double hit_interval_sec(const LaserData2D &d) const { return hit_rate_scale == 1.0 ? d.hit_interval_sec : scaled(d.hit_interval_sec, 1.0 / hit_rate_scale); }
	int pierce_limit(const LaserData2D &d) const { return d.pierce_limit > 0 ? clamp_modifier_to_int((int64_t)d.pierce_limit + extra_pierces, 1) : 0; } // 0 = everything
	int chain_jumps(const LaserData2D &d) const { return clamp_modifier_to_int((int64_t)d.chain_jumps + extra_chain_jumps, 0); }
	int reflections(const LaserData2D &d) const { return (int)Math::min((int64_t)d.reflections + extra_reflections, (int64_t)LaserData2D::MAX_REFLECTIONS); }
	uint32_t wall_mask(const LaserData2D &d) const { return (uint32_t)d.wall_mask | (extra_reflections > 0 ? reflect_mask : 0u); }

	bool operator==(const LaserTuning2D &o) const;

private:
	// The product, or the data's own value where it leaves float32.
	static double scaled(double value, double scale);
};

// What a list of modifiers adds up to.
struct LaserModifierSum2D {
	ShotModifierSum2D shot;
	LaserTuning2D laser;

	static LaserModifierSum2D of(const Array &modifiers);
};

} // namespace BlastBullets2D
