// BulletSpawner2D live control: what a spawner changes on the bullets it
// already fired. apply_to_live_volleys re-applies whole groups (homing,
// graze, sound, flocking, splitting) as they stand now; home_live_volleys_to,
// aim_live_volleys_at and the live speed calls steer them directly.
// Every call walks the volleys this spawner owns (live or parked, never
// pooled) through a snapshot of (pointer, id) pairs, re-validated before
// each touch: homing signals run user code that may free anything.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "bullet_spawner/spawner_live_helpers2d.hpp"
#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/user_code_scope2d.hpp"

#include <unordered_set>

using namespace godot;

namespace BlastBullets2D {

int BulletSpawner2D::apply_to_live_volleys(BitField<LiveVolleyGroup> groups) {
	if (get_bullet_factory() == nullptr) {
		return 0;
	}
	std::unordered_set<uint64_t> changed;
	// Every leg drops user Resources (a script PREDELETE may free this
	// spawner): a leg stops at once when that happens, and so does the
	// sequence (the next leg would read the freed spawner).
	const uint64_t self_id = get_instance_id();
	auto gone = [&]() { return user_code_freed2d(this, self_id); };
	if (groups.has_flag(LIVE_GRAZE)) {
		graze_live_volleys(changed);
		if (gone()) {
			return (int)changed.size();
		}
	}
	if (groups.has_flag(LIVE_SOUND)) {
		sound_live_volleys(changed);
		if (gone()) {
			return (int)changed.size();
		}
	}
	if (groups.has_flag(LIVE_FLOCK)) {
		flock_live_volleys(changed);
		if (gone()) {
			return (int)changed.size();
		}
	}
	if (groups.has_flag(LIVE_CLASH)) {
		clash_live_volleys(changed);
		if (gone()) {
			return (int)changed.size();
		}
	}
	if (groups.has_flag(LIVE_SPLIT)) {
		split_live_volleys(changed);
		if (gone()) {
			return (int)changed.size();
		}
	}
	if (groups.has_flag(LIVE_EMITTER)) {
		emitter_live_volleys(changed);
		if (gone()) {
			return (int)changed.size();
		}
	}
	// Last: arming homing emits homing_targets_resolved and
	// volley_homing_configured (user code).
	if (groups.has_flag(LIVE_HOMING)) {
		homing_live_volleys(changed);
	}
	return (int)changed.size();
}

// The legs below arm or release user Resources (zones, sounds, the flock, the
// split data). Dropping the last Ref destroys it, and a script resource's
// PREDELETE handler is user code that may free this spawner mid-leg (proven
// under AddressSanitizer: sound_live_volleys once read sound_volume_db after
// such a callback freed it). Each leg walks the (pointer, id) snapshot of
// spawner_live_helpers2d.hpp, re-validates the entry AND the spawner after
// every callback, and leaves at the first mismatch - the same discipline as
// emitter_live_volleys (bullet_spawner2d_emitter.cpp) and homing_live_volleys
// below.

void BulletSpawner2D::graze_live_volleys(std::unordered_set<uint64_t> &r_changed) {
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	bool any = false;
	const Array zones = graze_enabled ? spawner_graze_zones(any) : Array();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		if (!any) {
			if (volley->graze_zone_slots > 0) {
				volley->graze_release();
				r_changed.insert(entry.id);
				if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
					return;
				}
			}
		} else if (!volley->graze_armed_with(zones, graze_detector_shared())) {
			// A fresh graze state: the rings re-arm.
			volley->graze_arm_from_spawner(zones, graze_detector_shared());
			r_changed.insert(entry.id);
			if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
				return;
			}
		}
	}
}

