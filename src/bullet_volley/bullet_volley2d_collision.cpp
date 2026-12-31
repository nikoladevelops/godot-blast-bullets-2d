// Physics: the volley's area and shared shape, collision layer/mask/monitorable,
// the area callbacks (area_entered_func/body_entered_func), dedup, paused-overlap
// park/replay, the per-tick drain (handle_bullet_collision) and hit counts.
// Bounce decisions live in bullet_volley2d_bounce.cpp.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "combat/bullet_hurtbox2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/physics_flush2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/signal_route2d.hpp"
#include "core/structural_gate2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "debugger/bullet_marks2d.hpp"
#include "debugger/hitbox_outline2d.hpp"

#include <godot_cpp/classes/area2d.hpp>

#include <algorithm>
#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

uint64_t BulletVolley2D::collision_dedup_key(int bullet_index, int64_t instance_id, uint64_t epoch) {
	uint64_t h = 14695981039346656037ull;
	const uint32_t a = (uint32_t)bullet_index;
	for (int i = 0; i < 4; ++i) {
		h ^= (uint64_t)((a >> (i * 8)) & 0xFFu);
		h *= 1099511628211ull;
	}
	const uint64_t b = (uint64_t)instance_id;
	for (int i = 0; i < 8; ++i) {
		h ^= (b >> (i * 8)) & 0xFFull;
		h *= 1099511628211ull;
	}
	// The epoch separates slot lives: marks from a window that never drained
	// (a paused factory skips every drain, and the replay runs before the
	// next one) must not gate the entry a disable/wake started afterwards.
	for (int i = 0; i < 8; ++i) {
		h ^= (epoch >> (i * 8)) & 0xFFull;
		h *= 1099511628211ull;
	}
	return h == 0 ? 1 : h;
}

void BulletVolley2D::clear_collision_dedup_keys() {
	// A cold window must not pin a huge table from a one-off spike: when
	// almost nothing was queued, drop back to 64 slots. A hot window
	// keeps its capacity so a sustained spike does not regrow+rehash on
	// every drain.
	const size_t table_size = collision_dedup_slots.size();
	if (table_size > 1024 && (size_t)collision_dedup_slot_used * 16 < table_size) {
		collision_dedup_slots.assign(64, 0);
		collision_dedup_slot_mask = 63;
		collision_dedup_slot_used = 0;
		return;
	}
	for (uint64_t &slot : collision_dedup_slots) {
		slot = 0;
	}
	collision_dedup_slot_used = 0;
}

void BulletVolley2D::set_collision_dedup_by_object(bool value) {
	if (collision_dedup_by_object == value) {
		return;
	}
	collision_dedup_by_object = value;
	// Keys from the old mode must not gate the new one (or vice versa).
	clear_collision_dedup_keys();
}

bool BulletVolley2D::read_queued_target_velocity(int64_t entered_instance_id, uint64_t self_id, Vector2 &out_velocity, bool &out_valid) {
	// Cached once (same rationale as the bounce drain below).
	const StringName *names[3] = {
		&CachedStringNames2D::get().linear_velocity,
		&CachedStringNames2D::get().velocity,
		// AnimatableBody2D platforms expose neither of the first two: their
		// motion lives in constant_linear_velocity (with sync_to_physics).
		// Without it a ramming crusher reads as standing still.
		&CachedStringNames2D::get().constant_linear_velocity,
	};
	out_velocity = Vector2(0, 0);
	out_valid = false;
	bool survived = true;
	// This runs inside the physics server's query flush (this area's own
	// monitor callback, or the resume replay): a free of this volley from the
	// getter would delete the area while the server still iterates it. The
	// guard refuses that free; it finishes with queue_free() after.
	guarded_user_call2d(this, emit_guard, [&]() {
		for (const StringName *name : names) {
			// Looked up again before every read: a script _get may free it.
			Object *hit_target = ObjectDB::get_instance(entered_instance_id);
			if (hit_target == nullptr) {
				return;
			}
			const Variant v = hit_target->get(*name);
			if (!survived_user_code(self_id)) {
				survived = false;
				return;
			}
			if (v.get_type() == Variant::VECTOR2) {
				const Vector2 vel = (Vector2)v;
				if (vel.is_finite()) {
					out_velocity = vel;
					out_valid = true;
				}
				return;
			}
		}
	});
	return survived && survived_user_code(self_id) && !is_queued_for_deletion();
}

void BulletVolley2D::read_queued_target_pose(int64_t entered_instance_id, Vector2 &out_position, bool &out_valid) {
	out_position = Vector2(0, 0);
	out_valid = false;
	Object *hit_target = ObjectDB::get_instance(entered_instance_id);
	if (hit_target == nullptr) {
		return;
	}
	Node2D *target_n2d = Object::cast_to<Node2D>(hit_target);
	if (target_n2d == nullptr) {
		return;
	}
	const Vector2 pos = target_n2d->get_global_position();
	if (!pos.is_finite()) {
		return;
	}
	out_position = pos;
	out_valid = true;
}

_ALWAYS_INLINE_ void BulletVolley2D::park_paused_overlap(PhysicsServer2D::AreaBodyStatus status, int64_t target_id, int target_shape, int bullet_index, CollisionType type) {
	if (bullet_index < 0 || bullet_index >= amount_bullets) {
		return;
	}
	if (status == PhysicsServer2D::AREA_BODY_REMOVED) {
		paused_overlaps.remove(bullet_index, target_id, (int)type, target_shape);
	} else if (status == PhysicsServer2D::AREA_BODY_ADDED) {
		paused_overlaps.add(bullet_index, target_id, (int)type, collision_epoch_for_bullet(bullet_index), target_shape);
	}
}

int BulletVolley2D::replay_paused_overlaps() {
	int queued = 0;
	const std::vector<PausedOverlaps2D::Entry> pending = paused_overlaps.take();
	const uint64_t self_id = get_instance_id();
	for (const PausedOverlaps2D::Entry &p : pending) {
		if (p.bullet_index < 0 || p.bullet_index >= amount_bullets || !all_bullets_enabled_set.contains(p.bullet_index)) {
			continue;
		}
		if (p.epoch != collision_epoch_for_bullet(p.bullet_index)) {
			continue;
		}
		if (collision_dedup_by_object && collision_already_queued(p.bullet_index, p.target_id)) {
			continue;
		}
		BulletCollisionData2D record(p.bullet_index, p.target_id, (CollisionType)p.type);
		record.queue_bullet_epoch = p.epoch;
		if (p.snapshot) {
			// A record queued before the pause keeps its queue-time motion (a
			// target that changed velocity during the pause must not flip it).
			record.queue_target_velocity = p.velocity;
			record.queue_target_velocity_valid = p.velocity_valid;
			record.queue_target_position = p.position;
			record.queue_target_position_valid = p.position_valid;
			record.queue_physics_frame = p.physics_frame;
		} else if (wants_queued_target_motion()) {
			if (!read_queued_target_velocity(p.target_id, self_id, record.queue_target_velocity, record.queue_target_velocity_valid)) {
				return queued; // a target getter freed this volley or the factory
			}
			if (!all_bullets_enabled_set.contains(p.bullet_index) || collision_epoch_for_bullet(p.bullet_index) != p.epoch) {
				continue; // the getter disabled, cleared or pooled the bullet
			}
			read_queued_target_pose(p.target_id, record.queue_target_position, record.queue_target_position_valid);
			record.queue_physics_frame = Engine::get_singleton()->get_physics_frames();
		}
		// Marked only with the record it guards (a getter above may have taken
		// the bullet out: a key without a record would swallow a later real hit).
		if (collision_dedup_by_object) {
			mark_collision_queued(p.bullet_index, p.target_id);
		}
		// Shape mode: every shape pair (or parked record) counts separately.
		const int copies = p.replays(collision_dedup_by_object);
		for (int c = 0; c < copies; ++c) {
			all_collided_bullets.push_back(record);
			++queued;
		}
	}
	return queued;
}

