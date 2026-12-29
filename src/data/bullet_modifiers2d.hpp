#pragma once

#include "data/shot_modifiers2d.hpp"

#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/array.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

class BulletVolleyData2D;

// Upgrades for a gun (or a debuff, a difficulty, a power-up): more bullets,
// bigger, faster, piercing, bouncing, a faster trigger. A BulletSpawner2D
// lists any number of them (`modifiers`) and works them into every shot; the
// spawner's own settings and its spawn data stay as they are, so taking a
// modifier away gives the plain gun back. Scales of several modifiers
// multiply, extras add up. Edits apply from the next shot; bullets in flight
// keep what they were fired with. Every accepted change emits `changed`.
class BulletModifiers2D : public Resource {
	GDCLASS(BulletModifiers2D, Resource)

public:
	bool enabled = true;
	// The pattern.
	double bullets_scale = 1.0;
	int extra_bullets = 0;
	double spread_scale = 1.0;
	double min_bullet_angle_degrees = 0.0;
	// The trigger.
	double fire_rate_scale = 1.0;
	// Each bullet.
	double size_scale = 1.0;
	double speed_scale = 1.0;
	double life_time_scale = 1.0;
	double damage_scale = 1.0;
	Ref<Resource> custom_data;
	// Hits and bounces.
	int extra_hits = 0;
	int extra_bounces = 0;
	uint32_t bounce_mask = 0;

	bool get_enabled() const { return enabled; }
	void set_enabled(bool value);
	double get_bullets_scale() const { return bullets_scale; }
	void set_bullets_scale(double value);
	int get_extra_bullets() const { return extra_bullets; }
	void set_extra_bullets(int value);
	double get_spread_scale() const { return spread_scale; }
	void set_spread_scale(double value);
	double get_min_bullet_angle_degrees() const { return min_bullet_angle_degrees; }
	void set_min_bullet_angle_degrees(double value);
	double get_fire_rate_scale() const { return fire_rate_scale; }
	void set_fire_rate_scale(double value);
	double get_size_scale() const { return size_scale; }
	void set_size_scale(double value);
	double get_speed_scale() const { return speed_scale; }
	void set_speed_scale(double value);
	double get_life_time_scale() const { return life_time_scale; }
	void set_life_time_scale(double value);
	double get_damage_scale() const { return damage_scale; }
	void set_damage_scale(double value);
	Ref<Resource> get_custom_data() const { return custom_data; }
	void set_custom_data(const Ref<Resource> &value);
	int get_extra_hits() const { return extra_hits; }
	void set_extra_hits(int value);
	int get_extra_bounces() const { return extra_bounces; }
	void set_extra_bounces(int value);
	int64_t get_bounce_mask() const { return (int64_t)bounce_mask; }
	void set_bounce_mask(int64_t value);

protected:
	static void _bind_methods();

private:
	// A scale: finite and > 0.
	void store_scale(double &field, double value, const char *property_name);
};

// What a list of modifiers adds up to (plain data, compared to see whether
// anything changed since the last shot).
struct BulletModifierSum2D {
	ShotModifierSum2D shot; // the pattern and the trigger
	double size_scale = 1.0;
	double speed_scale = 1.0;
	double life_time_scale = 1.0;
	double damage_scale = 1.0;
	uint64_t custom_data_id = 0; // the last one set wins; an id, so the sum never keeps a Resource
	int64_t extra_hits = 0;
	int64_t extra_bounces = 0;
	uint32_t bounce_mask = 0;

	static BulletModifierSum2D of(const Array &modifiers);

	// The part a shot carries as a copy of the spawn data (its split children
	// inherit it): lifetime, custom data, hits and bounces.
	bool changes_data() const { return life_time_scale != 1.0 || damage_scale != 1.0 || custom_data_id != 0 || extra_hits != 0 || extra_bounces != 0; }
	bool same_data(const BulletModifierSum2D &o) const { return life_time_scale == o.life_time_scale && damage_scale == o.damage_scale && custom_data_id == o.custom_data_id && extra_hits == o.extra_hits && extra_bounces == o.extra_bounces && bounce_mask == o.bounce_mask; }

	void apply_to_data(BulletVolleyData2D &copy) const;
	// The mask of bullets fired with `collision_mask`.
	int64_t collision_mask(int64_t collision_mask) const { return extra_bounces > 0 ? collision_mask | (int64_t)bounce_mask : collision_mask; }
};

} // namespace BlastBullets2D