void BulletSpawner2D::sound_live_volleys(std::unordered_set<uint64_t> &r_changed) {
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	bool any = false;
	const Array entries = sound_enabled ? spawner_sound_entries(any) : Array();
	const std::shared_ptr<GrazeDetector2D> detector = any ? sound_detector_ref() : nullptr;
	// Read once, before any callback: a sound_release() may drop the last Ref
	// of a script sound resource whose PREDELETE frees this spawner.
	const float volume = (float)sound_volume_db;
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		if (!any) {
			if (!volley->sound_effects.empty()) {
				volley->sound_release();
				r_changed.insert(entry.id);
				if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
					return;
				}
			}
		} else if (!volley->sound_armed_with(entries, detector, volume)) {
			volley->sound_arm_from_spawner(entries, detector, volume);
			r_changed.insert(entry.id);
			if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
				return;
			}
		}
	}
}

void BulletSpawner2D::flock_live_volleys(std::unordered_set<uint64_t> &r_changed) {
	BulletFactory2D *factory = get_bullet_factory();
	// Off reaches flying bullets through the shared config already.
	if (factory == nullptr || !flock_enabled) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		if (volley->flock_config == nullptr || volley->flock_config != flock_shared) {
			apply_volley_flock(volley);
			r_changed.insert(entry.id);
			if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
				return;
			}
		}
	}
}

void BulletSpawner2D::apply_volley_clash(BulletVolley2D *volley) {
	if (volley == nullptr) {
		return;
	}
	const std::shared_ptr<ClashConfig2D> config = clash_config_for_shot();
	if (config != nullptr) {
		volley->clash_set_config(config);
	}
}

void BulletSpawner2D::clash_live_volleys(std::unordered_set<uint64_t> &r_changed) {
	BulletFactory2D *factory = get_bullet_factory();
	// Off and edits reach flying bullets through the shared config already:
	// this arms what was fired while clashes were off (or taken over).
	if (factory == nullptr || clash_config_for_shot() == nullptr) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		if (volley->clash_config != clash_shared) {
			apply_volley_clash(volley);
			r_changed.insert(entry.id);
			if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
				return;
			}
		}
	}
}

void BulletSpawner2D::split_live_volleys(std::unordered_set<uint64_t> &r_changed) {
	BulletFactory2D *factory = get_bullet_factory();
	// Off reaches flying bullets through the shared config already.
	if (factory == nullptr || !split_enabled || split_data.is_null() || spawn_data.is_null()) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	// Children copy the spawn data like a fresh shot's (the spawner-owned copy).
	const Ref<BulletVolleyData2D> child_source = cached_volley_template.is_valid() && cached_spawn_data_id == spawn_data->get_instance_id() ? cached_volley_template : spawn_data;
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		if (split_shared == nullptr || volley->split_config != split_shared) {
			apply_volley_split(volley, child_source);
			r_changed.insert(entry.id);
			if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
				return;
			}
		}
	}
}

void BulletSpawner2D::homing_live_volleys(std::unordered_set<uint64_t> &r_changed) {
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr || volley->is_homing_following()) {
			continue; // a script's homing_follow owns its targets
		}
		if (!homing_enabled) {
			// Off: the volleys stop chasing (queues and orbits cleared), parked
			// ones too (a wake would resume the chase), and leave the
			// retarget list: turned on again, they are armed again.
			const bool waiting = volley->homing_wake_owner_id != 0;
			volley->homing_wake_owner_id = 0;
			volley_tracker.untrack((int64_t)entry.id);
			if (waiting || volley->shared_homing_deque_check_has_homing_targets() || volley_has_own_homing_targets(volley)) {
				clear_volley_homing(volley);
				r_changed.insert(entry.id);
			}
			continue;
		}
		if (volley_tracker.contains((int64_t)entry.id) || volley->homing_wake_owner_id == self_id) {
			continue; // armed alike: a homing shot (or adopted) already tracked
		}
		if (!volley->is_active) {
			// Parked: frozen bullets take no targets. Armed when it wakes
			// (arm_homing_after_wake), like a fresh shot.
			volley->homing_wake_owner_id = self_id;
			r_changed.insert(entry.id);
			continue;
		}
		apply_volley_homing_and_orbiting(volley);
		r_changed.insert(entry.id);
		if (user_code_freed2d(this, self_id) || shot_owner_dying()) {
			return; // a homing handler freed this spawner
		}
	}
}