void BulletVolley2D::area_entered_func(PhysicsServer2D::AreaBodyStatus status, RID entered_rid, int64_t entered_instance_id, int entered_shape_index, int bullet_shape_index) {
	server_overlap_changed(CollisionType::AREA, status, entered_rid, entered_instance_id, entered_shape_index, bullet_shape_index);
}

void BulletVolley2D::body_entered_func(PhysicsServer2D::AreaBodyStatus status, RID entered_rid, int64_t entered_instance_id, int entered_shape_index, int bullet_shape_index) {
	server_overlap_changed(CollisionType::BODY, status, entered_rid, entered_instance_id, entered_shape_index, bullet_shape_index);
}

void BulletVolley2D::server_overlap_changed(CollisionType type, PhysicsServer2D::AreaBodyStatus status, const RID &target, int64_t target_id, int target_shape, int bullet_index) {
	if (!factory_alive()) {
		return; // a volley outliving its factory (detached at its teardown) records nothing
	}
	if (continuous_collision) {
		target_stops.note_overlap(bullet_index, (uint64_t)target_id, status == PhysicsServer2D::AREA_BODY_ADDED);
	}
	if (bullet_factory != nullptr) {
		CollisionCull2D &cull = bullet_factory->collision_cull;
		if (status != PhysicsServer2D::AREA_BODY_ADDED) {
			cull.note_parted(*this, bullet_index, target, target_shape);
		} else if (cull.is_known(*this, bullet_index, target, target_shape)) {
			return; // collision culling reported it already, a step ago
		}
	}
	if (status == PhysicsServer2D::AREA_BODY_ADDED && target_stops.is_own(bullet_index, (uint64_t)target_id, target_shape)) {
		return; // a bullet that stopped at it counted the hit already
	}
	note_overlap(type, status, target_id, target_shape, bullet_index);
}

bool BulletVolley2D::is_reported_target(Object *target, const RID &target_rid) const {
	const Area2D *target_area = Object::cast_to<Area2D>(target);
	if (target_area != nullptr) {
		return target_area->is_monitorable();
	}
	// Godot's broadphase never pairs what rests with what rests: a static body
	// meets a volley's area only while that one is monitorable.
	return monitorable || physics_server->body_get_mode(target_rid) != PhysicsServer2D::BODY_MODE_STATIC;
}

void BulletVolley2D::note_late_overlap(CollisionType type, int64_t target_id, int target_shape, int bullet_index) {
	if (target_stops.is_own(bullet_index, (uint64_t)target_id, target_shape)) {
		return;
	}
	note_overlap(type, PhysicsServer2D::AREA_BODY_ADDED, target_id, target_shape, bullet_index);
}

void BulletVolley2D::note_overlap(CollisionType type, PhysicsServer2D::AreaBodyStatus status, int64_t target_id, int target_shape, int bullet_index) {
	if (status == PhysicsServer2D::AREA_BODY_ADDED) {
		target_stops.note_report(bullet_index, (uint64_t)target_id, target_shape);
		if (continuous_collision || target_stops.has_new()) {
			target_stops.note_fresh_report(bullet_index, (uint64_t)target_id);
		}
	}
	// Paused factory stops draining (no _physics_process) but the physics
	// server keeps firing: park (deduplicated, no cap) instead of queueing.
	if (bullet_factory != nullptr && bullet_factory->is_bullet_processing_paused()) {
		park_paused_overlap(status, target_id, target_shape, bullet_index, type);
		return;
	}
	if (status != PhysicsServer2D::AREA_BODY_ADDED) {
		return;
	}
	// A bullet taken out earlier in this physics flush keeps its shape
	// until the flush ends (core/physics_flush2d.hpp): it hits nothing.
	if (bullet_index < 0 || bullet_index >= amount_bullets || !all_bullets_enabled_set.contains(bullet_index)) {
		return;
	}
	// Object-level dedup: a multi-shape target (or body+area pair on one
	// node) queues one record per shape for a single overlap. Default
	// collapses to one logical hit per (bullet, target) per drain window;
	// shape-level opt-out preserves legacy behavior. An O(1) hash lookup: at
	// 10k bullets a scan over the records was ~50M comparisons per frame.
	if (collision_dedup_by_object && collision_already_queued(bullet_index, target_id)) {
		return;
	}
	BulletCollisionData2D record(bullet_index, target_id, type);
	record.queue_bullet_epoch = collision_epoch_for_bullet(bullet_index);
	// Target motion only feeds the bounce math: skip the property
	// lookups (up to 3 Object::get per record, which can run user
	// _get) on volleys that never bounce.
	if (wants_queued_target_motion()) {
		if (!read_queued_target_velocity(target_id, get_instance_id(), record.queue_target_velocity, record.queue_target_velocity_valid)) {
			return; // a target getter freed this volley or the factory
		}
		if (!all_bullets_enabled_set.contains(bullet_index) || collision_epoch_for_bullet(bullet_index) != record.queue_bullet_epoch) {
			return; // the getter disabled, cleared or pooled the bullet
		}
		read_queued_target_pose(target_id, record.queue_target_position, record.queue_target_position_valid);
		record.queue_physics_frame = Engine::get_singleton()->get_physics_frames();
		if (!all_bullets_enabled_set.contains(bullet_index) || collision_epoch_for_bullet(bullet_index) != record.queue_bullet_epoch) {
			return; // the pose getter disabled, cleared or pooled the bullet: never mark this record
		}
	}
	// Marked only with the record it guards: a target getter above may have
	// taken the bullet out, and a key without a record would swallow the
	// bullet's later real entry (an empty drain never clears the keys).
	if (collision_dedup_by_object) {
		mark_collision_queued(bullet_index, target_id);
	}
	all_collided_bullets.push_back(record);
}

void BulletVolley2D::set_bullet_max_collision_count(int value) {
	if (value < 0) {
		UtilityFunctions::push_error("set_bullet_max_collision_count: value must be >= 0 (0 = infinite collisions). Keeping previous value.");
		return;
	}
	bullet_max_collision_count = value;
	// Lowering the max must not leave stored counts above it (count > max
	// would stay observable until the next hit). Clamp live counts down,
	// mirroring set_bullet(s)_collision_count. max == 0 means infinite.
	if (value > 0) {
		for (auto &count : bullets_current_collision_count) {
			if (count >= value) {
				count = value - 1;
			}
			if (count < 0) {
				count = 0;
			}
		}
	}
}

TypedArray<int> BulletVolley2D::get_bullets_current_collision_count() const {
	TypedArray<int> arr;

	for (auto &collision_count : bullets_current_collision_count) {
		arr.push_back(collision_count);
	}

	return arr;
}

