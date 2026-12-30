#pragma once

#include "combat/bullet_status2d.hpp"

#include <godot_cpp/variant/typed_array.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

class BulletExplosion2D;
class BulletFactory2D;
class BulletHurtbox2D;

// What a bullet or a beam does to whom it hits, and where it explodes (the
// Combat group of BulletVolleyData2D and LaserData2D). Damage and statuses
// reach a BulletHurtbox2D by themselves; whatever else is hit hears of it
// through the signals.
struct HitPayload2D {
	double damage = 1.0;
	TypedArray<BulletStatus2D> hit_statuses;
	Ref<BulletExplosion2D> explosion;
	int64_t explosion_triggers = 0; // a bit per event of whoever carries it
	// What modifiers make of it, statuses and explosion included. Never saved.
	double damage_scale = 1.0;

	explicit HitPayload2D(int64_t p_explosion_triggers = 0);
	HitPayload2D(const HitPayload2D &other);
	HitPayload2D &operator=(const HitPayload2D &other);
	~HitPayload2D();

	bool explodes_on(int event) const { return explosion.is_valid() && (explosion_triggers & (int64_t(1) << event)) != 0; }
	// `scale`: the damage_scale in force. User code: whoever calls it looks after
	// itself.
	void deal_to(BulletHurtbox2D &target, double scale, uint64_t source_id) const;
	// Runs none. `mask`: whom an explosion without layers of its own hits.
	void explode(BulletFactory2D &factory, const Vector2 &at, double rotation, double scale, uint32_t mask, uint64_t source_id, bool gun_mask, const Variant &custom_data) const;
	void forget();
};

} // namespace BlastBullets2D

// The accessors of the Combat group: `hits` holds the values,
// combat/hit_payload_properties2d.inc lists the plain ones.
#define HIT_PAYLOAD_DECLARATIONS2D()                                                  \
	TypedArray<BulletStatus2D> get_hit_statuses() const { return hits.hit_statuses; } \
	void set_hit_statuses(const TypedArray<BulletStatus2D> &value);                   \
	Ref<BulletExplosion2D> get_explosion() const;                                     \
	void set_explosion(const Ref<BulletExplosion2D> &value);                          \
	int64_t get_explosion_triggers() const { return hits.explosion_triggers; }        \
	void set_explosion_triggers(int64_t value);

#define HIT_PAYLOAD_ACCESSORS2D(Class, known_triggers)                                     \
	void Class::set_hit_statuses(const TypedArray<BulletStatus2D> &value) {                \
		const TypedArray<BulletStatus2D> old = hits.hit_statuses; /* lets go at the end */ \
		hits.hit_statuses = value;                                                         \
		on_setting_changed(false);                                                         \
	}                                                                                      \
	Ref<BulletExplosion2D> Class::get_explosion() const { return hits.explosion; }         \
	void Class::set_explosion(const Ref<BulletExplosion2D> &value) {                       \
		const Ref<BulletExplosion2D> old = hits.explosion;                                 \
		if (assign_if_changed2d(hits.explosion, value)) {                                  \
			on_setting_changed(true);                                                      \
		}                                                                                  \
	}                                                                                      \
	void Class::set_explosion_triggers(int64_t value) {                                    \
		if ((value & ~int64_t(known_triggers)) != 0) {                                     \
			reject_property2d<Class>("explosion_triggers", "holds an unknown trigger");    \
		} else if (assign_if_changed2d(hits.explosion_triggers, value)) {                  \
			on_setting_changed(false);                                                     \
		}                                                                                  \
	}
