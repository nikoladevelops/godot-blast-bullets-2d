#pragma once

#include "core/variant_enum_cast2d.hpp"
#include "escort/escort_settings2d.hpp"

#include <godot_cpp/classes/resource.hpp>

namespace BlastBullets2D {

// How bullets escort other bullets: they keep their places around a flying
// leader, spin, breathe and turn with it, break away to circle or dive at a
// target they come near, come back, and scatter when the leader ends.
//
// An escort is an ordinary bullet of its own volley (hits, look, homing,
// emitter, splits, sounds, graze). BulletSpawner2D.escorts_* gives every bullet
// of a spawner escorts fired by another spawner, whose pattern is their
// places; BulletSpawner2D.shoot_escorts and BulletVolley2D.escort_bullets do it
// from a script. The settings are read live, also by bullets in flight.
class BulletEscort2D : public Resource {
	GDCLASS(BulletEscort2D, Resource)

public:
	// Serialized: never renumber.
	enum Facing : int {
		FACING_ALONG_MOTION = 0,
		FACING_OUTWARD = 1,
		FACING_INWARD = 2,
		FACING_LIKE_LEADER = 3,
		FACING_KEEP = 4,
	};
	enum WhenLeaderEnds : int {
		LEADER_END_FLY_ON = 0,
		LEADER_END_SCATTER = 1,
		LEADER_END_STAY = 2,
		LEADER_END_WITH_IT = 3,
	};
	enum HuntStyle : int {
		HUNT_CIRCLE = 0,
		HUNT_DIVE = 1,
	};

	// BulletVolley2D.bullet_get_escort_phase().
	enum BulletPhase : int {
		PHASE_NONE = ESCORT_PHASE_NONE,
		PHASE_RIDING = ESCORT_PHASE_RIDING,
		PHASE_JOINING = ESCORT_PHASE_JOINING,
		PHASE_HUNTING = ESCORT_PHASE_HUNTING,
		PHASE_STAYING = ESCORT_PHASE_STAYING,
	};

	StringName get_hunt_group() const { return settings.hunt_group; }
	void set_hunt_group(const StringName &value);

#define PROPERTY_FIELD(name) settings.name
#define PROPERTY_TABLE "escort/escort_properties2d.inc"
#include "core/property_table_declarations2d.inc"
#undef PROPERTY_TABLE
#undef PROPERTY_FIELD

	const EscortSettings2D &get_settings() const { return settings; }

protected:
	static void _bind_methods();
	void _validate_property(PropertyInfo &property) const;

private:
	EscortSettings2D settings;

	void on_setting_changed(bool gates);
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletEscort2D::Facing);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletEscort2D::WhenLeaderEnds);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletEscort2D::HuntStyle);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::BulletEscort2D::BulletPhase);