void BulletVolley2D::seed_bullets_current_collision_count(const TypedArray<int> &arr, bool tile_short_arrays) {
	int arr_size = arr.size();

	if (arr_size <= 0) {
		bullets_current_collision_count.clear();
		bullets_current_collision_count.resize(amount_bullets, 0);
		return;
	}
	if (arr_size < amount_bullets && !tile_short_arrays) {
		WarnOnce2D::warn(warn_data_id, 1u, arr_size, amount_bullets, "BulletVolley2D: bullets_current_collision_count size (" + String::num_int64(arr_size) + ") != bullets (" + String::num_int64(amount_bullets) + "); uncovered bullets start at 0" + String(" (check tile_bullets_current_collision_count to wrap, or provide one entry per bullet)."));
	}

	bullets_current_collision_count.clear();
	bullets_current_collision_count.reserve(amount_bullets);

	// Same clamp as enable_bullet()/set_bullet_collision_count(): at/above max
	// leaves exactly one hit remaining (max - 1), never a pinned kill.
	// Strict: slot i reads entry i. With the tile checkbox, wraps (i % size).
	for (int i = 0; i < amount_bullets; ++i) {
		const int src = tile_short_arrays ? (i % arr_size) : i;
		// The whole 64-bit GDScript int: an int32 cast wrapped 2^32 + 1 to 1.
		const int64_t collision_count = (src >= 0 && src < arr_size) ? (int64_t)arr[src] : 0;
		if (collision_count < 0) {
			bullets_current_collision_count.push_back(0);
			continue;
		} else if (bullet_max_collision_count > 0 && collision_count >= bullet_max_collision_count) {
			bullets_current_collision_count.push_back(bullet_max_collision_count - 1);
			continue;
		}

		bullets_current_collision_count.push_back((int)Math::min(collision_count, (int64_t)INT32_MAX));
	}
}

void BulletVolley2D::mark_shape_data_applied() {
	shape_data_applied = true;
	applied_shape_type = cached_effective_shape_type;
	applied_rect_size = cached_rect_size;
	applied_circle_radius = cached_circle_radius;
	applied_capsule_radius = cached_capsule_radius;
	applied_capsule_height = cached_capsule_height;
}

void BulletVolley2D::set_up_area(const int collision_layer, const int collision_mask, bool new_monitorable, const RID &physics_space) {
	monitorable = new_monitorable;
	if (physics_server == nullptr || !area.is_valid()) {
		UtilityFunctions::push_error("set_up_area: physics server or area is not ready, bullets will not collide.");
		return;
	}
	RID space_to_use = physics_space;
	if (!space_to_use.is_valid() && bullet_factory != nullptr) {
		space_to_use = bullet_factory->physics_space;
	}
	if (!space_to_use.is_valid()) {
		UtilityFunctions::push_error("set_up_area: no valid physics space, bullets will not collide. Set BulletFactory2D physics_space first.");
		return;
	}
	// Configure everything BEFORE the area can pair with anything: a fresh
	// server area carries the default layer and mask 1, and pairs tested
	// under those defaults made a burst of new volleys stall the next
	// physics step about with the square of their bullets.
	physics_server->area_set_collision_layer(area, collision_layer);
	physics_server->area_set_collision_mask(area, collision_mask);
	shape_mask = (uint32_t)collision_mask;
	shape_layer = (uint32_t)collision_layer;
	if (area_space.is_valid()) {
		write_monitorable();
	} else {
		// Outside every space the server takes it even inside its query
		// flush, and it must: the broadphase never re-pairs a resting area
		// that turns monitorable after it joined.
		physics_server->area_set_monitorable(area, monitorable);
	}
	physics_server->area_set_area_monitor_callback(area, callable_mp_safe(this, &BulletVolley2D::area_entered_func));
	physics_server->area_set_monitor_callback(area, callable_mp_safe(this, &BulletVolley2D::body_entered_func));
	if (area_space != space_to_use) {
		// Joins the space once its shapes are posed (attach_area_to_space,
		// end of set_up_bullet_instances): never as a cluster of identity shapes.
		pending_area_space = space_to_use;
	}
}

void BulletVolley2D::move_area_to_space(const RID &space) {
	if (physics_server == nullptr || !area.is_valid() || !space.is_valid()) {
		return;
	}
	if (pending_area_space.is_valid()) {
		pending_area_space = space; // joins the new space once posed
	}
	if (area_space.is_valid() && area_space != space) {
		physics_server->area_set_space(area, space);
		area_space = space;
	}
}

void BulletVolley2D::attach_area_to_space() {
	if (!pending_area_space.is_valid() || physics_server == nullptr || !area.is_valid()) {
		return;
	}
	physics_server->area_set_space(area, pending_area_space);
	area_space = pending_area_space;
	pending_area_space = RID();
}

Transform2D BulletVolley2D::generate_collision_shape_transform_for_area(Transform2D transf, const Vector2 &collision_shape_offset, int bullet_index) {
	// The rotation of each transform
	real_t curr_bullet_rotation = transf.get_rotation();

	// Rotate collision_shape_offset based on the direction of the bullets (single cos/sin) - early out if zero (common case)
	Vector2 rotated_offset = Vector2(0, 0);
	if (collision_shape_offset != Vector2(0, 0)) {
		rotated_offset = collision_shape_offset.rotated(curr_bullet_rotation);
	}

	transf.set_origin(transf.get_origin() + rotated_offset);

	physics_server->area_set_shape_transform(area, bullet_index, transf);
	return transf;
}

void BulletVolley2D::apply_volley_shape_data() {
	if (physics_server == nullptr || !volley_shape.is_valid() || shape_data_matches_applied()) {
		return;
	}
	switch (cached_effective_shape_type) {
		case PhysicsServer2D::SHAPE_CIRCLE:
			physics_server->shape_set_data(volley_shape, cached_circle_radius);
			break;
		case PhysicsServer2D::SHAPE_CAPSULE:
			physics_server->shape_set_data(volley_shape, Vector2(cached_capsule_radius, cached_capsule_height));
			break;
		case PhysicsServer2D::SHAPE_RECTANGLE:
		default:
			physics_server->shape_set_data(volley_shape, cached_rect_size / 2);
			break;
	}
	mark_shape_data_applied();
}

void BulletVolley2D::release_volley_shape() {
	if (physics_server == nullptr) {
		return;
	}
	if (area.is_valid()) {
		// From the end, never area_clear_shapes: Godot's clear removes shape 0
		// again and again, and every removal shifts and rescans the shapes after
		// it (O(n^2): a 20000-bullet volley took ~300 ms to free). Removing the
		// last shape touches nothing else; the end state is the same.
		for (int i = physics_server->area_get_shape_count(area) - 1; i >= 0; --i) {
			physics_server->area_remove_shape(area, i);
		}
	}
	area_shape_count = 0;
	if (volley_shape.is_valid()) {
		physics_server->free_rid(volley_shape);
	}
	volley_shape = RID();
	shape_data_applied = false;
}