void BulletSpawner2D::arm_homing_after_wake(BulletVolley2D *volley) {
	// The volley just woke (BulletVolley2D::enable_bullet): still this
	// spawner's, homing still on, not armed meanwhile, and no script's
	// homing_follow owns its targets.
	if (volley == nullptr || !homing_enabled || volley->owner_spawner_id != get_instance_id() || !volley->is_active || volley->is_homing_following() || volley_tracker.contains((int64_t)volley->get_instance_id())) {
		return;
	}
	apply_volley_homing_and_orbiting(volley);
}

bool BulletSpawner2D::volley_has_own_homing_targets(BulletVolley2D *volley) {
	const int count = volley->get_amount_bullets();
	for (int b = 0; b < count; ++b) {
		if (volley->bullet_check_has_homing_targets(b)) {
			return true;
		}
	}
	return false;
}

void BulletSpawner2D::clear_volley_homing(BulletVolley2D *volley) {
	// Engine clears keep every counter exact; orbit is stopped with the same
	// per-bullet guard the retarget path uses (disable warns when already off).
	volley->shared_homing_deque_clear_homing_targets();
	volley->all_bullets_clear_homing_targets();
	const int bullet_count = volley->get_amount_bullets();
	for (int b = 0; b < bullet_count; ++b) {
		if (volley->bullet_is_orbiting_enabled(b)) {
			volley->bullet_disable_orbiting(b);
		}
	}
}

int BulletSpawner2D::home_live_volleys_to(const Variant &target) {
	// What to chase: a node, a point, the nearest member of a group per
	// bullet, or the mouse (null).
	Node2D *node = nullptr;
	Vector2 point;
	StringName group;
	const Variant::Type type = target.get_type();
	bool ok = true;
	if (type == Variant::NIL) {
		// The mouse.
	} else if (type == Variant::OBJECT) {
		node = live_object2d<Node2D>(target);
		ok = node != nullptr && node->is_inside_tree() && !node->is_queued_for_deletion() && node->get_global_position().is_finite();
	} else if (type == Variant::VECTOR2) {
		point = target;
		ok = point.is_finite();
	} else if (type == Variant::STRING_NAME || type == Variant::STRING) {
		group = target;
		ok = !group.is_empty();
	} else {
		ok = false;
	}
	if (!ok) {
		UtilityFunctions::push_error(String(get_class()) + "::home_live_volleys_to: target must be a Node2D in the tree, a finite Vector2, a group name or null (the mouse), nothing changed.");
		return 0;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr || !is_inside_tree()) {
		return 0;
	}
	// Group members, filtered like every node target (never the spawner).
	std::vector<std::pair<Node2D *, Vector2>> members;
	if (!group.is_empty()) {
		const World2D *world = target_world();
		const TypedArray<Node> nodes = get_tree()->get_nodes_in_group(group);
		for (int i = 0; i < nodes.size(); ++i) {
			Node2D *member = Object::cast_to<Node2D>((Object *)nodes[i]);
			Vector2 position;
			if (member != nullptr && member != this && target_node_usable2d(member, world, position)) {
				members.push_back({ member, position });
			}
		}
	}
	const uint64_t self_id = get_instance_id();
	const uint64_t node_id = node != nullptr ? node->get_instance_id() : 0;
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	int done = 0;
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr || (node != nullptr && ObjectDB::get_instance(ObjectID(node_id)) != node)) {
			continue;
		}
		// The steering of the Homing group (bullets fired without homing turn too).
		// An explicit order: it ends a script's homing_follow (whose next pick
		// would undo it).
		volley->stop_homing_follow();
		apply_steering_to_volley(volley);
		volley->shared_homing_deque_clear_homing_targets();
		volley->all_bullets_clear_homing_targets();
		if (node != nullptr) {
			volley->shared_homing_deque_replace_homing_targets_with_new_target(node);
		} else if (type == Variant::VECTOR2) {
			volley->shared_homing_deque_push_back_global_position_target(point);
		} else if (!group.is_empty()) {
			const int count = volley->get_amount_bullets();
			for (int b = 0; b < count && !members.empty(); ++b) {
				if (!volley->is_bullet_status_enabled(b)) {
					continue;
				}
				const Vector2 at = volley->get_bullet_transform(b).get_origin();
				size_t best = 0;
				real_t best_d = members[0].second.distance_squared_to(at);
				for (size_t m = 1; m < members.size(); ++m) {
					const real_t d = members[m].second.distance_squared_to(at);
					if (d < best_d) {
						best_d = d;
						best = m;
					}
				}
				volley->bullet_replace_homing_targets_with_new_target(b, members[best].first);
			}
		} else {
			volley->shared_homing_deque_push_back_mouse_position_target();
		}
		track_live_volley(volley);
		++done;
	}
	return done;
}

