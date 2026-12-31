// Bullets to pickups: the conversion engine behind every scope (every volley,
// a spawner's volleys, one volley, a circle, a rect). Order matters for
// safety: validate everything (a bad call converts nothing), snapshot the
// sources (read-only), spawn the pickup volleys, and only then take the
// sources out (under the busy latch, like clear_active_bullets), so a
// refused spawn never costs a bullet.

#include "bullet_spawner/bullet_spawner2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/point_distance2d.hpp"
#include "core/transform_math2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"
#include "patterns/pattern_inputs2d.hpp"

#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/world2d.hpp>

#include <algorithm>
#include <cstdint>

using namespace godot;

namespace BlastBullets2D {

struct BulletFactory2D::PickupTarget {
	enum Kind { MOUSE,
		POSITION,
		NODE,
		GROUP };
	Kind kind = MOUSE;
	Vector2 position;
	// Instance ids, never raw pointers: user code (attachment callbacks of the
	// pickup scene) runs between resolving the target and using it.
	uint64_t node_id = 0;
	struct Member {
		uint64_t id = 0;
		Vector2 position;
	};
	std::vector<Member> members; // GROUP: usable members and their positions at the call
};

// What the pickup volleys of one call start from, one row per pickup. The
// settings are read when the batch is made: the spawns run user code (pickup
// attachments) that may edit the pickup data.
struct BulletFactory2D::PickupBatch {
	const BulletVolley2D::PickupFlight flight;
	const real_t scale;
	const double scale_lo;
	const double scale_hi;
	const bool scale_random;
	const double turn_lo;
	const double turn_hi;
	const bool turn_random;
	const double keep;
	const double scatter_lo;
	const double scatter_hi;
	const bool scatter;
	const Vector2 drift;
	const bool waits_for_target;
	std::vector<Transform2D> poses;
	std::vector<BulletVolley2D::PickupSeed> seeds;
	std::vector<Ref<Resource>> custom; // empty, or one per pickup
	uint64_t time_scale_owner = 0;

	PickupBatch(const BulletPickupData2D &pickup, size_t count) :
			flight{ pickup.merge_group, pickup.magnet_delay_sec, pickup.magnet_acceleration, pickup.magnet_max_speed, pickup.motion_mode, pickup.collect_on_collision },
			scale((real_t)pickup.scale_multiplier),
			scale_lo(Math::min(pickup.scale_random_min, pickup.scale_random_max)),
			scale_hi(Math::max(pickup.scale_random_min, pickup.scale_random_max)),
			scale_random(pickup.scale_random_min != 1.0 || pickup.scale_random_max != 1.0),
			turn_lo(Math::min(pickup.rotation_random_min_degrees, pickup.rotation_random_max_degrees)),
			turn_hi(Math::max(pickup.rotation_random_min_degrees, pickup.rotation_random_max_degrees)),
			turn_random(pickup.rotation_random_min_degrees != 0.0 || pickup.rotation_random_max_degrees != 0.0),
			keep(flight.mode == BulletPickupData2D::MOTION_BURST_AND_MAGNET ? pickup.initial_velocity_scale : 1.0),
			scatter_lo(Math::min(pickup.scatter_speed_min, pickup.scatter_speed_max)),
			scatter_hi(Math::max(pickup.scatter_speed_min, pickup.scatter_speed_max)),
			scatter(flight.mode == BulletPickupData2D::MOTION_BURST_AND_MAGNET && (pickup.scatter_speed_max > 0.0 || pickup.scatter_speed_min > 0.0)),
			drift(pickup.drift_velocity),
			waits_for_target(pickup.magnet_radius > 0.0) {
		poses.reserve(count);
		seeds.reserve(count);
	}

