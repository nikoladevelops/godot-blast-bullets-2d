#pragma once

#include "core/variant_enum_cast2d.hpp"
#include "data/effect_layer_data2d.hpp"
#include "look/look_burst2d.hpp"
#include <godot_cpp/classes/resource.hpp>

namespace BlastBullets2D {
using namespace godot;

// One one-shot effect a laser plays on one of its events
// (LaserData2D.effects): a spark where it hits, a flash at the muzzle when it
// fires, dust where a wall stops it, embers all along it. It is a one-shot
// EffectLayerData2D played through the factory's effect engine (the same one
// spawn_layer_effect uses), a LookBurst2D (play_burst), or both, posed at the
// event's point and turned with the beam there. Every accepted change emits `changed`.
class LaserEffectData2D : public Resource {
	GDCLASS(LaserEffectData2D, Resource)

public:
	// SERIALIZED ids, the same as LaserSoundData2D's laser triggers (On Shot
	// and On Telegraph belong to the spawner: no laser plays them).
	enum LaserEffectTrigger : int {
		LASER_EFFECT_ON_CHARGE = 2, // per beam, at its muzzle, when the laser starts charging
		LASER_EFFECT_ON_FIRE = 3, // per beam, at its muzzle, when the beams start
		LASER_EFFECT_ON_ACTIVE = 4, // every hitting tick, per beam
		LASER_EFFECT_ON_HIT = 5, // every laser_hit, at the contact
		LASER_EFFECT_ON_PIERCE_START = 6,
		LASER_EFFECT_ON_PIERCE_END = 7,
		LASER_EFFECT_ON_WALL_HIT = 8,
		LASER_EFFECT_ON_GRAZE = 9,
		LASER_EFFECT_ON_GRAZE_EXIT = 10,
		LASER_EFFECT_ON_FINISH = 11, // per beam, at its tip
		LASER_EFFECT_ON_ENDED_EARLY = 12, // per beam, at its tip
		LASER_EFFECT_ON_DESPAWN = 13, // where a bolt or curvy head left the bounds
	};
	// SERIALIZED ids.
	enum EffectPoint : int {
		AT_EVENT = 0, // where the event happened (the contact, the wall point, ...)
		AT_MUZZLE = 1, // the muzzle of the event's beam
		AT_TIP = 2, // the end of the event's beam (the head of a bolt)
		AT_BODY = 3, // anywhere along the event's beam, rolled each time
	};

	int trigger = LASER_EFFECT_ON_HIT;
	int at = AT_EVENT;
	Ref<EffectLayerData2D> effect;
	Ref<LookBurst2D> burst;
	Color burst_color = Color(1, 1, 1, 1); // white: the burst's own colors
	double burst_size = 32.0; // px: the size of the bullet it would belong to
	bool align_to_beam = true; // the effect turns with the beam at its point
	bool enabled = true;

	LaserEffectTrigger get_trigger() const { return (LaserEffectTrigger)trigger; }
	void set_trigger(LaserEffectTrigger value);
	EffectPoint get_at() const { return (EffectPoint)at; }
	void set_at(EffectPoint value);
	Ref<EffectLayerData2D> get_effect() const { return effect; }
	void set_effect(const Ref<EffectLayerData2D> &value);
	Ref<LookBurst2D> get_burst() const { return burst; }
	void set_burst(const Ref<LookBurst2D> &value);
	double get_burst_size() const { return burst_size; }
	Color get_burst_color() const { return burst_color; }
	void set_burst_color(const Color &value);
	void set_burst_size(double value);
	bool get_align_to_beam() const { return align_to_beam; }
	void set_align_to_beam(bool value);
	bool get_enabled() const { return enabled; }
	void set_enabled(bool value);

	void _validate_property(PropertyInfo &property) const;

protected:
	static void _bind_methods();
};

} // namespace BlastBullets2D

BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserEffectData2D::LaserEffectTrigger);
BLAST_VARIANT_ENUM_CAST(BlastBullets2D::LaserEffectData2D::EffectPoint);