void BulletVolley2D::generate_physics_shapes_for_area(int amount) {
	// Fresh RID carries no data yet. The data is pushed BEFORE the shape gets
	// any owner, so the push costs nothing area-wide; each add below only
	// queues a deferred shape update (O(1)).
	shape_data_applied = false;
	if (!volley_shape.is_valid()) {
		// Type already resolved + error printed once in cache_collision_shape_typed().
		volley_shape = CollisionShapeHelper2D::create_server_shape(physics_server, cached_effective_shape_type);
	}
	apply_volley_shape_data();
	for (int i = 0; i < amount; ++i) {
		physics_server->area_add_shape(area, volley_shape);
	}
	area_shape_count = amount;
}

void BulletVolley2D::set_all_physics_shapes_enabled_for_area(bool enable) {
	if (PhysicsFlush2D::flushing()) {
		request_physics_sync();
		return;
	}
	for (int i = 0; i < amount_bullets && i < area_shape_count; ++i) {
		// Same clamp as apply_physics_sync: the server only holds
		// area_shape_count shapes; a desynced amount must not write past them.
		physics_server->area_set_shape_disabled(area, i, !enable || shape_sleeps(i));
	}
}

void BulletVolley2D::write_shape_disabled(int bullet_index, bool disabled) {
	if (PhysicsFlush2D::flushing()) {
		request_physics_sync();
		return;
	}
	if (bullet_index >= area_shape_count) {
		return; // defensive: never write a shape index the server does not hold
	}
	physics_server->area_set_shape_disabled(area, bullet_index, disabled);
}

real_t BulletVolley2D::shape_corner_radius() const {
	if (cached_effective_shape_type == PhysicsServer2D::SHAPE_RECTANGLE) {
		return cached_rect_size.length() * (real_t)0.5;
	}
	if (cached_effective_shape_type == PhysicsServer2D::SHAPE_CAPSULE) {
		return Math::max(cached_capsule_height * (real_t)0.5, cached_capsule_radius);
	}
	return cached_circle_radius;
}

real_t BulletVolley2D::shape_stretch_squared(const Transform2D &shape) {
	// A skewed basis stretches a shape by no more than both its axes together.
	const Vector2 &a = shape.columns[0];
	const Vector2 &b = shape.columns[1];
	const real_t aa = a.x * a.x + a.y * a.y;
	const real_t bb = b.x * b.x + b.y * b.y;
	const real_t ab = a.x * b.x + a.y * b.y;
	const bool square = ab * ab <= (real_t)0.0001 * aa * bb;
	return square ? MAX(aa, bb) * (real_t)1.01 : aa + bb;
}

void BulletVolley2D::measure_shape_reach() {
	real_t stretch_squared = 0.0; // the longest basis of the volley
	for (const Transform2D &shape : all_cached_shape_transforms) {
		stretch_squared = MAX(stretch_squared, shape_stretch_squared(shape));
	}
	// Spawned shrunk (scale-in): its full size.
	const double full = scale_in_active && scale_in_applied > 0.0 ? 1.0 / scale_in_applied : 1.0;
	const double reach = (double)shape_corner_radius() * Math::sqrt((double)stretch_squared) * full;
	shape_reach = Math::is_finite(reach) && reach >= 0.0 && reach < 1e30 ? (float)reach : 1e30f;
}

bool BulletVolley2D::prepare_shape_cull(CollisionCull2D::View &r_view) {
	const bool on = bullet_factory != nullptr && bullet_factory->collision_cull.is_running() && !shapes_are_sought();
	if (on) {
		if ((int)shape_asleep.size() != amount_bullets) {
			forget_all_shape_sleep();
			shape_asleep.assign((size_t)amount_bullets, 0);
		}
		if (shape_reach < 0.0f) {
			measure_shape_reach();
		}
		const CollisionCull2D::View view = bullet_factory->collision_cull.view_for(*this);
		if (view.is_set() && shape_reach <= view.max_reach) {
			r_view = view;
		}
	}
	if (!r_view.is_set() && !(on && bullet_factory->collision_cull.is_holding())) {
		wake_all_shapes();
	}
	return on;
}

void BulletVolley2D::cull_newborn_shapes() {
	forget_all_shape_sleep();
	shape_reach = -1.0f;
	if (bullet_factory != nullptr && factory_alive() && bullet_factory->get_collision_culling_enabled() && !shapes_are_sought() && (int)all_cached_shape_transforms.size() >= amount_bullets) {
		measure_shape_reach();
		CollisionCull2D::Bounds bounds;
		for (const Transform2D &shape : all_cached_shape_transforms) {
			bounds.add((float)shape.columns[2].x, (float)shape.columns[2].y);
		}
		CollisionCull2D &cull = bullet_factory->collision_cull;
		cull.note_newborn(shape_mask, bounds, shape_reach);
		// Asleep until their first tick decides, when it comes before the next
		// physics step: a cold volley's shapes otherwise enter the broadphase
		// the moment its area joins the space.
		const bool judged_first = cull.judges_before_step(*bullet_factory, *this, shape_reach);
		const CollisionCull2D::View view = judged_first ? CollisionCull2D::View() : cull.view_for_newborn(*bullet_factory, *this, bounds, shape_reach);
		if (judged_first || view.is_set()) {
			shape_asleep.assign((size_t)amount_bullets, 0);
			for (int i = 0; i < amount_bullets; ++i) {
				const Vector2 &at = all_cached_shape_transforms[i].columns[2];
				if (judged_first || view.clear_at((float)at.x, (float)at.y)) {
					put_shape_to_sleep(i);
					shape_asleep[(size_t)i] = judged_first ? SHAPE_UNBORN : SHAPE_ASLEEP;
				}
			}
			cull.note_volley(shape_mask, CollisionCull2D::Bounds(), 0.0f, shapes_asleep, 0);
		}
	}
	BulletCrowd2D::note_new_shapes(amount_bullets - shapes_asleep);
}

void BulletVolley2D::put_shape_to_sleep(int bullet_index) {
	if (bullet_index >= area_shape_count) {
		return;
	}
	shape_asleep[(size_t)bullet_index] = SHAPE_ASLEEP;
	++shapes_asleep;
	if (area_space.is_valid()) {
		write_shape_disabled(bullet_index, true);
	} else {
		// Outside every space the server takes it, inside its flush too.
		physics_server->area_set_shape_disabled(area, bullet_index, true);
	}
}

void BulletVolley2D::wake_shape(int bullet_index) {
	forget_shape_sleep(bullet_index);
	physics_server->area_set_shape_transform(area, bullet_index, all_cached_shape_transforms[bullet_index]);
	write_shape_disabled(bullet_index, false);
	BulletCrowd2D::note_new_shapes(1);
}

void BulletVolley2D::note_shape_placed(int bullet_index) {
	const Transform2D &shape = all_cached_shape_transforms[bullet_index];
	const double reach = (double)shape_corner_radius() * Math::sqrt((double)shape_stretch_squared(shape));
	if (bullet_factory == nullptr || !factory_alive() || !bullet_factory->collision_cull.note_placed(*this, shape.columns[2], reach)) {
		wake_shape(bullet_index);
	}
}

void BulletVolley2D::note_all_shapes_placed() {
	for (int i = 0; shapes_asleep > 0 && i < (int)shape_asleep.size(); ++i) {
		if (shape_asleep[(size_t)i] != 0) {
			note_shape_placed(i);
		}
	}
}

void BulletVolley2D::forget_shape_sleep(int bullet_index) {
	if (shape_sleeps(bullet_index)) {
		shape_asleep[(size_t)bullet_index] = 0;
		--shapes_asleep;
	}
}