	// One pickup in the place of a bullet with this pose and motion.
	void add(const Transform2D &source_pose, const Vector2 &velocity, real_t max_speed, real_t acceleration) {
		Transform2D pose = source_pose;
		real_t pose_scale = scale;
		if (scale_random) {
			pose_scale *= (real_t)(scale_lo + (scale_hi - scale_lo) * UtilityFunctions::randf());
		}
		pose.columns[0] *= pose_scale;
		pose.columns[1] *= pose_scale;
		if (turn_random) {
			pose = pose * Transform2D((real_t)Math::deg_to_rad(turn_lo + (turn_hi - turn_lo) * UtilityFunctions::randf()), Vector2());
		}
		// Huge scale settings can overflow float32 into infinity or a
		// singular basis, which the physics server must never see: such a
		// pose falls back to the bullet's own.
		if (!transform_is_spawnable2d(pose)) { // a tiny scale too (the spawn refuses it)
			pose = source_pose;
		}
		poses.push_back(pose);
		BulletVolley2D::PickupSeed seed;
		seed.velocity = velocity * (real_t)keep;
		if (scatter) {
			const double speed = scatter_lo + (scatter_hi - scatter_lo) * UtilityFunctions::randf();
			const double angle = Math::TAU * UtilityFunctions::randf();
			seed.velocity += Vector2((real_t)(Math::cos(angle) * speed), (real_t)(Math::sin(angle) * speed));
		}
		seed.max_speed = max_speed;
		seed.acceleration = acceleration;
		seeds.push_back(seed);
	}
};

// One conversion or merge at a time: user code inside it (attachment
// callbacks, `combine`) may start no other one on the same pickups, and may
// free the factory.
struct BulletFactory2D::PickupRun {
	bool &flag;
	const LifeWatch &watch;
	PickupRun(bool &p_flag, const LifeWatch &p_watch) :
			flag(p_flag), watch(p_watch) { flag = true; }
	~PickupRun() {
		if (!watch.died()) {
			flag = false;
		}
	}
};

namespace {

struct SourceRecord {
	BulletVolley2D *volley = nullptr;
	uint64_t id = 0;
	std::vector<int> indexes;
	// The bullets' collision epochs at the snapshot: user code that runs
	// during the conversion may recycle an index, and a recycled bullet must
	// not be taken out in the old one's place.
	std::vector<uint64_t> epochs;
};

void fail(const String &fn, const String &text) {
	UtilityFunctions::push_error(fn + text);
}

} // namespace

// `tail` ends every error: what the call did not do.
bool BulletFactory2D::resolve_pickup_target(const String &fn, const char *tail, const Variant &target, PickupTarget &out) const {
	const Ref<World2D> world = get_world_2d();
	switch (target.get_type()) {
		case Variant::NIL:
			out.kind = PickupTarget::MOUSE;
			return true;
		case Variant::VECTOR2: {
			const Vector2 p = target;
			if (!Math::is_finite(p.x) || !Math::is_finite(p.y)) {
				fail(fn, String(": target position must be finite") + tail);
				return false;
			}
			out.kind = PickupTarget::POSITION;
			out.position = p;
			return true;
		}
		case Variant::OBJECT: {
			Node2D *node = live_object2d<Node2D>(target);
			if (node == nullptr) {
				break;
			}
			if (!node->is_inside_tree()) {
				fail(fn, String(": target node is not inside the scene tree") + tail);
				return false;
			}
			Vector2 position;
			if (!target_node_usable2d(node, world.ptr(), position)) {
				fail(fn, String(": target node cannot be used (it must be a live Node2D of this factory's world and not part of a BulletFactory2D)") + tail);
				return false;
			}
			out.kind = PickupTarget::NODE;
			out.node_id = node->get_instance_id();
			out.position = position;
			return true;
		}
		case Variant::STRING:
		case Variant::STRING_NAME: {
			const StringName group = StringName(String(target));
			SceneTree *tree = is_inside_tree() ? get_tree() : nullptr;
			if (tree != nullptr && !group.is_empty()) {
				const TypedArray<Node> nodes = tree->get_nodes_in_group(group);
				for (int64_t i = 0; i < nodes.size(); ++i) {
					Node2D *node = Object::cast_to<Node2D>((Object *)nodes[i]);
					Vector2 position;
					if (node != nullptr && target_node_usable2d(node, world.ptr(), position)) {
						out.members.push_back({ node->get_instance_id(), position });
					}
				}
			}
			if (out.members.empty()) {
				fail(fn, String(": group \"") + String(group) + String("\" has no usable Node2D member") + tail);
				return false;
			}
			out.kind = PickupTarget::GROUP;
			return true;
		}
		default:
			break;
	}
	fail(fn, String(": target must be a Node2D, a Vector2, a group name or null (the mouse)") + tail);
	return false;
}

// The pickup volleys of a batch, one per pattern-limit chunk, flying to
// `target`. Returns how many pickups they hold; user code runs inside (the
// caller checks `watch` before it touches the factory again).
size_t BulletFactory2D::spawn_pickup_batch(const Ref<BulletPickupData2D> &pickup, const PickupBatch &batch, const PickupTarget &target, const LifeWatch &watch, Array &r_volleys) {
	const Ref<BulletVolleyData2D> data = pickup->volley_data();
	const size_t total = batch.poses.size();
	const size_t limit = (size_t)Math::max(1, pattern_max_bullets());
	size_t spawned = 0;
	while (spawned < total) {
		const size_t count = Math::min(limit, total - spawned);
		BulletVolley2D *volley = spawn_volley_span(data, batch.poses.data() + spawned, (int)count, batch.drift, 0);
		if (watch.died()) {
			return spawned;
		}
		if (volley == nullptr) {
			break; // the spawn already said why; what spawned stays, the rest of the sources stay too
		}
		volley->seed_pickups(pickup, batch.flight, batch.waits_for_target, batch.seeds.data() + spawned, (int)count);
		volley->pickup_time_scale_owner_id = batch.time_scale_owner;
		if (!batch.custom.empty()) {
			for (size_t k = 0; k < count; ++k) {
				if (batch.custom[spawned + k].is_valid()) {
					volley->bullet_set_custom_data((int)k, batch.custom[spawned + k]);
				}
			}
		}
		// Resolve the target again NOW: the spawn above ran user code that may
		// have freed it. A target that is gone leaves the pickups drifting.
		switch (target.kind) {
			case PickupTarget::MOUSE:
				volley->shared_homing_deque_push_back_mouse_position_target();
				break;
			case PickupTarget::POSITION:
				volley->shared_homing_deque_replace_homing_targets_with_new_target(Variant(target.position));
				break;
			case PickupTarget::NODE: {
				Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(target.node_id)));
				if (node != nullptr && !node->is_queued_for_deletion()) {
					volley->shared_homing_deque_replace_homing_targets_with_new_target(Variant(node));
				}
				break;
			}
			case PickupTarget::GROUP: {
				// The members that are still alive, once per chunk (no user code
				// runs between this and the pushes below).
				std::vector<std::pair<Node2D *, Vector2>> alive;
				alive.reserve(target.members.size());
				for (const PickupTarget::Member &member : target.members) {
					Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(member.id)));
					if (node != nullptr && !node->is_queued_for_deletion()) {
						alive.emplace_back(node, member.position);
					}
				}
				if (!alive.empty()) {
					for (size_t k = 0; k < count; ++k) {
						// Nearest member to this bullet at conversion time.
						const Vector2 at = batch.poses[spawned + k].columns[2];
						Node2D *best = nullptr;
						double best_distance = 0.0;
						for (const auto &member : alive) {
							const double d = squared_distance2d(at, member.second);
							if (best == nullptr || d < best_distance) {
								best = member.first;
								best_distance = d;
							}
						}
						volley->bullet_homing_push_back_homing_target((int)k, Variant(best));
					}
				}
				break;
			}
		}
		r_volleys.push_back(volley);
		spawned += count;
	}
	return spawned;
}

