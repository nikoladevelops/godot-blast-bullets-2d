#pragma once

// Private to the bullet_spawner2d*.cpp translation units: the (pointer, id)
// snapshot every live-control leg walks (bullet_spawner2d_live.cpp,
// bullet_spawner2d_emitter.cpp). Never include from anywhere else.
//
// A leg arms or releases the user Resources of the volleys this spawner owns
// (zones, sound entries, the flock, the split chain, the emitter timing).
// Dropping the last Ref destroys such a resource, and a script resource's
// NOTIFICATION_PREDELETE is user code that may free this spawner mid-leg
// (proven under AddressSanitizer); re-arming a volley also replaces the config
// a script handed it (emitter_set / split_set_data), whose Ref to the resource
// is then the last one. User code is reached from inside those calls, so the
// volley pointer is validated through ObjectDB before every touch and the
// spawner is re-checked after every callback.
//
// Functions are `static inline` (one private copy per TU, no ODR coupling, no
// unused-function warnings), like pattern_spawner2d_internal.hpp.

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "godot_cpp/core/object.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {

// Every factory this spawner may own volleys in (it fired into one and was
// pointed at another with set_bullet_factory): the ones in the tree plus its
// own, like LaserSpawner2D::collect_owned and the orphan policy at PREDELETE.
// No user code runs here.
static inline std::vector<BulletFactory2D *> owner_factories2d(BulletFactory2D *own) {
	std::vector<BulletFactory2D *> factories;
	for (BulletFactory2D *factory : BulletFactory2D::factories_in_tree) {
		if (factory != nullptr && !factory->get_is_tearing_down()) {
			factories.push_back(factory);
		}
	}
	if (own != nullptr && !own->get_is_tearing_down() && std::find(factories.begin(), factories.end(), own) == factories.end()) {
		factories.push_back(own);
	}
	return factories;
}

// The same list as (pointer, id) pairs, for a loop whose calls run user code
// (a clear's signals, a pickup conversion): read a factory only through
// live_factory2d().
struct OwnerFactory2D {
	BulletFactory2D *factory;
	uint64_t id;
};

static inline std::vector<OwnerFactory2D> snapshot_owner_factories2d(BulletFactory2D *own) {
	std::vector<OwnerFactory2D> out;
	for (BulletFactory2D *factory : owner_factories2d(own)) {
		out.push_back({ factory, (uint64_t)factory->get_instance_id() });
	}
	return out;
}

static inline BulletFactory2D *live_factory2d(const OwnerFactory2D &entry) {
	if (ObjectDB::get_instance(ObjectID(entry.id)) != (Object *)entry.factory || entry.factory->is_queued_for_deletion() || entry.factory->get_is_tearing_down()) {
		return nullptr;
	}
	return entry.factory;
}

// One owned volley with its id, captured before any user code runs.
struct OwnedVolley2D {
	BulletVolley2D *volley;
	uint64_t id;
};

// Every volley this spawner owns (live or parked, never pooled) in every
// factory it may have fired into, as (pointer, id) pairs: read the pointer
// only through still_owned2d().
static inline std::vector<OwnedVolley2D> snapshot_owned2d(BulletFactory2D *own, uint64_t owner_id) {
	std::vector<OwnedVolley2D> out;
	std::vector<BulletVolley2D *> owned;
	for (BulletFactory2D *factory : owner_factories2d(own)) {
		factory->collect_volleys_owned_by(owner_id, owned);
		for (BulletVolley2D *volley : owned) {
			out.push_back({ volley, volley->get_instance_id() });
		}
	}
	return out;
}

// The snapshot entry, while it is still this spawner's and not pooled: the
// only way a leg gets a volley pointer back after user code ran inside it.
static inline BulletVolley2D *still_owned2d(const OwnedVolley2D &entry, uint64_t owner_id) {
	if (ObjectDB::get_instance(ObjectID(entry.id)) != entry.volley) {
		return nullptr;
	}
	BulletVolley2D *volley = entry.volley;
	if (volley->owner_spawner_id != owner_id || volley->is_pooled() || volley->is_queued_for_deletion()) {
		return nullptr;
	}
	return volley;
}

} // namespace BlastBullets2D