void BulletVolley2D::forget_all_shape_sleep() {
	if (shapes_asleep > 0) {
		std::fill(shape_asleep.begin(), shape_asleep.end(), (uint8_t)0);
		shapes_asleep = 0;
	}
}

void BulletVolley2D::wake_all_shapes() {
	for (int i = 0; shapes_asleep > 0 && i < (int)shape_asleep.size(); ++i) {
		if (shape_asleep[(size_t)i] != 0) {
			wake_shape(i);
		}
	}
}

void BulletVolley2D::write_monitorable() {
	if (PhysicsFlush2D::flushing()) {
		request_physics_sync();
		return;
	}
	physics_server->area_set_monitorable(area, monitorable);
}

void BulletVolley2D::request_physics_sync() {
	// Only a live factory applies the sync: a pending flag nobody would
	// clear swallowed every later request.
	if (physics_sync_pending || bullet_factory == nullptr || !factory_alive()) {
		return;
	}
	physics_sync_pending = true;
	bullet_factory->queue_physics_sync(this);
}

void BulletVolley2D::apply_physics_sync() {
	if (!physics_sync_pending) {
		return;
	}
	physics_sync_pending = false;
	if (physics_server == nullptr || !area.is_valid()) {
		return;
	}
	for (int i = 0; i < amount_bullets && i < area_shape_count; ++i) {
		physics_server->area_set_shape_disabled(area, i, !all_bullets_enabled_set.contains(i) || shape_sleeps(i));
	}
	physics_server->area_set_monitorable(area, monitorable);
}

// The area accessors need a volley spawned through BulletFactory2D (a bare
// new() volley has no physics area): fail loud naming the caller.
bool BulletVolley2D::area_ready_or_error(const char *function_name) const {
	if (physics_server == nullptr || !area.is_valid()) {
		UtilityFunctions::push_error(String(function_name) + ": multimesh was never spawned through BulletFactory2D.");
		return false;
	}
	return true;
}

int64_t BulletVolley2D::get_collision_layer() const {
	if (!area_ready_or_error("get_collision_layer")) {
		return 0;
	}
	return (int64_t)(uint32_t)physics_server->area_get_collision_layer(area);
}

void BulletVolley2D::set_collision_layer(int new_collision_layer) {
	if (!area_ready_or_error("set_collision_layer")) {
		return;
	}
	physics_server->area_set_collision_layer(area, new_collision_layer);
	shape_layer = (uint32_t)new_collision_layer;
	if (shapes_are_sought()) {
		wake_all_shapes();
	}
}

void BulletVolley2D::set_collision_layer_from_array(const TypedArray<int> &numbers) {
	int bitmask = BulletVolleyData2D::calculate_bitmask(numbers);
	if (!area_ready_or_error("set_collision_layer_from_array")) {
		return;
	}
	physics_server->area_set_collision_layer(area, bitmask);
	shape_layer = (uint32_t)bitmask;
	if (shapes_are_sought()) {
		wake_all_shapes();
	}
}

int64_t BulletVolley2D::get_collision_mask() const {
	if (!area_ready_or_error("get_collision_mask")) {
		return 0;
	}
	return (int64_t)(uint32_t)physics_server->area_get_collision_mask(area);
}

void BulletVolley2D::set_collision_mask(int new_collision_mask) {
	if (!area_ready_or_error("set_collision_mask")) {
		return;
	}
	physics_server->area_set_collision_mask(area, new_collision_mask);
	shape_mask = (uint32_t)new_collision_mask;
	if (gun_mask >= 0) {
		gun_mask = shape_mask;
	}
	note_all_shapes_placed(); // the map looked for the old mask
}

void BulletVolley2D::set_collision_mask_from_array(const TypedArray<int> &numbers) {
	int bitmask = BulletVolleyData2D::calculate_bitmask(numbers);
	if (!area_ready_or_error("set_collision_mask_from_array")) {
		return;
	}
	physics_server->area_set_collision_mask(area, bitmask);
	shape_mask = (uint32_t)bitmask;
	if (gun_mask >= 0) {
		gun_mask = shape_mask;
	}
	note_all_shapes_placed(); // the map looked for the old mask
}

bool BulletVolley2D::get_monitorable() const {
	return monitorable;
}

void BulletVolley2D::set_monitorable(bool value) {
	if (!area_ready_or_error("set_monitorable")) {
		return;
	}
	monitorable = value;
	write_monitorable();
	if (shapes_are_sought()) {
		wake_all_shapes();
	}
}

void BulletVolley2D::set_collision_shape_runtime(const Ref<Shape2D> &new_shape) {
	if (!physics_server || !area.is_valid()) {
		UtilityFunctions::push_error("set_collision_shape_runtime: physics not ready, cannot change shape at runtime.");
		return;
	}
	// Frees/recreates server RIDs and re-buckets the pool: unsafe while the
	// factory iterates bullet state or inside any physics frame (server flush
	// locks apply). Same contract as the factory structural methods. A factory
	// freed by a handler (this volley is detached and dying with it) is just
	// as unsafe: its guard flags live in freed memory, so never read them.
	if (factory_gone()) {
		UtilityFunctions::push_error("set_collision_shape_runtime: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	if (bullet_factory != nullptr && structural_call_refused2d("BulletVolley2D", "set_collision_shape_runtime", bullet_factory->is_structural_mutation_unsafe())) {
		return;
	}
	PhysicsServer2D::ShapeType old_effective = cached_effective_shape_type;
	const PoolKey old_key{ amount_bullets, old_effective, colors_enabled, look_enabled };
	cache_collision_shape_typed(new_shape);
	// Typed cache already printed error once + fallback if needed.
	if (cached_effective_shape_type != old_effective) {
		// RID type mismatch: free the old shape and recreate the correct type
		// (a circle RID must never receive rectangle/capsule data).
		release_volley_shape();
		generate_physics_shapes_for_area(amount_bullets);
	}
	// Refresh data + transforms for all bullets so physics + debugger pick up new size immediately.
	// generate sets area transform + shape data from typed cache; then sync cached vectors (no second area_set) + interp cache to avoid lerp pop.
	if (area_shape_count != amount_bullets || !volley_shape.is_valid()) {
		UtilityFunctions::push_error("set_collision_shape_runtime: area shape count mismatch, cannot refresh.");
		return;
	}
	// Same-type resize: one data push for the whole volley.
	apply_volley_shape_data();
	shape_reach = -1.0f; // (the poses below note every sleeping shape)
	for (int i = 0; i < amount_bullets; ++i) {
		// Push the new size/type data to the server shape. The returned transform
		// is intentionally discarded: the cached shape transform below is derived
		// through the sync helper so rotate_only_textures and the texture-rotation
		// strip stay consistent with the tick and teleport paths.
		(void)generate_collision_shape_transform_for_area(all_cached_instance_transforms[i], cache_collision_shape_offset, i);
		sync_shape_transform_from_instance(i, all_cached_instance_transforms[i]);
		// Fresh RIDs from a type change come enabled; restore per-bullet disabled state
		// so individually disabled bullets don't become collidable again.
		if (!all_bullets_enabled_set.contains(i)) {
			write_shape_disabled(i, true);
		}
		update_bullet_previous_transform_for_interpolation(i);
	}
	if (amount_bullets > 0) {
		mark_shape_data_applied();
	}
	// Pooled instances live inside a bucket keyed by get_pool_key(). A runtime type change
	// while it sits in a bucket would otherwise leave it in the stale one: re-bucket it,
	// whatever is_auto_pooling_enabled says NOW (a pooled volley that turned pooling off
	// afterwards is still in the pool; left in the old bucket, the free paths deleted it
	// twice). An unpooled instance keeps its new key cached but stays out of every bucket
	// on purpose: it is only reusable through a direct enable_volley() (which reads the
	// live key) or free_disabled_bullets().
	if (is_pooled_in_pool && live_pool() != nullptr) {
		const PoolKey new_key = get_pool_key();
		if (!(new_key == old_key)) {
			live_pool()->try_remove_instance(this, old_key);
			live_pool()->push(this, new_key);
		}
	}
}

void BulletVolley2D::set_collision_shape_runtime_deferred(const Ref<Shape2D> &new_shape) {
	if (bullet_factory == nullptr || physics_server == nullptr || !area.is_valid()) {
		UtilityFunctions::push_error("set_collision_shape_runtime_deferred: multimesh was never spawned through BulletFactory2D.");
		return;
	}
	// A factory freed by a handler: this volley is detached and dies with it
	// (a queue on its idle queue would land in freed memory). Same refusal as
	// a factory that is still tearing down.
	if (factory_gone()) {
		UtilityFunctions::push_error("set_collision_shape_runtime_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	if (bullet_factory->get_is_tearing_down()) {
		UtilityFunctions::push_error("set_collision_shape_runtime_deferred: BulletFactory2D is being freed. Ignoring the request.");
		return;
	}
	// The factory's idle queue (not call_deferred): it flushes on the next
	// process frame, outside the physics step, in call order. The call finds
	// this volley by id, so a volley freed before the flush is skipped (queued
	// for deletion by a handler counts: its hitboxes are gone already); so is
	// one whose life ended since (pooled, or already flying as another shot).
	const uint64_t self_id = get_instance_id();
	const int life = volley_generation;
	const bool was_pooled = is_pooled_in_pool;
	bullet_factory->queue_structural_call([self_id, life, was_pooled, new_shape]() {
		BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(self_id)));
		if (volley != nullptr && !volley->is_queued_for_deletion() && volley->volley_generation == life && volley->is_pooled_in_pool == was_pooled) {
			volley->set_collision_shape_runtime(new_shape);
		}
	});
}