Array BulletFactory2D::convert_to_pickups_impl(const char *function_name, const Ref<BulletPickupData2D> &pickup, const Variant &target, const PickupSelection &selection, int *r_converted) {
	const String fn(function_name);
	Array result;
	if (pickup.is_null()) {
		fail(fn, ": pickup must be a BulletPickupData2D, nothing converted.");
		return result;
	}
	if (is_factory_busy) {
		fail(fn, ": BulletFactory2D is busy (a sweep is running). Convert after it, e.g. from the next frame (convert_all_bullets_to_pickups_deferred queues it), nothing converted.");
		return result;
	}
	if (!is_ready || is_tearing_down) {
		fail(fn, ": BulletFactory2D is not ready or is being freed, nothing converted.");
		return result;
	}
	// Attachment callbacks of the new pickups run user code in the middle of
	// the spawn phase; a conversion started from there would convert the same
	// sources a second time.
	if (pickup_conversion_running) {
		fail(fn, ": a conversion is already running (started from user code inside it), nothing converted.");
		return result;
	}
	// User code runs inside (attachment callbacks of the spawns and of the
	// disables): it may free this factory, so the scope and every step after
	// user code test the watch first.
	const LifeWatch watch = watch_life();
	const PickupRun running(pickup_conversion_running, watch);
	PickupTarget resolved;
	if (!resolve_pickup_target(fn, ", nothing converted.", target, resolved)) {
		return result;
	}

	// ---- 1. Snapshot the sources (read-only). ----------------------------------------------
	std::vector<SourceRecord> sources;
	auto take = [&](BulletVolley2D *volley, const std::vector<int> &indexes) {
		if (!indexes.empty()) {
			SourceRecord record;
			record.volley = volley;
			record.id = volley->get_instance_id();
			record.indexes = indexes;
			volley->collect_bullet_epochs(indexes, record.epochs);
			sources.push_back(std::move(record));
		}
	};
	auto eligible = [&](BulletVolley2D *volley) {
		return volley != nullptr && volley->is_active && !volley->is_queued_for_deletion() && !volley->is_pickup_volley() && ObjectDB::get_instance(ObjectID(volley->get_instance_id())) == volley;
	};
	if (selection.kind == PickupSelection::VOLLEY) {
		BulletVolley2D *volley = selection.volley;
		if (eligible(volley)) {
			std::vector<int> picked;
			if (selection.indexes != nullptr && selection.indexes->size() > 0) {
				for (int64_t k = 0; k < selection.indexes->size(); ++k) {
					const int i = (*selection.indexes)[k];
					if (volley->all_bullets_enabled_set.contains(i) && std::find(picked.begin(), picked.end(), i) == picked.end()) {
						picked.push_back(i);
					}
				}
			} else {
				picked = volley->all_bullets_enabled_set.get_active_indexes();
			}
			take(volley, picked);
		}
	} else if (selection.kind == PickupSelection::PICKED) {
		for (const std::pair<BulletVolley2D *, std::vector<int>> &entry : selection.picked) {
			if (eligible(entry.first)) {
				take(entry.first, entry.second);
			}
		}
	} else {
		Rect2 normalized = selection.rect.abs();
		for (BulletVolley2D *volley : living_volleys.in_order()) {
			if (!eligible(volley) || !can_hit(selection.can_hit_mask, volley->get_collision_mask())) {
				continue;
			}
			if (selection.kind == PickupSelection::OWNER && volley->owner_spawner_id != selection.owner_spawner_id) {
				continue;
			}
			std::vector<int> picked;
			if (selection.kind == PickupSelection::CIRCLE) {
				volley->collect_indexes_in_circle(selection.center, selection.radius, picked);
			} else if (selection.kind == PickupSelection::RECT) {
				volley->collect_indexes_in_rect(normalized, picked);
			} else {
				picked = volley->all_bullets_enabled_set.get_active_indexes();
			}
			take(volley, picked);
		}
	}
	size_t total = 0;
	for (const SourceRecord &record : sources) {
		total += record.indexes.size();
	}
	if (total == 0) {
		return result; // nothing to convert is not an error
	}

	// Flatten: pose, motion seed, custom data per bullet, in source order.
	PickupBatch batch(*pickup.ptr(), total);
	const bool inherit_custom = pickup->inherit_custom_data;
	const bool fire_clear_effects = pickup->fire_clear_effects;
	// Every source volley belongs to the same spawner? Then a pickup that
	// follows its source's time scale knows which one.
	const uint64_t common_owner = sources.front().volley->owner_spawner_id;
	bool owners_differ = false;
	for (const SourceRecord &record : sources) {
		BulletVolley2D *volley = record.volley;
		if (volley->owner_spawner_id != common_owner) {
			owners_differ = true;
		}
		for (const int i : record.indexes) {
			const Transform2D pose = volley->full_grown2d(volley->all_cached_instance_transforms[i]); // full size, even while growing in
			batch.add(pose, volley->all_cached_velocity[i], volley->all_cached_max_speed[i], volley->all_cached_acceleration[i]);
			if (inherit_custom) {
				batch.custom.push_back(volley->bullet_get_custom_data(i));
			}
		}
	}
	batch.time_scale_owner = (pickup->follow_source_time_scale && !owners_differ) ? common_owner : 0;

	// ---- 2. Spawn the pickup volleys. ------------------------------------------------------
	const size_t spawned = spawn_pickup_batch(pickup, batch, resolved, watch, result);
	if (watch.died()) {
		return result;
	}
	if (r_converted != nullptr) {
		*r_converted = (int)spawned;
	}
	if (spawned == 0) {
		return result;
	}

	// ---- 3. Take the converted sources out (busy latch: callbacks cannot spawn). --------------
	const bool saved_busy = is_factory_busy;
	is_factory_busy = true;
	size_t budget = spawned;
	for (SourceRecord &record : sources) {
		if (budget == 0) {
			break;
		}
		if (record.indexes.size() > budget) {
			record.indexes.resize(budget);
			record.epochs.resize(budget);
		}
		budget -= record.indexes.size();
		if (ObjectDB::get_instance(ObjectID(record.id)) != record.volley || !record.volley->is_active) {
			continue; // freed by an earlier callback
		}
		record.volley->disable_bullets_bulk(record.indexes, fire_clear_effects ? (int)EFFECT_ON_CLEAR : -1, &record.epochs, -1, false, "pickup");
		if (watch.died()) {
			return result;
		}
	}
	is_factory_busy = saved_busy;

	// ---- 4. Tell the game (the latch is down: handlers may spawn and convert). ----------------
	pickup_conversion_running = false;
	if (!is_tearing_down) {
		note_user_code();
		emit_on2d(this, "bullets_converted", (int64_t)spawned, result);
	}
	return result;
}