int BulletSpawner2D::aim_live_volleys_at(const Vector2 &position) {
	if (!position.is_finite()) {
		UtilityFunctions::push_error(String(get_class()) + "::aim_live_volleys_at: position must be finite, nothing changed.");
		return 0;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return 0;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	int done = 0;
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		// A direction curve keeps its bullets (one warning): only volleys the
		// write reaches count as changed.
		const bool writable = volley->any_bullet_direction_writable();
		volley->all_bullets_set_direction_towards_position(position);
		done += writable ? 1 : 0;
	}
	return done;
}

int BulletSpawner2D::turn_live_volleys(double radians) {
	if (!is_finite_real2d(radians)) {
		UtilityFunctions::push_error(String(get_class()) + "::turn_live_volleys: radians must be finite, nothing changed.");
		return 0;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return 0;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	int done = 0;
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		volley->all_bullets_turn((real_t)radians);
		++done;
	}
	return done;
}

int BulletSpawner2D::set_live_volleys_speed(double speed) {
	if (!is_finite_real2d(speed)) {
		UtilityFunctions::push_error(String(get_class()) + "::set_live_volleys_speed: speed must be finite, nothing changed.");
		return 0;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return 0;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	int done = 0;
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		const bool writable = volley->any_bullet_speed_writable(); // a speed curve keeps its own
		volley->all_bullets_set_speed((real_t)speed);
		done += writable ? 1 : 0;
	}
	return done;
}

int BulletSpawner2D::scale_live_volleys_speed(double factor) {
	if (!is_finite_real2d(factor) || factor < 0.0) {
		UtilityFunctions::push_error(String(get_class()) + "::scale_live_volleys_speed: factor must be finite and >= 0, nothing changed.");
		return 0;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return 0;
	}
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	std::vector<real_t> factors;
	int done = 0;
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		// Speed, top speed and acceleration together (the shot's speed roll).
		factors.assign((size_t)volley->get_amount_bullets(), (real_t)factor);
		volley->apply_speed_factors(factors.data(), (int)factors.size());
		++done;
	}
	return done;
}

int BulletSpawner2D::override_live_volleys_velocity(const Vector2 &new_velocity) {
	if (!new_velocity.is_finite()) {
		UtilityFunctions::push_error("BulletSpawner2D::override_live_volleys_velocity: velocity must be finite.");
		return 0;
	}
	BulletFactory2D *factory = get_bullet_factory();
	if (factory == nullptr) {
		return 0;
	}
	// Every volley this spawner owns (homing or not). Engine-owned semantics:
	// a speed curve overrides direct velocity (the engine warns and no-ops),
	// so this visibly works only for curve-free volleys.
	const uint64_t self_id = get_instance_id();
	const std::vector<OwnedVolley2D> owned = snapshot_owned2d(factory, self_id);
	int done = 0;
	for (const OwnedVolley2D &entry : owned) {
		BulletVolley2D *volley = still_owned2d(entry, self_id);
		if (volley == nullptr) {
			continue;
		}
		const bool writable = volley->any_bullet_speed_writable(); // a speed curve keeps its own
		volley->all_bullets_set_velocity(new_velocity);
		done += writable ? 1 : 0;
	}
	return done;
}

} // namespace BlastBullets2D