int BulletVolley2D::get_bullet_collision_count(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_collision_count")) {
		return 0;
	}
	if (bullet_index >= (int)bullets_current_collision_count.size()) {
		return 0;
	}
	return bullets_current_collision_count[bullet_index];
}

void BulletVolley2D::set_bullet_collision_count(int bullet_index, int value) {
	if (!validate_bullet_index(bullet_index, "set_bullet_collision_count")) {
		return;
	}
	if (bullet_index >= (int)bullets_current_collision_count.size()) {
		UtilityFunctions::push_error("set_bullet_collision_count: collision data not initialized for this multimesh.");
		return;
	}
	// Same clamp as enable_bullet()'s wake top-up: values at/above max leave
	// exactly one hit remaining (max - 1). Storing max itself would pin the
	// bullet at the kill threshold so the next handle_bullet_collision() hit
	// disables it immediately - inconsistent with a wake with the same amount.
	if (value < 0) {
		bullets_current_collision_count[bullet_index] = 0;
	} else if (bullet_max_collision_count > 0 && value >= bullet_max_collision_count) {
		bullets_current_collision_count[bullet_index] = bullet_max_collision_count - 1;
	} else {
		bullets_current_collision_count[bullet_index] = value;
	}
}

Object *BulletVolley2D::routing_factory() const {
	return bullet_factory != nullptr && factory_alive() ? (Object *)bullet_factory : nullptr;
}

// An event handled on the owner spawner or, through the fall-through, on the
// factory: either one with a connection to one of `signals` counts.
static bool handled_on2d(Object *emitter, Object *factory, const StringName &a, const StringName &b) {
	if (emitter->has_connections(a) || (!b.is_empty() && emitter->has_connections(b))) {
		return true;
	}
	return factory != nullptr && factory != emitter && (factory->has_connections(a) || (!b.is_empty() && factory->has_connections(b)));
}

Object *BulletVolley2D::resolve_hit_emitter_checked(const StringName &signal, bool takes_care_of_itself) {
	Object *emitter = resolve_signal_emitter();
	Object *factory = routing_factory();
	if (takes_care_of_itself) { // nothing is lost when nobody listens
		return emitter != nullptr ? route_owned_signal2d(emitter, factory, signal) : nullptr;
	}
	// A bounce event handled by a bounce handler is handled (a pinball-only
	// setup has no hit handler on purpose); the check then waits for a hit.
	if (!drain_handlers_checked && emitter != nullptr) {
		const CachedStringNames2D &names = CachedStringNames2D::get();
		if ((signal == names.bounce_area_entered || signal == names.bounce_body_entered) && handled_on2d(emitter, factory, names.bounce_area_entered, names.bounce_body_entered)) {
			return route_owned_signal2d(emitter, factory, signal);
		}
	}
	if (!drain_handlers_checked) {
		drain_handlers_checked = true;
		if (emitter == nullptr) {
			if (owner_spawner_id != 0) {
				const String who = orphaned_spawner_path.is_empty() ? String("(freed)") : orphaned_spawner_path;
				WarnOnce2D::warn(owner_spawner_id, 20u, 0, 0, "BulletVolley2D: bullets of BulletSpawner2D '" + who + "' hit something after that spawner was freed, so no handler can run. Signal connections live on the emitter (the spawner) and died with it, even when the callback belongs to a node that is still alive. Choose what happens with BulletSpawner2D.orphaned_volleys (Hand To Factory, then connect BulletFactory2D.area_entered/body_entered; Clear or Remove to drop them with the spawner), or keep the spawner alive. If these bullets should not report hits, set emit_collision_signals = false in their spawn data.");
			}
			return nullptr;
		}
		const CachedStringNames2D &names = CachedStringNames2D::get();
		if (!handled_on2d(emitter, factory, names.area_entered, names.body_entered)) {
			const String where = emitter == factory ? String("its area_entered or body_entered signal") : String("its area_entered or body_entered signal (on it or on BulletFactory2D)");
			WarnOnce2D::warn(emitter->get_instance_id(), 21u, 0, 0, describe_emitter2d(emitter) + ": its bullets hit something, but nothing is connected to " + where + ", so the hit is not handled. If the handler belonged to a node that was freed (an enemy scene freed together with its callbacks), Godot dropped that connection. Connect the handler from a node that outlives the bullets, or set emit_collision_signals = false in the spawn data if these bullets should not report hits.");
		}
	}
	return route_owned_signal2d(emitter, factory, signal);
}