Array BulletFactory2D::convert_all_bullets_to_pickups(const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask) {
	const char *fn = "BulletFactory2D.convert_all_bullets_to_pickups";
	if (!can_hit_mask_valid(fn, can_hit_mask, ", nothing converted.")) {
		return Array();
	}
	PickupSelection selection;
	selection.can_hit_mask = can_hit_mask;
	return convert_to_pickups_impl(fn, pickup, target, selection);
}

Array BulletFactory2D::convert_bullets_in_circle_to_pickups(const Vector2 &center, real_t radius, const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask) {
	const char *fn = "BulletFactory2D.convert_bullets_in_circle_to_pickups";
	if (!Math::is_finite(center.x) || !Math::is_finite(center.y) || !Math::is_finite(radius) || radius < 0.0) {
		UtilityFunctions::push_error(String(fn) + ": center must be finite and radius a finite number >= 0, nothing converted.");
		return Array();
	}
	if (!can_hit_mask_valid(fn, can_hit_mask, ", nothing converted.")) {
		return Array();
	}
	PickupSelection selection;
	selection.kind = PickupSelection::CIRCLE;
	selection.center = center;
	selection.radius = radius;
	selection.can_hit_mask = can_hit_mask;
	return convert_to_pickups_impl(fn, pickup, target, selection);
}

