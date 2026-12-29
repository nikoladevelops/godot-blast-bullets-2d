#pragma once

#include "combat/bullet_status2d.hpp"
#include "core/variant_enum_cast2d.hpp"
#include <godot_cpp/classes/resource.hpp>
#include <godot_cpp/variant/typed_array.hpp>

namespace BlastBullets2D {
using namespace godot;

// Bullet clashes: bullets touching other bullets (of other volleys, other
// spawners, and with with_same_volley of their own volley too) and laser
// beams. One resource describes ONE side of a clash, like a physics body:
//   - clash_layer: what this bullet (or beam) IS;
//   - clash_mask: what it REACTS TO;
//   - response: what happens to IT when it touches something on its mask
//     (bounce off it, be destroyed after `durability` clashes, or only
//     report the clash through the bullet_clashed signal).
// Two bullets react independently: a player shot (layer 1, mask 0) can
// destroy enemy bullets (layer 2, mask 1, Destroy) and fly on untouched.
// A laser beam never reacts (it is a clash body only): bullets whose mask
// holds the laser's layer bounce off the beam or are cut by it.
//
// Detection is math in the factory's sweep (a spatial grid over every armed
// bullet, circle against circle, circle against beam): no physics layers,
// areas or monitorable needed, deterministic, and free while nothing is
// armed. A bullet's size is its collision shape's bounding radius times its
// own scale times radius_scale.
//
// Armed bullets keep a reference: edits reach bullets in flight on the next
// tick. Every accepted change emits `changed`.
class BulletClash2D : public Resource {
	GDCLASS(BulletClash2D, Resource)

public:
	// SERIALIZED ids: never renumber.
	enum ClashResponse : int {
		// Reflect off the other bullet (or the beam) like off a wall, scaled
		// by bounce_strength; fires the On Bounce sound and effect triggers.
		CLASH_BOUNCE = 0,
		// Count the clash; at `durability` clashes the bullet is destroyed
		// (On Destroy sound and effect, a split on a killing hit).
		CLASH_DESTROY = 1,
		// Nothing happens to the bullet: only the bullet_clashed signal.
		CLASH_REPORT = 2
	};

	ClashResponse response = CLASH_BOUNCE;
	uint32_t clash_layer = 1;
	uint32_t clash_mask = 1;
	bool with_same_volley = false;
	bool with_same_spawner = true;
	real_t bounce_strength = 1.0;
	int durability = 1;
	real_t radius_scale = 1.0;
	TypedArray<BulletStatus2D> gives_statuses;

	ClashResponse get_response() const;
	void set_response(ClashResponse value);
	int64_t get_clash_layer() const;
	void set_clash_layer(int64_t value);
	int64_t get_clash_mask() const;
	void set_clash_mask(int64_t value);
	bool get_with_same_volley() const;
	void set_with_same_volley(bool value);
	bool get_with_same_spawner() const;
	void set_with_same_spawner(bool value);
	real_t get_bounce_strength() const;
	void set_bounce_strength(real_t value);
	int get_durability() const;
	void set_durability(int value);
	real_t get_radius_scale() const;
	void set_radius_scale(real_t value);
	TypedArray<BulletStatus2D> get_gives_statuses() const;
	void set_gives_statuses(const TypedArray<BulletStatus2D> &value);

	// Whether this side reacts to something on `other_layer`.
	bool reacts_to(uint32_t other_layer) const { return (clash_mask & other_layer) != 0; }

protected:
	static void _bind_methods();

private:
	bool store_mask(uint32_t &field, int64_t value, const char *property_name);
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletClash2D::ClashResponse);