Object *BulletVolley2D::resolve_lifetime_emitter_checked() {
	Object *emitter = resolve_signal_emitter();
	if (emitter == nullptr) {
		if (owner_spawner_id != 0) {
			const String who = orphaned_spawner_path.is_empty() ? String("(freed)") : orphaned_spawner_path;
			WarnOnce2D::warn(owner_spawner_id, 22u, 0, 0, "BulletVolley2D: bullets of BulletSpawner2D '" + who + "' expired after that spawner was freed, so no life_time_over handler can run (connections died with the spawner). Choose what happens with BulletSpawner2D.orphaned_volleys, or turn is_life_time_over_signal_enabled off in the spawn data if nothing needs the expiry.");
		}
		return nullptr;
	}
	Object *factory = routing_factory();
	const StringName &signal = CachedStringNames2D::get().life_time_over;
	if (!handled_on2d(emitter, factory, signal, StringName())) {
		const String where = emitter == factory ? String("its life_time_over signal") : String("its life_time_over signal (on it or on BulletFactory2D)");
		WarnOnce2D::warn(emitter->get_instance_id(), 23u, 0, 0, describe_emitter2d(emitter) + ": is_life_time_over_signal_enabled is on, but nothing is connected to " + where + ", so the expiry is not handled. Connect a handler from a node that outlives the bullets, or turn is_life_time_over_signal_enabled off in the spawn data.");
	}
	return route_owned_signal2d(emitter, factory, signal);
}

void BulletVolley2D::park_collision_record(const BulletCollisionData2D &record) {
	// A pause requested mid-drain: the record describes a real overlap the
	// server will never report again (steady overlap), so it waits with the
	// other paused overlaps and replays exactly once on resume.
	if (record.bullet_index < 0 || record.bullet_index >= amount_bullets) {
		return;
	}
	// The pausing handler may also have taken bullets out (a clear pools the
	// whole volley): a bullet that left, or a new life, has nothing to replay.
	if (!all_bullets_enabled_set.contains(record.bullet_index) || collision_epoch_for_bullet(record.bullet_index) != record.queue_bullet_epoch) {
		return;
	}
	paused_overlaps.add_record(record.bullet_index, record.collided_instance_id, (int)record.collision_type, record.queue_bullet_epoch, record.queue_target_velocity, record.queue_target_velocity_valid, record.queue_target_position, record.queue_target_position_valid, record.queue_physics_frame);
}

void BulletVolley2D::sort_collision_records(std::vector<BulletCollisionData2D> &records) {
	// Godot reports the overlaps of a step in the order its broadphase came
	// across them. That decides who gets the kill, which of two targets takes
	// a bullet and which random number a hit rolls, so it must not depend on
	// what else is on screen: by bullet, then the older target first.
	const auto before = [](const BulletCollisionData2D &a, const BulletCollisionData2D &b) {
		if (a.bullet_index != b.bullet_index) {
			return a.bullet_index < b.bullet_index;
		}
		if (a.collided_instance_id != b.collided_instance_id) {
			return (uint64_t)a.collided_instance_id < (uint64_t)b.collided_instance_id;
		}
		return a.queue_physics_frame < b.queue_physics_frame;
	};
	if (!std::is_sorted(records.begin(), records.end(), before)) {
		std::sort(records.begin(), records.end(), before);
	}
}

void BulletVolley2D::drain_collisions() {
	if (all_collided_bullets.empty()) {
		return;
	}
	// Work on a swapped-out copy: handlers run user code, and the physics
	// server only queues into all_collided_bullets from its own callbacks
	// (never during this drain), so the live list starts empty for the next
	// window. The dedup keys describe exactly this window.
	collision_scratch.clear();
	collision_scratch.swap(all_collided_bullets);
	clear_collision_dedup_keys();
	sort_collision_records(collision_scratch);
	drain_handlers_checked = false;
	// Self-liveness token: a handler that immediately frees this volley
	// (against the contract) leaves every member access below as
	// use-after-free. ObjectDB validates the id without touching the object.
	const uint64_t self_id = get_instance_id();
	for (size_t k = 0; k < collision_scratch.size(); ++k) {
		const BulletCollisionData2D record = collision_scratch[k];
		handle_bullet_collision(record);
		if (user_code_freed2d(this, self_id)) {
			return; // freed: collision_scratch is gone with it
		}
		if (is_queued_for_deletion()) {
			// Dying at frame end: it reports nothing more.
			collision_scratch.clear();
			return;
		}
		if (bullet_factory != nullptr && factory_alive() && bullet_factory->is_bullet_processing_paused()) {
			// A handler paused the factory: the rest of this window waits.
			for (size_t r = k + 1; r < collision_scratch.size(); ++r) {
				park_collision_record(collision_scratch[r]);
			}
			collision_scratch.clear();
			return;
		}
	}
	collision_scratch.clear();
}