Array BulletFactory2D::convert_bullets_in_rect_to_pickups(const Rect2 &rect, const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask) {
	const char *fn = "BulletFactory2D.convert_bullets_in_rect_to_pickups";
	if (!Math::is_finite(rect.position.x) || !Math::is_finite(rect.position.y) || !Math::is_finite(rect.size.x) || !Math::is_finite(rect.size.y)) {
		UtilityFunctions::push_error(String(fn) + ": rect must be finite, nothing converted.");
		return Array();
	}
	if (!can_hit_mask_valid(fn, can_hit_mask, ", nothing converted.")) {
		return Array();
	}
	PickupSelection selection;
	selection.kind = PickupSelection::RECT;
	selection.rect = rect;
	selection.can_hit_mask = can_hit_mask;
	return convert_to_pickups_impl(fn, pickup, target, selection);
}

Array BulletFactory2D::spawn_pickups(const Ref<BulletPickupData2D> &pickup, const TypedArray<Transform2D> &transforms, const Variant &target, const Vector2 &velocity) {
	const String fn("BulletFactory2D.spawn_pickups");
	Array result;
	if (pickup.is_null()) {
		fail(fn, ": pickup must be a BulletPickupData2D, nothing spawned.");
		return result;
	}
	if (is_factory_busy) {
		fail(fn, ": BulletFactory2D is busy (a sweep is running). Spawn after it, e.g. from the next frame (spawn_pickups_deferred queues it), nothing spawned.");
		return result;
	}
	if (!is_ready || is_tearing_down) {
		fail(fn, ": BulletFactory2D is not ready or is being freed, nothing spawned.");
		return result;
	}
	if (!Math::is_finite(velocity.x) || !Math::is_finite(velocity.y)) {
		fail(fn, ": velocity must be finite, nothing spawned.");
		return result;
	}
	PickupTarget resolved;
	if (!resolve_pickup_target(fn, ", nothing spawned.", target, resolved)) {
		return result;
	}
	const int64_t count = transforms.size();
	for (int64_t i = 0; i < count; ++i) {
		if (!transform_is_spawnable2d(transforms[i])) {
			fail(fn, String(": transforms[") + String::num_int64(i) + String("] cannot be spawned (it must be finite and not flattened to zero size), nothing spawned."));
			return result;
		}
	}
	if (count == 0) {
		return result; // an enemy without coins is not an error
	}
	PickupBatch batch(*pickup.ptr(), (size_t)count);
	for (int64_t i = 0; i < count; ++i) {
		batch.add(transforms[i], velocity, 0.0f, 0.0f);
	}
	const LifeWatch watch = watch_life();
	spawn_pickup_batch(pickup, batch, resolved, watch, result);
	return result;
}

// ---- Pickups that lie around ---------------------------------------------------------

namespace {

bool lies_in_group(const BulletVolley2D *volley, const StringName &merge_group) {
	return volley->is_active && !volley->is_queued_for_deletion() && volley->is_pickup_volley() && !volley->pickup_magnet_started && (merge_group.is_empty() || volley->pickup_flight.merge_group == merge_group);
}

bool is_number(const Variant &value) {
	return value.get_type() == Variant::INT || value.get_type() == Variant::FLOAT;
}

// Whole numbers stay whole as long as an int can hold them.
Variant add_numbers(const Variant &a, const Variant &b) {
	if (a.get_type() == Variant::INT && b.get_type() == Variant::INT) {
		const int64_t x = a;
		const int64_t y = b;
		if (y >= 0 ? x <= INT64_MAX - y : x >= INT64_MIN - y) {
			return x + y;
		}
	}
	return (double)a + (double)b;
}

struct LyingPickup {
	BulletVolley2D *volley = nullptr;
	uint64_t id = 0;
	int index = 0;
	uint64_t epoch = 0;
	size_t order = 0;
	double distance = 0.0; // squared, to the target
	Variant value;
};

uint64_t epoch_of(const LyingPickup &one) {
	std::vector<uint64_t> epochs;
	one.volley->collect_bullet_epochs({ one.index }, epochs);
	return epochs.front();
}

} // namespace

int BulletFactory2D::get_lying_pickup_count(const StringName &merge_group) const {
	int count = 0;
	for (const BulletVolley2D *volley : living_volleys.in_order()) {
		if (!lies_in_group(volley, merge_group)) {
			continue;
		}
		for (const int i : volley->all_bullets_enabled_set.get_active_indexes()) {
			count += volley->pickup_lies(i) ? 1 : 0;
		}
	}
	return count;
}

TypedArray<Dictionary> BulletFactory2D::get_lying_pickups_in_circle(const Vector2 &center, real_t radius, const StringName &merge_group) const {
	TypedArray<Dictionary> out;
	if (!Math::is_finite(center.x) || !Math::is_finite(center.y) || !Math::is_finite(radius) || radius < 0.0) {
		UtilityFunctions::push_error("get_lying_pickups_in_circle: center must be finite and radius a finite number >= 0.");
		return out;
	}
	std::vector<int> found;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!lies_in_group(volley, merge_group)) {
			continue;
		}
		found.clear();
		volley->collect_indexes_in_circle(center, radius, found);
		PackedInt32Array indexes;
		PackedVector2Array positions;
		for (const int i : found) {
			if (volley->pickup_lies(i)) {
				indexes.push_back(i);
				positions.push_back(volley->all_cached_instance_transforms[i].columns[2]);
			}
		}
		if (!indexes.is_empty()) {
			Dictionary entry; // the form of get_bullets_in_circle
			entry["volley"] = volley;
			entry["bullet_indexes"] = indexes;
			entry["positions"] = positions;
			out.push_back(entry);
		}
	}
	return out;
}