void BulletVolley2D::handle_bullet_collision(const BulletCollisionData2D &record) {
	const int bullet_index = record.bullet_index;
	if (bullet_index < 0 || bullet_index >= amount_bullets) {
		return;
	}
	if (bullet_index >= (int)bullets_current_collision_count.size() || bullet_index >= (int)attachments.size() || bullet_index >= (int)all_cached_instance_transforms.size()) {
		return;
	}
	// Stale record: the bullet was disabled (or disabled and woken) after the
	// server queued this overlap, by a handler earlier in this drain or by
	// any code between the queue and the drain. Its epoch moved on.
	if (record.queue_bullet_epoch != collision_epoch_for_bullet(bullet_index)) {
		return;
	}
	if (!all_bullets_enabled_set.contains(bullet_index)) {
		return;
	}
	// A target freed since the overlap was queued (free() in a previous
	// handler, or during a pause) is no longer something the bullet can
	// hit: drop the record instead of counting a ghost hit or handing the
	// handler a null target. A target queued for deletion (queue_free(), how
	// a game kills an enemy, also of the enemy root holding this hurtbox) is
	// gone too, like for lasers: no second kill credited to the corpse, no
	// bullet spent on it.
	Object *hit_target = ObjectDB::get_instance(record.collided_instance_id);
	if (hit_target_gone2d(hit_target)) {
		return;
	}
	if (bullet_factory != nullptr && factory_alive()) {
		++bullet_factory->stats_collision_records_total;
	}
	// A pickup that collects by touch: whatever it touched (an Area2D, a
	// CharacterBody2D, any Node2D) is the collector. The hit is consumed here:
	// no bounce, no counter, no area/body signal.
	if (pickup_data.is_valid() && pickup_flight.collect_on_collision) {
		collect_pickup_bullet(bullet_index, Object::cast_to<Node2D>(hit_target));
		return;
	}
	const uint64_t self_id = get_instance_id();
	const uint64_t record_epoch = record.queue_bullet_epoch;
	auto same_live_bullet = [&]() -> bool {
		if (user_code_freed2d(this, self_id)) {
			return false;
		}
		return all_bullets_enabled_set.contains(bullet_index) && collision_epoch_for_bullet(bullet_index) == record_epoch;
	};

	// Impact pose, captured before any user code AND before the bounce below:
	// the drain runs before this frame's move, so this is the pose the physics
	// server tested. The bounce's escape nudge (radius + 2 along the normal)
	// must never leak into the hit path's effects, split or signals.
	const Transform2D impact_transf = all_cached_instance_transforms[bullet_index];

	// Bounce precedence: a bounce-eligible hit ricochets here (its own live
	// signal) and never reaches the counter below, unless the volley asked
	// to consume the hit too (decision 2).
	const int bounce_decision = try_handle_bounce(record.collision_type, bullet_index, record.collided_instance_id, record.queue_target_velocity, record.queue_target_velocity_valid, record.queue_target_position, record.queue_target_position_valid, record.queue_physics_frame);
	if (bounce_decision == BOUNCE_VOLLEY_GONE) {
		return; // a target property read (user code) freed this volley or the factory
	}
	// Split on bounce: after the bounce handler, at the bounced pose (the
	// children fan around the NEW heading), only for the same live bullet.
	// A parent that leaves ends the record (its hit is never counted).
	if (bounce_decision >= 1 && same_live_bullet() && split_config != nullptr && bullet_index < (int)all_cached_instance_transforms.size()) {
		if (split_on_event(bullet_index, SPLIT_CAUSE_BOUNCE, all_cached_instance_transforms[bullet_index])) {
			return;
		}
	}
	if (bounce_decision == 1) {
		if (formation != nullptr && same_live_bullet()) {
			formation_on_hit(bullet_index);
		}
		return;
	}
	if (!same_live_bullet()) {
		return; // the bounce handler or a target getter disabled/cleared/freed it
	}
	// The bounce read the target's properties (a script _get) and ran its
	// handler: either may have freed the target. Look it up again; a gone
	// target drops the record like above.
	hit_target = ObjectDB::get_instance(record.collided_instance_id);
	if (hit_target == nullptr) {
		return;
	}

	// Count the hit BEFORE the signal: handlers read the hit that just landed
	// (get_bullet_collision_count == get_bullet_max_collision_count means
	// this hit is lethal unless the handler intervenes). max 0 means infinite
	// hits, so the counter saturates instead of overflowing an int (UB).
	if (bullets_current_collision_count[bullet_index] < INT32_MAX) {
		++bullets_current_collision_count[bullet_index];
	}
	if (bounce_decision != 2 && debugger_listens()) { // a consumed bounce has its mark
		mark_touch(get_hitbox(bullet_index), bullet_index, BulletMarkKind2D::HIT, "hit ", hit_target);
	}

	// LIVE emit: the bullet is still enabled, its attachment still attached,
	// every per-bullet value intact. Factory and spawner declare the same
	// signals, so one emit serves either owner. A null emitter (spawner
	// gone, teardown) only skips the notification; the kill below still runs.
	// HANDLER CONTRACT: queue_free() (or the *_deferred factory calls) to
	// destroy things from here; an immediate free() of this volley is
	// survived (liveness token) but its pending work is lost.
	const StringName &signal_name = record.collision_type == CollisionType::AREA ? CachedStringNames2D::get().area_entered : CachedStringNames2D::get().body_entered;
	const bool is_hurtbox = Object::cast_to<BulletHurtbox2D>(hit_target) != nullptr;
	Object *emitter = emit_collision_signals ? resolve_hit_emitter_checked(signal_name, is_hurtbox) : nullptr;
	if (emitter != nullptr) {
		note_user_code();
		emit_on2d(emitter, signal_name, hit_target, this, bullet_index);
	}
	// A hurtbox takes the damage and the statuses after the handler, which may
	// have taken the bullet out or changed what it deals.
	if (is_hurtbox && same_live_bullet()) {
		BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(ObjectDB::get_instance(record.collided_instance_id));
		if (!hit_target_gone2d(hurtbox)) {
			note_user_code();
			hits.deal_to(*hurtbox, hits.damage_scale, owner_spawner_id);
		}
	}

	// The handler owns whatever it changed: a disable/clear/wake (epoch
	// moved), a freed or dying volley, all end the record here.
	if (!same_live_bullet()) {
		return;
	}
	if (bullet_index >= (int)bullets_current_collision_count.size()) {
		return;
	}
	// Decide with the CURRENT state: a heal (set_bullet_collision_count) or a
	// raised max vetoes the kill; max 0 is infinite.
	const bool lethal = bullet_max_collision_count > 0 && bullets_current_collision_count[bullet_index] >= bullet_max_collision_count;
	if (lethal) {
		// A split is recorded at the impact pose BEFORE the disable (the
		// last bullet's disable releases the life synchronously).
		const int split = split_config != nullptr ? split_capture(bullet_index, SPLIT_CAUSE_HIT, impact_transf) : 0;
		// Destroy sound only (never the hit sound too): the killing blow
		// gets one report, at the impact pose, BEFORE the disable below
		// (the last bullet's disable releases the life synchronously).
		if (!(split & SPLIT_SILENCE_DEATH)) {
			sound_fire(BulletSoundData2D::SOUND_ON_DESTROY, bullet_index, impact_transf.get_origin());
			fire_event(EFFECT_ON_DESTROY, bullet_index, impact_transf);
		}
		// On Any Hit is the impact's sound, not the death's: like the effect
		// trigger of the same name it plays on every counted hit, a split's
		// silenced death included. Before the disable, like the destroy sound.
		sound_fire(BulletSoundData2D::SOUND_ON_ANY_HIT, bullet_index, impact_transf.get_origin());
		fire_event(EFFECT_ON_ANY_HIT, bullet_index, impact_transf);
		// Destroy explosion only (never the hit spark too): the killing blow
		// gets one visual, at the impact pose. The attachment goes back to
		// the pool with the bullet (the handler already saw it).
		std::vector<ExplosionCall2D> death_explosions;
		if (statuses != nullptr) {
			status_collect_death_explosions(bullet_index, impact_transf, death_explosions);
		}
		BulletFactory2D *const factory = bullet_factory;
		const std::shared_ptr<bool> f_life = factory_life;
		const uint64_t self_id = get_instance_id();
		disable_bullet_core(bullet_index, true, false, "hit");
		status_fire_explosions(factory, f_life, death_explosions);
		if (!survived_user_code(self_id)) {
			return; // on_bullet_disable freed this volley or the factory
		}
		if (!(split & SPLIT_SILENCE_DEATH)) {
			fx_fire_oneshot(EFFECT_ON_DESTROY, bullet_index, impact_transf);
		}
		// On Any Hit is a hit visual, not a death visual: it fires on every
		// counted hit, so a killing blow gets it beside (or without) the
		// destroy effect, split death-silencing included.
		fx_fire_oneshot(EFFECT_ON_ANY_HIT, bullet_index, impact_transf);
	} else if (bounce_decision != 2) {
		// Hit sparks for counted, survived hits (a consumed bounce already
		// fired its bounce spark, so it stays silent here).
		sound_fire(BulletSoundData2D::SOUND_ON_HIT, bullet_index, impact_transf.get_origin());
		sound_fire(BulletSoundData2D::SOUND_ON_ANY_HIT, bullet_index, impact_transf.get_origin());
		fire_event(EFFECT_ON_HIT, bullet_index, impact_transf);
		fire_event(EFFECT_ON_ANY_HIT, bullet_index, impact_transf);
		fx_fire_oneshot(EFFECT_ON_HIT, bullet_index, impact_transf);
		fx_fire_oneshot(EFFECT_ON_ANY_HIT, bullet_index, impact_transf);
		// Split on a hit it survived, at the impact pose (a consumed bounce
		// already had its chance to split as a bounce).
		if (split_config != nullptr && split_on_event(bullet_index, SPLIT_CAUSE_NON_LETHAL_HIT, impact_transf)) {
			return; // its children replaced it (user code ran: nothing of this volley is read)
		}
	}
	if (formation != nullptr) {
		formation_on_hit(bullet_index);
	}
}

} // namespace BlastBullets2D