// Like a conversion: check everything, look (read-only), add the values up,
// spawn the big one, and only then take the small ones out.
BulletVolley2D *BulletFactory2D::merge_lying_pickups(const StringName &merge_group, int64_t most, const Ref<BulletPickupData2D> &into, const Variant &target, int64_t room, const Callable &combine) {
	const String fn("BulletFactory2D.merge_lying_pickups");
	const char *refusal = nullptr;
	if (merge_group.is_empty()) {
		refusal = ": merge_group must not be empty, nothing merged.";
	} else if (most < 1) {
		refusal = ": most must be >= 1, nothing merged.";
	} else if (room < 0 || room >= most) {
		refusal = ": room must be between 0 and most - 1, nothing merged.";
	} else if (into.is_null()) {
		refusal = ": into must be a BulletPickupData2D, nothing merged.";
	} else if (!combine.is_null() && !combine.is_valid()) {
		refusal = ": combine is not a function that can be called (its object is gone?), nothing merged.";
	} else if (is_factory_busy) {
		refusal = ": BulletFactory2D is busy (a sweep is running). Merge after it, e.g. from the next frame, nothing merged.";
	} else if (!is_ready || is_tearing_down) {
		refusal = ": BulletFactory2D is not ready or is being freed, nothing merged.";
	} else if (pickup_conversion_running) {
		refusal = ": a conversion is already running (started from user code inside it), nothing merged.";
	}
	if (refusal != nullptr) {
		fail(fn, refusal);
		return nullptr;
	}
	PickupTarget resolved;
	if (!resolve_pickup_target(fn, ", nothing merged.", target, resolved)) {
		return nullptr;
	}

	// ---- 1. Who lies here, and who of them can be added up. ---------------------------------
	const bool adds_numbers = combine.is_null();
	const Vector2 middle = resolved.kind == PickupTarget::MOUSE ? get_global_mouse_position() : resolved.position;
	std::vector<LyingPickup> lying;
	int64_t apart = 0;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!lies_in_group(volley, merge_group)) {
			continue;
		}
		const bool fits = !adds_numbers || is_number(volley->pickup_data->value);
		for (const int i : volley->all_bullets_enabled_set.get_active_indexes()) {
			if (!volley->pickup_lies(i)) {
				continue;
			}
			if (!fits) {
				++apart;
				continue;
			}
			const Vector2 at = volley->all_cached_instance_transforms[i].columns[2];
			LyingPickup one;
			one.volley = volley;
			one.index = i;
			one.order = lying.size();
			if (resolved.kind == PickupTarget::GROUP) {
				one.distance = squared_distance2d(at, resolved.members.front().position);
				for (const PickupTarget::Member &member : resolved.members) {
					one.distance = Math::min(one.distance, squared_distance2d(at, member.position));
				}
			} else {
				one.distance = squared_distance2d(at, middle);
			}
			lying.push_back(one);
		}
	}
	if ((int64_t)lying.size() <= most) {
		if (lying.empty() && apart > most) {
			fail(fn, String(": no value in group \"") + String(merge_group) + String("\" is a number. Pass combine, a function (a, b) that returns both as one value, nothing merged."));
		}
		return nullptr;
	}
	// The farthest first, the first dropped first among equals. At least two:
	// one more than `most` lies here.
	const size_t count = lying.size() - (size_t)(most - room) + 1;
	std::partial_sort(lying.begin(), lying.begin() + (std::ptrdiff_t)count, lying.end(), [](const LyingPickup &a, const LyingPickup &b) {
		return a.distance != b.distance ? a.distance > b.distance : a.order < b.order;
	});
	lying.resize(count);
	for (LyingPickup &one : lying) {
		one.id = one.volley->get_instance_id();
		one.epoch = epoch_of(one);
		one.value = one.volley->pickup_data->value;
	}
	const LyingPickup &nearest = lying.back();
	const Transform2D place(0.0f, nearest.volley->all_cached_instance_transforms[nearest.index].columns[2]);
	const uint64_t common_owner = nearest.volley->pickup_time_scale_owner_id;
	const bool same_owner = std::all_of(lying.begin(), lying.end(), [&](const LyingPickup &one) { return one.volley->pickup_time_scale_owner_id == common_owner; });

	// ---- 2. Their value. `combine` is user code: whatever it does, no value is lost. ---------
	const LifeWatch watch = watch_life();
	const PickupRun running(pickup_conversion_running, watch);
	Variant sum = lying.front().value;
	for (size_t k = 1; k < count; ++k) {
		if (adds_numbers) {
			sum = add_numbers(sum, lying[k].value);
			continue;
		}
		Array both;
		both.push_back(sum);
		both.push_back(lying[k].value);
		note_user_code();
		run_user_code2d([&]() { sum = combine.callv(both); });
		if (watch.died()) {
			return nullptr;
		}
		if (sum.get_type() == Variant::NIL) {
			fail(fn, ": combine must return the two values as one, not null, nothing merged.");
			return nullptr;
		}
	}
	Ref<BulletPickupData2D> big;
	run_user_code2d([&]() { big = into->duplicate(); }); // the _init of a script on it
	if (watch.died()) {
		return nullptr;
	}
	if (big.is_null()) {
		fail(fn, ": into cannot be copied, nothing merged.");
		return nullptr;
	}
	big->set_value(sum);
	big->set_merge_group(merge_group);
	big->set_collect_callback(into->collect_callback); // runtime only: duplicate() forgets it
	for (const LyingPickup &one : lying) {
		if (ObjectDB::get_instance(ObjectID(one.id)) != one.volley || !lies_in_group(one.volley, merge_group) || !one.volley->all_bullets_enabled_set.contains(one.index) || epoch_of(one) != one.epoch) {
			fail(fn, ": pickups left while combine ran, nothing merged.");
			return nullptr;
		}
	}

	// ---- 3. Spawn the big one, then take the small ones out. ---------------------------------
	PickupBatch batch(*big.ptr(), 1);
	batch.add(place, Vector2(), 0.0f, 0.0f);
	batch.time_scale_owner = same_owner && big->follow_source_time_scale ? common_owner : 0;
	const bool fire_clear_effects = big->fire_clear_effects;
	Array volleys;
	if (spawn_pickup_batch(big, batch, resolved, watch, volleys) == 0 || watch.died()) {
		return nullptr;
	}
	const uint64_t big_id = Object::cast_to<BulletVolley2D>(volleys[0])->get_instance_id();
	std::sort(lying.begin(), lying.end(), [](const LyingPickup &a, const LyingPickup &b) { return a.order < b.order; });
	const bool saved_busy = is_factory_busy;
	is_factory_busy = true;
	std::vector<int> indexes;
	std::vector<uint64_t> epochs;
	for (size_t from = 0; from < count;) {
		BulletVolley2D *volley = lying[from].volley;
		const uint64_t id = lying[from].id;
		indexes.clear();
		epochs.clear();
		for (; from < count && lying[from].id == id; ++from) {
			indexes.push_back(lying[from].index);
			epochs.push_back(lying[from].epoch);
		}
		if (ObjectDB::get_instance(ObjectID(id)) != volley || !volley->is_active) {
			continue; // freed by an earlier callback
		}
		volley->disable_bullets_bulk(indexes, fire_clear_effects ? (int)EFFECT_ON_CLEAR : -1, &epochs, -1, false, "pickup");
		if (watch.died()) {
			return nullptr;
		}
	}
	is_factory_busy = saved_busy;
	return Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(big_id)));
}

void BulletFactory2D::spawn_pickups_deferred(const Ref<BulletPickupData2D> &pickup, const TypedArray<Transform2D> &transforms, const Variant &target, const Vector2 &velocity) {
	if (is_tearing_down) {
		UtilityFunctions::push_error("spawn_pickups_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	const TypedArray<Transform2D> places = transforms.duplicate(); // the caller may go on filling its list
	queue_structural_call([this, pickup, places, target, velocity]() { spawn_pickups(pickup, places, target, velocity); });
}

void BulletFactory2D::convert_all_bullets_to_pickups_deferred(const Ref<BulletPickupData2D> &pickup, const Variant &target, int64_t can_hit_mask) {
	if (is_tearing_down) {
		UtilityFunctions::push_error("convert_all_bullets_to_pickups_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	if (!can_hit_mask_valid("convert_all_bullets_to_pickups_deferred", can_hit_mask, ", nothing queued.")) {
		return;
	}
	queue_structural_call([this, pickup, target, can_hit_mask]() { convert_all_bullets_to_pickups(pickup, target, can_hit_mask); });
}

void BulletFactory2D::populate_pickup_pool(const Ref<BulletPickupData2D> &pickup, int bullet_count, int instance_count) {
	if (reject_when_iterating("populate_pickup_pool")) {
		return;
	}
	if (pickup.is_null()) {
		UtilityFunctions::push_error("BulletFactory2D.populate_pickup_pool: pickup must be a BulletPickupData2D, nothing populated.");
		return;
	}
	if (bullet_count < 1 || bullet_count > pattern_max_bullets()) {
		UtilityFunctions::push_error(String("BulletFactory2D.populate_pickup_pool: bullet_count must be between 1 and ") + String::num_int64(pattern_max_bullets()) + String(", nothing populated."));
		return;
	}
	if (instance_count < 1 || instance_count > pattern_max_bullets()) {
		UtilityFunctions::push_error(String("BulletFactory2D.populate_pickup_pool: instance_count must be between 1 and ") + String::num_int64(pattern_max_bullets()) + String(", nothing populated."));
		return;
	}
	// A pooled volley of this key needs spawn data that carries the transforms.
	Ref<BulletVolleyData2D> data;
	run_user_code2d([&]() { data = pickup->volley_data()->duplicate(); });
	TypedArray<Transform2D> transforms;
	transforms.resize(bullet_count);
	for (int i = 0; i < bullet_count; ++i) {
		transforms[i] = Transform2D();
	}
	data->set_transforms(transforms);
	populate_bullets_pool(debug_expected_pool_key(data), data, instance_count);
}

void BulletFactory2D::populate_pickup_pool_deferred(const Ref<BulletPickupData2D> &pickup, int bullet_count, int instance_count) {
	if (is_tearing_down) {
		UtilityFunctions::push_error("populate_pickup_pool_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	queue_structural_call([this, pickup, bullet_count, instance_count]() { populate_pickup_pool(pickup, bullet_count, instance_count); });
}

} // namespace BlastBullets2D
