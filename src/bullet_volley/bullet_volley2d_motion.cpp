// Linear motion state: speed, direction, velocity, transforms, texture rotation and
// spin (rotation data), plus the shared fallbacks and per-bullet presence bits.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/user_code_scope2d.hpp"

#include <cmath>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

// Pushes bullet i's cached transform everywhere at once: the physics shape,
// the drawn instance (enabled bullets only: a disabled slot keeps the zero
// transform that hides it), the attachment (carried by attachment_delta;
// stick-relative ones recompute) and a fresh interpolation history. So a
// paused factory never shows a stale pose.
void BulletVolley2D::present_bullet_transform(int bullet_index, const Vector2 &attachment_delta) {
	const Transform2D &transf = all_cached_instance_transforms[bullet_index];
	sync_shape_transform_from_instance(bullet_index, transf);
	if (all_bullets_enabled_set.contains(bullet_index)) {
		draw_bullet(bullet_index);
	}
	write_trail_instances(bullet_index); // trails ride the new pose at once (see teleport_bullet_to)
	carry_attachment_with_transform(bullet_index, transf, attachment_delta);
	update_bullet_previous_transform_for_interpolation(bullet_index);
}

void BulletVolley2D::set_time_scale(double value) {
	if (reject_pooled_handle("set_time_scale")) {
		return;
	}
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("set_time_scale: time_scale must be finite and >= 0 (0 freezes this volley), keeping the old value.");
		return;
	}
	own_time_scale = value;
}

void BulletVolley2D::set_inherited_velocity_offset(const Vector2 &new_offset) {
	if (!new_offset.is_finite()) {
		UtilityFunctions::push_error("set_inherited_velocity_offset: offset must be finite, keeping the old value.");
		return;
	}
	inherited_velocity_offset = new_offset;
	// Recompose live velocities now: the tick only recomputes when the
	// direction changes, so without this the getter stays stale until
	// the next steer (forever while paused or fully disabled).
	for (size_t k = 0; k < all_cached_velocity.size() && k < all_cached_direction.size() && k < all_cached_speed.size(); ++k) {
		refresh_cached_velocity((int)k);
	}
}

real_t BulletVolley2D::bullet_get_rotation_speed(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_rotation_speed")) {
		return 0.0;
	}
	if (bullet_index >= (int)all_rotation_speed.size()) {
		return 0.0;
	}
	return all_rotation_speed[bullet_index];
}

_ALWAYS_INLINE_ BulletCurvesData2D *BulletVolley2D::find_bullet_curves_data_ptr(int bullet_index) const {
	if (bullet_index < 0 || bullet_index >= (int)all_bullet_curves_data.size()) {
		return nullptr;
	}
	const Ref<BulletCurvesData2D> &r = all_bullet_curves_data[bullet_index];
	if (r.is_null()) {
		return nullptr;
	}
	return r.ptr();
}

void BulletVolley2D::bullet_set_velocity(int bullet_index, const Vector2 &new_velocity) {
	apply_velocity(bullet_index, new_velocity, false);
}
void BulletVolley2D::apply_velocity(int bullet_index, const Vector2 &new_velocity, bool push) {
	if (!validate_bullet_index(bullet_index, "bullet_set_velocity")) {
		return;
	}

	if (!new_velocity.is_finite()) {
		UtilityFunctions::push_error("bullet_set_velocity: new_velocity must be finite.");
		return;
	}
	// Near-zero or singular basis = degenerate transform (e.g. zero-scale
	// teleport): normalizing it would silently stall the bullet at the
	// inherited offset. A (0, 1) scale passes a columns[0] length check
	// but has determinant 0, so centralise on the invertibility check.
	// Reject like set_bullet_transform does instead.
	if (!is_transform_invertible_safe(all_cached_instance_transforms[bullet_index])) {
		UtilityFunctions::push_error("bullet_set_velocity: bullet transform is degenerate (zero or singular scale), direction is undefined. Fix the transform first (set_bullet_transform).");
		return;
	}

	const bool keep_speed = speed_curve_owns_speed(bullet_index, push ? nullptr : "velocity");
	if (keep_speed && !push) {
		return;
	}

	// The exact TOTAL velocity: the current fall speed stays the gravity
	// integrator's, direction x speed takes the rest.
	const Vector2 fall = bullet_index >= 0 && bullet_index < (int)all_gravity_velocity.size() ? all_gravity_velocity[bullet_index] : Vector2(0, 0);
	const Vector2 without_offset = new_velocity - bullet_drift(bullet_index) - fall;
	real_t new_speed = without_offset.length();
	if (push && !Math::is_finite(new_speed)) {
		// Nobody called a setter: a speed that fits is taken even when its
		// square does not, any other changes nothing. Both silently.
		const double exact = std::hypot((double)without_offset.x, (double)without_offset.y);
		if (!(exact <= (double)std::numeric_limits<real_t>::max())) {
			return;
		}
		new_speed = (real_t)exact;
	}
	if (!Math::is_finite(new_speed)) {
		// Finite components whose square overflows float32 (> ~1.8e19): the
		// speed would become INF, the direction (0, 0) and the position NaN.
		UtilityFunctions::push_error("bullet_set_velocity: new_velocity magnitude is too large to hold (its square overflows), keeping the old value.");
		return;
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_direction.size() || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_max_speed.size() || bullet_index >= (int)all_cached_velocity.size()) {
		return;
	}
	if (new_speed > 0.0001) {
		// With a negative curve speed the heading points against the flight.
		all_cached_direction[bullet_index] = without_offset / (keep_speed && all_cached_speed[bullet_index] < 0 ? -new_speed : new_speed);
	}

	if (keep_speed) {
		refresh_cached_velocity(bullet_index);
		return;
	}
	all_cached_speed[bullet_index] = new_speed;
	// max_speed <= 0 is unlimited (bullet_accelerate_speed): only a cap rises.
	if (all_cached_max_speed[bullet_index] > 0.0 && all_cached_max_speed[bullet_index] < new_speed) {
		all_cached_max_speed[bullet_index] = new_speed;
	}
	refresh_cached_velocity(bullet_index);
}

void BulletVolley2D::all_bullets_set_velocity(const Vector2 &new_velocity, int bullet_index_start, int bullet_index_end_inclusive) {
	// A shared speed curve owns every bullet: one warning, not one per bullet.
	if (new_velocity.is_finite() && shared_bullet_curves_data.is_valid() && shared_bullet_curves_data->movement_speed_curve.is_valid()) {
		if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_velocity")) {
			return;
		}
		if (bullet_index_start <= bullet_index_end_inclusive) {
			speed_curve_owns_speed(bullet_index_start, "velocity");
		}
		return;
	}
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_velocity", [&](int i) { bullet_set_velocity(i, new_velocity); });
}

TypedArray<Vector2> BulletVolley2D::all_bullets_get_velocity(int bullet_index_start, int bullet_index_end_inclusive) const {
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_velocity")) {
		return {};
	}

	TypedArray<Vector2> arr;
	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		if (i < 0 || i >= (int)all_cached_velocity.size()) {
			arr.push_back(Vector2());
			continue;
		}
		arr.push_back(all_cached_velocity[i]);
	}

	return arr;
}

void BulletVolley2D::mark_per_bullet_rotation_presence(int bullet_index, bool present) {
	if (bullet_index < 0 || bullet_index >= (int)has_per_bullet_rotation_data.size()) {
		// Grow on demand: the seed loop marks before anything sized the
		// vector, and a late mark must not silently vanish.
		if (bullet_index >= 0 && bullet_index < amount_bullets) {
			has_per_bullet_rotation_data.resize(amount_bullets, 0);
		} else {
			return;
		}
	}
	has_per_bullet_rotation_data[bullet_index] = present ? 1 : 0;
}

void BulletVolley2D::mark_per_bullet_speed_presence(int bullet_index, bool present) {
	if (bullet_index < 0 || bullet_index >= (int)has_per_bullet_speed_data.size()) {
		if (bullet_index >= 0 && bullet_index < amount_bullets) {
			has_per_bullet_speed_data.resize(amount_bullets, 0);
		} else {
			return;
		}
	}
	has_per_bullet_speed_data[bullet_index] = present ? 1 : 0;
}

int BulletVolley2D::resolve_strict_data_index(int array_size, int bullet_index) const {
	if (array_size <= 0) {
		return -1;
	}
	if (bullet_index >= 0 && bullet_index < array_size) {
		return bullet_index;
	}
	return -1;
}

int BulletVolley2D::resolve_tiled_data_index(int array_size, int bullet_index) const {
	if (array_size <= 0) {
		return -1;
	}
	if (bullet_index < 0) {
		return -1;
	}
	return bullet_index % array_size;
}

void BulletVolley2D::set_shared_bullet_speed_data(const Ref<BulletSpeedData2D> &new_speed_data) {
	// The drop below can destroy a script resource: its
	// NOTIFICATION_PREDELETE is user code that may free this volley (proven
	// under ASan). The id is captured first; nothing after the drop may read
	// `this` while the check fails.
	const uint64_t self_id = get_instance_id();
	shared_bullet_speed_data = new_speed_data;
	if (user_code_freed2d(this, self_id)) {
		return;
	}
	if (new_speed_data.is_null()) {
		return;
	}
	apply_shared_speed_fallback(new_speed_data);
}

void BulletVolley2D::set_shared_bullet_rotation_data(const Ref<BulletRotationData2D> &new_rotation_data) {
	// See set_shared_bullet_speed_data: the replaced resource's PREDELETE is
	// user code that may free this volley.
	const uint64_t self_id = get_instance_id();
	shared_bullet_rotation_data = new_rotation_data;
	if (user_code_freed2d(this, self_id)) {
		return;
	}
	if (new_rotation_data.is_null()) {
		return;
	}
	apply_shared_rotation_fallback(new_rotation_data, rotate_only_textures);
}

// OTHER

void BulletVolley2D::set_rotation_data(const TypedArray<BulletRotationData2D> &rotation_data, bool new_rotate_only_textures, bool tile_short_arrays) {
	int amount_rotation_data = rotation_data.size();

	// Strict rule: entry i rotates bullet i only. Slots past the end keep
	// zeros (shared rotation fills those gaps afterwards).
	// With the tile checkbox, short arrays wrap (i % size).
	if (amount_rotation_data == 0) {
		is_rotation_data_active = false;
		visit_rotation_trio([](std::vector<real_t> &v) { v.clear(); });
		// Rotation is off entirely, so no slot is seeded: a later
		// set_shared_bullet_rotation_data full-seeds every slot instead.
		reset_per_bullet_rotation_presence();
		// The flag must follow the new data even when rotation is disabled:
		// otherwise a dead owner's texture/shape-follow mode leaks into the
		// next life (e.g. set_shared_bullet_rotation_data reuses this flag).
		rotate_only_textures = new_rotate_only_textures;
		return;
	}

	is_rotation_data_active = true;

	if (amount_rotation_data < amount_bullets && !tile_short_arrays) {
		WarnOnce2D::warn(warn_data_id, 4u, amount_rotation_data, amount_bullets, "BulletVolley2D: all_bullet_rotation_data size (" + String::num_int64(amount_rotation_data) + ") != bullets (" + String::num_int64(amount_bullets) + "); uncovered bullets get zero spin unless shared rotation fills them" + String(" (check tile_all_bullet_rotation_data to wrap, or provide one entry per bullet)."));
	}

	// Validate every element we are about to read. Null/wrong-type entries
	// seed zeros for that bullet only — never for its siblings. Non-finite
	// values fail open the same way.
	for (int i = 0; i < amount_rotation_data; ++i) {
		BulletRotationData2D *entry = Object::cast_to<BulletRotationData2D>(rotation_data[i]);
		if (entry == nullptr) {
			UtilityFunctions::push_error("Invalid rotation data at index " + String::num_int64(i) + ": expected BulletRotationData2D. Using zeros for that bullet.");
		} else if (!Math::is_finite(entry->rotation_speed) || !Math::is_finite(entry->max_rotation_speed) || !Math::is_finite(entry->rotation_acceleration)) {
			UtilityFunctions::push_error("Non-finite rotation data at index " + String::num_int64(i) + ": rotation values must be finite. Using zeros for that bullet.");
		}
	}

	rotate_only_textures = new_rotate_only_textures;

	// Clear existing data (avoids freeing the actual memory, instead only the .amount_bullets is changed which allows me to push brand new elements as if the vector is empty/ overwrite existing but not accessible ones)
	visit_rotation_trio([](std::vector<real_t> &v) { v.clear(); });
	// Fresh seed: every slot below is re-derived from its own entry, so the
	// presence bit resets to all-zero and the shared fallback may fill the gaps
	// again.
	reset_per_bullet_rotation_presence();

	if (amount_bullets > (int)all_rotation_speed.capacity()) {
		all_rotation_speed.reserve(amount_bullets);
		all_max_rotation_speed.reserve(amount_bullets);
		all_rotation_acceleration.reserve(amount_bullets);
	}
	// Strict: slot i reads entry i. Uncovered slots seed zeros so the
	// shared-rotation fallback can fill those gaps afterwards. With the tile
	// checkbox, short arrays wrap (i % size).
	for (int i = 0; i < amount_bullets; ++i) {
		const int src = tile_short_arrays ? (i % amount_rotation_data) : i;
		BulletRotationData2D *entry = (src >= 0 && src < amount_rotation_data) ? Object::cast_to<BulletRotationData2D>(rotation_data[src]) : nullptr;
		if (entry == nullptr || !Math::is_finite(entry->rotation_speed) || !Math::is_finite(entry->max_rotation_speed) || !Math::is_finite(entry->rotation_acceleration)) {
			all_rotation_speed.emplace_back(0.0f);
			all_max_rotation_speed.emplace_back(0.0f);
			all_rotation_acceleration.emplace_back(0.0f);
			// Out-of-range slot (no entry covers it) or an invalid entry: a
			// genuine gap, so the shared fallback may fill it.
			mark_per_bullet_rotation_presence(i, false);
			continue;
		}
		all_rotation_speed.emplace_back(entry->rotation_speed);
		all_max_rotation_speed.emplace_back(entry->max_rotation_speed);
		all_rotation_acceleration.emplace_back(entry->rotation_acceleration);
		// The user authored an entry for this slot (an all-zero "no spin"
		// included): shared rotation must not touch it.
		mark_per_bullet_rotation_presence(i, true);
	}
}

Ref<BulletRotationData2D> BulletVolley2D::get_bullet_rotation_data(int bullet_index) const {
	Ref<BulletRotationData2D> rotation_data = memnew(BulletRotationData2D);

	if (!validate_bullet_index(bullet_index, "get_bullet_rotation_data")) {
		return rotation_data;
	}

	if (bullet_index < 0 || bullet_index >= (int)all_rotation_speed.size() || bullet_index >= (int)all_max_rotation_speed.size() || bullet_index >= (int)all_rotation_acceleration.size()) {
		return rotation_data;
	}
	rotation_data->rotation_speed = all_rotation_speed[bullet_index];
	rotation_data->max_rotation_speed = all_max_rotation_speed[bullet_index];
	rotation_data->rotation_acceleration = all_rotation_acceleration[bullet_index];

	return rotation_data;
}

void BulletVolley2D::set_bullet_rotation_data(int bullet_index, const Ref<BulletRotationData2D> &new_bullet_rotation_data) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (!validate_bullet_index(bullet_index, "set_bullet_rotation_data")) {
		return;
	}

	if (new_bullet_rotation_data.is_null()) {
		UtilityFunctions::push_error("set_bullet_rotation_data: new_bullet_rotation_data is null.");
		return;
	}

	if (!Math::is_finite(new_bullet_rotation_data->rotation_speed) || !Math::is_finite(new_bullet_rotation_data->max_rotation_speed) || !Math::is_finite(new_bullet_rotation_data->rotation_acceleration)) {
		UtilityFunctions::push_error("set_bullet_rotation_data: rotation values must be finite.");
		return;
	}

	// A rotation-less volley (empty seed path) has empty vectors: size them
	// here so a live write wakes rotation instead of silently no-op'ing.
	// amount_bullets is fixed for the volley's life, so resize is exact.
	if (all_rotation_speed.empty() || all_max_rotation_speed.empty() || all_rotation_acceleration.empty()) {
		visit_rotation_trio([&](std::vector<real_t> &v) { v.assign(amount_bullets, 0.0); });
	}

	if (bullet_index < 0 || bullet_index >= (int)all_rotation_speed.size() || bullet_index >= (int)all_max_rotation_speed.size() || bullet_index >= (int)all_rotation_acceleration.size()) {
		return;
	}

	// A direct per-bullet write is as authoritative as a seeded entry: shared
	// rotation must never overwrite it, including the all-zero "no spin" case.
	mark_per_bullet_rotation_presence(bullet_index, true);

	all_rotation_speed[bullet_index] = new_bullet_rotation_data->rotation_speed;
	all_max_rotation_speed[bullet_index] = new_bullet_rotation_data->max_rotation_speed;
	all_rotation_acceleration[bullet_index] = new_bullet_rotation_data->rotation_acceleration;
	// A live write on a rotation-less volley must wake the tick branch:
	// set_rotation_data only flips this on spawn/enable seeds. Exact-size
	// writes are per-bullet; anything else fans out like the seed path.
	is_rotation_data_active = true;
}

TypedArray<BulletRotationData2D> BulletVolley2D::all_bullets_get_rotation_data(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<BulletRotationData2D>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_rotation_data", [&](int i) { return get_bullet_rotation_data(i); });
}

void BulletVolley2D::all_bullets_set_rotation_data(const Ref<BulletRotationData2D> &new_bullet_rotation_data, int bullet_index_start, int bullet_index_end_inclusive) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_rotation_data")) {
		return;
	}

	if (new_bullet_rotation_data.is_null()) {
		UtilityFunctions::push_error("all_bullets_set_rotation_data: new_bullet_rotation_data is null.");
		return;
	}

	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		set_bullet_rotation_data(i, new_bullet_rotation_data);
	}
}

void BulletVolley2D::clear_bullet_rotation_data() {
	is_rotation_data_active = false;
	visit_rotation_trio([](std::vector<real_t> &v) { v.clear(); });
	// Presence must go with the values: without this, the volley keeps stale
	// per-bullet bits and a later shared fallback skips slots that are now
	// genuine gaps (rotation cleared means "no seed", not "authored zero").
	reset_per_bullet_rotation_presence();
}

Ref<BulletSpeedData2D> BulletVolley2D::get_bullet_speed_data(int bullet_index) const {
	Ref<BulletSpeedData2D> speed_data = memnew(BulletSpeedData2D);

	if (!validate_bullet_index(bullet_index, "get_bullet_speed_data")) {
		return speed_data;
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_max_speed.size() || bullet_index >= (int)all_cached_acceleration.size()) {
		return speed_data;
	}
	speed_data->speed = all_cached_speed[bullet_index];
	speed_data->max_speed = all_cached_max_speed[bullet_index];
	speed_data->acceleration = all_cached_acceleration[bullet_index];

	return speed_data;
}

void BulletVolley2D::set_bullet_speed_data(int bullet_index, const Ref<BulletSpeedData2D> &new_bullet_speed_data) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (!validate_bullet_index(bullet_index, "set_bullet_speed_data")) {
		return;
	}

	if (new_bullet_speed_data.is_null()) {
		UtilityFunctions::push_error("set_bullet_speed_data: new_bullet_speed_data is null.");
		return;
	}

	if (speed_curve_owns_speed(bullet_index, "speed data")) {
		return;
	}

	if (!Math::is_finite(new_bullet_speed_data->speed) || !Math::is_finite(new_bullet_speed_data->max_speed) || !Math::is_finite(new_bullet_speed_data->acceleration)) {
		UtilityFunctions::push_error("set_bullet_speed_data: speed values must be finite.");
		return;
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_max_speed.size() || bullet_index >= (int)all_cached_acceleration.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_direction.size()) {
		return;
	}

	all_cached_speed[bullet_index] = new_bullet_speed_data->speed;
	all_cached_max_speed[bullet_index] = new_bullet_speed_data->max_speed;
	all_cached_acceleration[bullet_index] = new_bullet_speed_data->acceleration;
	refresh_cached_velocity(bullet_index);
	// A direct per-bullet write is as authoritative as a seeded entry: the
	// shared fallback must never overwrite it, including an all-zero "freeze".
	mark_per_bullet_speed_presence(bullet_index, true);
}

bool BulletVolley2D::speed_curve_owns_speed(int bullet_index, const char *what) const {
	const char *owner = nullptr;
	if (shared_bullet_curves_data.is_valid() && shared_bullet_curves_data->movement_speed_curve.is_valid()) {
		owner = "to the shared curves data";
	} else {
		const BulletCurvesData2D *own = find_bullet_curves_data_ptr(bullet_index);
		if (own != nullptr && own->movement_speed_curve.is_valid()) {
			owner = "as an individual bullet curves data";
		}
	}
	if (owner == nullptr) {
		return false;
	}
	if (!what) {
		return true;
	}
	UtilityFunctions::push_warning(String("You are trying to set bullet ") + what + " directly while having a movement speed curve assigned " + owner + ". The curve will override any direct " + what + " changes. Set the curve to null first if you want to set " + what + " directly.");
	return true;
}

real_t BulletVolley2D::get_bullet_speed(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_speed") || bullet_index >= (int)all_cached_speed.size()) {
		return 0.0;
	}
	return all_cached_speed[bullet_index];
}

void BulletVolley2D::set_bullet_speed(int bullet_index, real_t new_speed) {
	if (!validate_bullet_index(bullet_index, "set_bullet_speed")) {
		return;
	}
	if (!Math::is_finite(new_speed)) {
		UtilityFunctions::push_error("set_bullet_speed: new_speed must be finite, keeping the old speed.");
		return;
	}
	if (speed_curve_owns_speed(bullet_index, "speed")) {
		return;
	}
	if (bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_max_speed.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_direction.size()) {
		return;
	}
	all_cached_speed[bullet_index] = new_speed;
	// A cap below the new speed rises to it (bullet_set_velocity's rule); a
	// negative speed flies along -direction, so its magnitude counts.
	const real_t magnitude = Math::abs(new_speed);
	if (all_cached_max_speed[bullet_index] > 0.0 && all_cached_max_speed[bullet_index] < magnitude) {
		all_cached_max_speed[bullet_index] = magnitude;
	}
	refresh_cached_velocity(bullet_index);
}

TypedArray<real_t> BulletVolley2D::all_bullets_get_speed(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<real_t>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_speed", [&](int i) { return get_bullet_speed(i); });
}

void BulletVolley2D::all_bullets_set_speed(real_t new_speed, int bullet_index_start, int bullet_index_end_inclusive) {
	// A shared speed curve owns every bullet: one warning, not one per bullet.
	if (shared_bullet_curves_data.is_valid() && shared_bullet_curves_data->movement_speed_curve.is_valid()) {
		if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_speed")) {
			return;
		}
		if (bullet_index_start <= bullet_index_end_inclusive) {
			speed_curve_owns_speed(bullet_index_start, "speed");
		}
		return;
	}
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_speed", [&](int i) { set_bullet_speed(i, new_speed); });
}

TypedArray<BulletSpeedData2D> BulletVolley2D::all_bullets_get_speed_data(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<BulletSpeedData2D>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_speed_data", [&](int i) { return get_bullet_speed_data(i); });
}

void BulletVolley2D::all_bullets_set_speed_data(const Ref<BulletSpeedData2D> &new_bullet_speed_data, int bullet_index_start, int bullet_index_end_inclusive) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest of the setter runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_speed_data")) {
		return;
	}

	if (new_bullet_speed_data.is_null()) {
		UtilityFunctions::push_error("all_bullets_set_speed_data: new_bullet_speed_data is null.");
		return;
	}

	if (shared_bullet_curves_data.is_valid() && shared_bullet_curves_data->movement_speed_curve.is_valid()) {
		UtilityFunctions::push_warning("You are trying to set bullet speed data directly while having a movement speed curve assigned. The curve will override any direct speed data changes. Set the curve to null first if you want to set speed data directly.");
		return;
	}

	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		set_bullet_speed_data(i, new_bullet_speed_data);
	}
}

Vector2 BulletVolley2D::get_bullet_direction(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_direction")) {
		return Vector2();
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_direction.size()) {
		return Vector2();
	}
	return all_cached_direction[bullet_index];
}

// True, after one warning naming the owner, when a direction curve (shared
// or this bullet's own) steers bullet i: a direct direction write would be
// overwritten on the next tick, so the setters refuse it.
bool BulletVolley2D::any_bullet_direction_writable() const {
	if (shared_bullet_curves_data.is_valid() && (shared_bullet_curves_data->x_direction_curve.is_valid() || shared_bullet_curves_data->y_direction_curve.is_valid())) {
		return false;
	}
	for (int i = 0; i < amount_bullets; ++i) {
		const BulletCurvesData2D *own = find_bullet_curves_data_ptr(i);
		if (own == nullptr || (!own->x_direction_curve.is_valid() && !own->y_direction_curve.is_valid())) {
			return true;
		}
	}
	return false;
}

bool BulletVolley2D::any_bullet_speed_writable() const {
	if (shared_bullet_curves_data.is_valid() && shared_bullet_curves_data->movement_speed_curve.is_valid()) {
		return false;
	}
	for (int i = 0; i < amount_bullets; ++i) {
		const BulletCurvesData2D *own = find_bullet_curves_data_ptr(i);
		if (own == nullptr || !own->movement_speed_curve.is_valid()) {
			return true;
		}
	}
	return false;
}

bool BulletVolley2D::direction_curve_owns_direction(int bullet_index) {
	const char *owner = nullptr;
	if (shared_bullet_curves_data.is_valid() && (shared_bullet_curves_data->x_direction_curve.is_valid() || shared_bullet_curves_data->y_direction_curve.is_valid())) {
		owner = "shared";
	} else {
		const BulletCurvesData2D *own = find_bullet_curves_data_ptr(bullet_index);
		if (own != nullptr && (own->x_direction_curve.is_valid() || own->y_direction_curve.is_valid())) {
			owner = "individual";
		}
	}
	if (owner == nullptr) {
		return false;
	}
	UtilityFunctions::push_warning(String("You are trying to set bullet direction directly while having a direction curve assigned to the ") + owner + " curves data. The curve will override any direct direction changes. Set the curve to null first if you want to set direction directly.");
	return true;
}

void BulletVolley2D::set_bullet_direction(int bullet_index, const Vector2 &new_direction) {
	if (!validate_bullet_index(bullet_index, "set_bullet_direction")) {
		return;
	}

	if (!new_direction.is_finite()) {
		UtilityFunctions::push_error("set_bullet_direction: new_direction must be finite, keeping the old direction.");
		return;
	}

	if (new_direction.length_squared() < 0.000001) {
		UtilityFunctions::push_error("set_bullet_direction: new_direction is zero, keeping the old direction.");
		return;
	}

	if (direction_curve_owns_direction(bullet_index)) {
		return;
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_direction.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_speed.size()) {
		return;
	}
	all_cached_direction[bullet_index] = safe_normalized2d(new_direction);
	refresh_cached_velocity(bullet_index);
}

TypedArray<Vector2> BulletVolley2D::all_bullets_get_direction(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<Vector2>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_direction", [&](int i) { return get_bullet_direction(i); });
}

void BulletVolley2D::all_bullets_set_direction(const Vector2 &new_direction, int bullet_index_start, int bullet_index_end_inclusive) {
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_direction", [&](int i) { set_bullet_direction(i, new_direction); });
}

void BulletVolley2D::turn_bullet(int bullet_index, real_t cos_a, real_t sin_a) {
	if (bullet_index >= (int)all_cached_direction.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_instance_transforms.size()) {
		return;
	}
	auto turned = [&](const Vector2 &v) { return Vector2(v.x * cos_a - v.y * sin_a, v.x * sin_a + v.y * cos_a); };
	// The frame a bounce mirrors turns too: the inherited drift and the
	// direction curves work in it. Volleys with neither keep the fast path.
	const BulletCurvesData2D *own = find_bullet_curves_data_ptr(bullet_index);
	const bool curved = (own != nullptr && (own->x_direction_curve.is_valid() || own->y_direction_curve.is_valid())) || (shared_bullet_curves_data.is_valid() && (shared_bullet_curves_data->x_direction_curve.is_valid() || shared_bullet_curves_data->y_direction_curve.is_valid()));
	if (bounce_frames_active || curved || inherited_velocity_offset != Vector2(0, 0)) {
		ensure_bounce_frames();
		BounceFrame2D &frame = all_bounce_frame[bullet_index];
		frame.x_axis = turned(frame.x_axis);
		frame.y_axis = turned(frame.y_axis);
		bounce_frames_active = true;
	}
	if (bullet_index < (int)all_gravity_velocity.size()) {
		all_gravity_velocity[bullet_index] = turned(all_gravity_velocity[bullet_index]);
	}
	if (bullet_index < (int)bounce_visual_target.size()) {
		bounce_visual_target[bullet_index] = turned(bounce_visual_target[bullet_index]);
	}
	all_cached_direction[bullet_index] = safe_normalized2d(turned(all_cached_direction[bullet_index]));
	refresh_cached_velocity(bullet_index);

	Transform2D &pose = all_cached_instance_transforms[bullet_index];
	pose.columns[0] = turned(pose.columns[0]);
	pose.columns[1] = turned(pose.columns[1]);
	// rotate_only_textures freezes the hitbox's rotation against spins; a turn
	// is the whole bullet flying another way, so its hitbox turns along.
	if (rotate_only_textures && bullet_index < (int)all_cached_shape_transforms.size()) {
		Transform2D &shape = all_cached_shape_transforms[bullet_index];
		shape.columns[0] = turned(shape.columns[0]);
		shape.columns[1] = turned(shape.columns[1]);
	}
	// Only the rotation snaps: the drawn position keeps gliding between the
	// ticks (a turn moves nothing).
	const bool has_previous = bullet_index < (int)all_previous_instance_transf.size();
	const Vector2 previous_origin = has_previous ? all_previous_instance_transf[bullet_index].get_origin() : Vector2();
	present_bullet_transform(bullet_index, Vector2(0, 0));
	if (has_previous && bullet_index < (int)all_previous_instance_transf.size()) {
		all_previous_instance_transf[bullet_index].set_origin(previous_origin);
	}
}

void BulletVolley2D::bullet_turn(int bullet_index, real_t radians) {
	if (!validate_bullet_index(bullet_index, "bullet_turn")) {
		return;
	}
	if (!Math::is_finite(radians)) {
		UtilityFunctions::push_error("bullet_turn: radians must be finite, keeping the old direction.");
		return;
	}
	turn_bullet(bullet_index, Math::cos(radians), Math::sin(radians));
}

void BulletVolley2D::all_bullets_turn(real_t radians, int bullet_index_start, int bullet_index_end_inclusive) {
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_turn")) {
		return;
	}
	if (!Math::is_finite(radians)) {
		UtilityFunctions::push_error("all_bullets_turn: radians must be finite, keeping the old directions.");
		return;
	}
	const real_t cos_a = Math::cos(radians);
	const real_t sin_a = Math::sin(radians);
	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		turn_bullet(i, cos_a, sin_a);
	}
}

real_t BulletVolley2D::get_bullet_texture_rotation_radians(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_texture_rotation_radians")) {
		return 0.0;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return 0.0;
	}

	// Same space the setter writes: the volley-wide texture offset is baked
	// into the instance basis, so strip it here or set(get()) would add the
	// offset again on every round-trip.
	const real_t instance_rotation = all_cached_instance_transforms[bullet_index].get_rotation();
	if (cache_texture_rotation_radians == 0.0) {
		return instance_rotation;
	}
	return Math::wrapf(instance_rotation - cache_texture_rotation_radians, (real_t)-Math::PI, (real_t)Math::PI);
}

void BulletVolley2D::set_bullet_texture_rotation_radians(int bullet_index, real_t new_rotation_radians) {
	if (!validate_bullet_index(bullet_index, "set_bullet_texture_rotation_radians")) {
		return;
	}
	if (!Math::is_finite(new_rotation_radians)) {
		UtilityFunctions::push_error("set_bullet_texture_rotation_radians: rotation must be finite, keeping the old rotation.");
		return;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return;
	}

	// The volley-wide texture offset is part of the instance basis (the
	// spawn path bakes it in): compose it, or adjust_direction_based_on_
	// rotation (which strips exactly one offset) would double-count it.
	all_cached_instance_transforms[bullet_index].set_rotation(new_rotation_radians + cache_texture_rotation_radians);
	present_bullet_transform(bullet_index, Vector2(0, 0));
}

TypedArray<real_t> BulletVolley2D::all_bullets_get_texture_rotation_radians(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<real_t>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_texture_rotation_radians", [&](int i) { return get_bullet_texture_rotation_radians(i); });
}

void BulletVolley2D::all_bullets_set_texture_rotation_radians(real_t new_rotation_radians, int bullet_index_start, int bullet_index_end_inclusive) {
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_texture_rotation_radians", [&](int i) { set_bullet_texture_rotation_radians(i, new_rotation_radians); });
}

real_t BulletVolley2D::get_bullet_texture_rotation_degrees(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_texture_rotation_degrees")) {
		return 0.0;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return 0.0;
	}

	return Math::rad_to_deg(get_bullet_texture_rotation_radians(bullet_index));
}

void BulletVolley2D::set_bullet_texture_rotation_degrees(int bullet_index, real_t new_rotation_degrees) {
	if (!validate_bullet_index(bullet_index, "set_bullet_texture_rotation_degrees")) {
		return;
	}
	if (!Math::is_finite(new_rotation_degrees)) {
		UtilityFunctions::push_error("set_bullet_texture_rotation_degrees: rotation must be finite, keeping the old rotation.");
		return;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return;
	}

	all_cached_instance_transforms[bullet_index].set_rotation(Math::deg_to_rad(new_rotation_degrees) + cache_texture_rotation_radians);
	present_bullet_transform(bullet_index, Vector2(0, 0));
}

TypedArray<real_t> BulletVolley2D::all_bullets_get_texture_rotation_degrees(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<real_t>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_texture_rotation_degrees", [&](int i) { return get_bullet_texture_rotation_degrees(i); });
}

void BulletVolley2D::all_bullets_set_texture_rotation_degrees(real_t new_rotation_degrees, int bullet_index_start, int bullet_index_end_inclusive) {
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_texture_rotation_degrees", [&](int i) { set_bullet_texture_rotation_degrees(i, new_rotation_degrees); });
}

bool BulletVolley2D::scale_bullet_speed(int i, real_t factor, bool scale_max_speed, bool scale_acceleration) {
	const real_t speed = all_cached_speed[i] * factor;
	real_t max_speed = scale_max_speed ? all_cached_max_speed[i] * factor : all_cached_max_speed[i];
	const real_t acceleration = scale_acceleration ? all_cached_acceleration[i] * factor : all_cached_acceleration[i];
	if (!Math::is_finite(speed) || !Math::is_finite(max_speed) || !Math::is_finite(acceleration) || !multiply_speed_factor(i, factor)) {
		return false;
	}
	// An unscaled cap below the new speed rises to it (0 stays unlimited).
	const real_t magnitude = Math::abs(speed);
	if (!scale_max_speed && max_speed > 0.0 && max_speed < magnitude) {
		max_speed = magnitude;
	}
	all_cached_speed[i] = speed;
	all_cached_max_speed[i] = max_speed;
	all_cached_acceleration[i] = acceleration;
	refresh_cached_velocity(i);
	return true;
}

bool BulletVolley2D::multiply_speed_factor(int i, real_t factor) {
	const real_t scale = get_speed_factor(i) * factor;
	if (!Math::is_finite(scale)) {
		return false;
	}
	if ((int)all_speed_factors.size() != amount_bullets) {
		all_speed_factors.assign((size_t)amount_bullets, (real_t)1.0);
	}
	all_speed_factors[i] = scale;
	return true;
}

void BulletVolley2D::apply_speed_factors(const real_t *factors, int count) {
	const int limit = Math::min(count, Math::min(amount_bullets, (int)all_cached_speed.size()));
	for (int i = 0; i < limit; ++i) {
		const real_t f = factors[i];
		if (!Math::is_finite(f) || f < 0.0f) {
			continue;
		}
		scale_bullet_speed(i, f, true, true);
	}
}

void BulletVolley2D::all_bullets_scale_speed(real_t factor, bool scale_max_speed, bool scale_acceleration, int bullet_index_start, int bullet_index_end_inclusive) {
	if (reject_pooled_handle("all_bullets_scale_speed")) {
		return;
	}
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_scale_speed")) {
		return;
	}
	if (bullet_index_start > bullet_index_end_inclusive) {
		return;
	}
	if (!Math::is_finite(factor) || factor < 0.0f) {
		UtilityFunctions::push_error("all_bullets_scale_speed: factor must be finite and >= 0, keeping the old values.");
		return;
	}
	const int limit = Math::min(bullet_index_end_inclusive, Math::min((int)all_cached_speed.size(), Math::min((int)all_cached_max_speed.size(), (int)all_cached_acceleration.size())) - 1);
	int overflowed = -1;
	for (int i = bullet_index_start; i <= limit; ++i) {
		if (!scale_bullet_speed(i, factor, scale_max_speed, scale_acceleration) && overflowed < 0) {
			overflowed = i;
		}
	}
	if (overflowed >= 0) {
		UtilityFunctions::push_error("all_bullets_scale_speed: the scaled speed of bullet " + String::num_int64(overflowed) + " (and any later one) would overflow, keeping its old values.");
	}
}

Transform2D BulletVolley2D::get_bullet_transform(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_transform")) {
		return Transform2D();
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return Transform2D();
	}

	// Caches are global; return the cache directly so get()/set() round-trip in
	// the same space.
	return all_cached_instance_transforms[bullet_index];
}

Vector2 BulletVolley2D::get_bullet_velocity(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_velocity")) {
		return Vector2();
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_velocity.size()) {
		return Vector2();
	}
	return all_cached_velocity[bullet_index];
}

void BulletVolley2D::set_bullet_transform(int bullet_index, const Transform2D &new_transform, bool set_direction_based_on_transform) {
	if (!validate_bullet_index(bullet_index, "set_bullet_transform")) {
		return;
	}
	// is_finite(): every component of both columns and the origin, so a NaN
	// basis keeps the "must be finite" wording (get_scale() below derives
	// from squares and would read INF for a finite-but-huge scale).
	if (!new_transform.get_origin().is_finite() || !Math::is_finite(new_transform.get_rotation()) || !new_transform.is_finite()) {
		UtilityFunctions::push_error("set_bullet_transform: new_transform must be finite, keeping the old transform.");
		return;
	}
	// A degenerate (near-zero or singular) scale collapses columns[0] to zero, which silently
	// zeroes the movement direction wherever it is derived from the transform
	// (adjust_direction_based_on_rotation tick path -> velocity falls back to
	// the inherited offset only). A (0, 1) scale passes a length check but has
	// determinant 0, so centralise on the invertibility check. Reject instead
	// of storing a poisoned basis.
	if (new_transform.get_scale().length_squared() < 0.00000001 || !is_transform_invertible_safe(new_transform)) {
		UtilityFunctions::push_error("set_bullet_transform: scale must be non-zero and non-singular, keeping the old transform.");
		return;
	}
	// Finite is not enough: (1e38, 1e-4) has a finite determinant, but each
	// column's square overflows float32 to INF, and every later conversion of
	// the pose (shape, multimesh, interpolation) derives from that INF.
	if (!transform_is_sane2d(new_transform)) {
		UtilityFunctions::push_error("set_bullet_transform: scale is too large to represent (its square overflows), keeping the old transform.");
		return;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size() || bullet_index >= (int)all_cached_instance_origin.size()) {
		return;
	}
	auto &curr_bullet_transf = all_cached_instance_transforms[bullet_index];
	auto &curr_bullet_origin = all_cached_instance_origin[bullet_index];

	const Vector2 origin_delta = new_transform.get_origin() - curr_bullet_origin;

	// Inside the scale-in window the basis is the full-grown size (drawn at
	// the growth so far).
	Transform2D drawn = new_transform;
	const real_t growth = scale_in_growth();
	if (growth != (real_t)1.0) {
		drawn.columns[0] *= growth;
		drawn.columns[1] *= growth;
	}
	curr_bullet_transf = drawn;
	curr_bullet_origin = new_transform.get_origin();
	note_jump(bullet_index);
	escort_lead_jump(bullet_index, origin_delta);
	note_bullet_basis_grew(drawn);
	// rotate_only_textures keeps the hitbox's own (frozen) rotation: it takes
	// the new scale like set_bullet_scale gives it (handedness kept).
	if (rotate_only_textures && bullet_index < (int)all_cached_shape_transforms.size()) {
		Transform2D &shape = all_cached_shape_transforms[bullet_index];
		const Vector2 scale = drawn.get_scale();
		const real_t det_sign = shape.determinant() < 0.0 ? (real_t)-1.0 : (real_t)1.0;
		shape.columns[0] = safe_normalized2d(shape.columns[0]) * scale.x;
		shape.columns[1] = safe_normalized2d(shape.columns[1]) * (Math::abs(scale.y) * det_sign);
	}

	// The attachment shifts by the jump (stick-relative ones recompute).
	present_bullet_transform(bullet_index, origin_delta);

	// Update direction if requested. A direction curve owns the direction, so
	// skip just this part (the transform itself is still applied above).
	if (set_direction_based_on_transform) {
		bool direction_owned_by_curve = shared_bullet_curves_data.is_valid() && (shared_bullet_curves_data->x_direction_curve.is_valid() || shared_bullet_curves_data->y_direction_curve.is_valid());
		BulletCurvesData2D *transform_curves_data = direction_owned_by_curve ? nullptr : find_bullet_curves_data_ptr(bullet_index);
		if (transform_curves_data != nullptr && (transform_curves_data->x_direction_curve.is_valid() || transform_curves_data->y_direction_curve.is_valid())) {
			direction_owned_by_curve = true;
		}
		if (direction_owned_by_curve) {
			UtilityFunctions::push_warning("set_bullet_transform was asked to derive the direction while a direction curve is assigned. The curve owns the direction, so it was left alone. Set the curve to null first if you want the transform to steer.");
		} else {
			// Strip the volley-wide texture offset like the tick's adjust
			// path does: the instance basis carries it, the logical
			// direction must not.
			Vector2 new_direction = Vector2(1, 0).rotated(curr_bullet_transf.get_rotation() - cache_texture_rotation_radians);
			if (bullet_index >= 0 && bullet_index < (int)all_cached_direction.size() && bullet_index < (int)all_cached_velocity.size() && bullet_index < (int)all_cached_speed.size()) {
				all_cached_direction[bullet_index] = safe_normalized2d(new_direction);
				refresh_cached_velocity(bullet_index);
			}
		}
	}
}

TypedArray<Transform2D> BulletVolley2D::all_bullets_get_transforms(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<Transform2D>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_transforms", [&](int i) { return get_bullet_transform(i); });
}

void BulletVolley2D::all_bullets_set_transforms(const Transform2D &new_transform, bool set_direction_based_on_transform, int bullet_index_start, int bullet_index_end_inclusive) {
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_transforms", [&](int i) { set_bullet_transform(i, new_transform, set_direction_based_on_transform); });
}

Vector2 BulletVolley2D::get_bullet_scale(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "get_bullet_scale") || bullet_index >= (int)all_cached_instance_transforms.size()) {
		return Vector2(1, 1);
	}
	return all_cached_instance_transforms[bullet_index].get_scale();
}

// Scale-in: one uniform factor per volley (its bullets spawned together), so
// each tick of the window multiplies every bullet's basis by the growth since
// the last tick: a rotated, mirrored or randomized bullet keeps its shape, and
// the shape (hitbox) follows through the placement in move_bullets.
void BulletVolley2D::step_scale_in(double delta) {
	scale_in_elapsed += delta;
	const double progress = scale_in_sec > 0.0 ? Math::min(scale_in_elapsed / scale_in_sec, 1.0) : 1.0;
	const double target = scale_in_from + (1.0 - scale_in_from) * progress;
	const real_t k = (real_t)(target / scale_in_applied);
	scale_in_applied = target;
	if (progress >= 1.0) {
		scale_in_active = false;
	}
	if (!Math::is_finite(k) || k == (real_t)1.0) {
		return;
	}
	const int n = MIN(amount_bullets, (int)all_cached_instance_transforms.size());
	// rotate_only_textures keeps the shape's own (frozen) basis: scaled too.
	const bool own_shape_basis = rotate_only_textures && (int)all_cached_shape_transforms.size() >= n;
	for (int i = 0; i < n; ++i) {
		Transform2D &t = all_cached_instance_transforms[i];
		t.columns[0] *= k;
		t.columns[1] *= k;
		if (own_shape_basis) {
			Transform2D &s = all_cached_shape_transforms[i];
			s.columns[0] *= k;
			s.columns[1] *= k;
		}
	}
	if (graze_zone_slots > 0) {
		graze_bullet_scale *= k; // every bullet grew by k: the bound grows with them
	}
}

void BulletVolley2D::set_bullet_scale(int bullet_index, const Vector2 &new_scale) {
	if (!validate_bullet_index(bullet_index, "set_bullet_scale")) {
		return;
	}
	if (!is_finite_real2d(new_scale.x) || !is_finite_real2d(new_scale.y) || Math::abs(new_scale.x) < (real_t)0.0001 || Math::abs(new_scale.y) < (real_t)0.0001) {
		UtilityFunctions::push_error("set_bullet_scale: new_scale must be finite and non-zero on both axes, keeping the old scale.");
		return;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size()) {
		return;
	}
	// Each column keeps its heading; get_scale() reports y signed by the
	// determinant, so the same sign brings get()/set() back to identity.
	// Inside the scale-in window new_scale is the full-grown size: drawn at
	// the growth so far, the window carries it the rest of the way.
	const real_t growth = scale_in_growth();
	auto rescaled = [&](const Transform2D &t) {
		const real_t det_sign = t.determinant() < 0.0 ? (real_t)-1.0 : (real_t)1.0;
		Transform2D out = t;
		out.columns[0] = safe_normalized2d(t.columns[0]) * (new_scale.x * growth);
		out.columns[1] = safe_normalized2d(t.columns[1]) * (new_scale.y * det_sign * growth);
		return out;
	};
	const Transform2D scaled = rescaled(all_cached_instance_transforms[bullet_index]);
	// The spawn scale sizes the hitbox in both modes; with rotate_only_textures
	// the shape keeps its own (frozen) rotation, so it is rescaled separately.
	const bool own_shape_basis = rotate_only_textures && bullet_index < (int)all_cached_shape_transforms.size();
	const Transform2D shape_scaled = own_shape_basis ? rescaled(all_cached_shape_transforms[bullet_index]) : Transform2D();
	if (!is_transform_invertible_safe(scaled) || (own_shape_basis && !is_transform_invertible_safe(shape_scaled))) {
		UtilityFunctions::push_error("set_bullet_scale: the scaled transform would be singular, keeping the old scale.");
		return;
	}
	// Finite is not enough (see set_bullet_transform): a (1e38, 1e-4) pair is
	// finite with a finite determinant, but its column squares overflow
	// float32 to INF.
	if (!transform_is_sane2d(scaled) || (own_shape_basis && !transform_is_sane2d(shape_scaled))) {
		UtilityFunctions::push_error("set_bullet_scale: new_scale is too large to represent (its square overflows), keeping the old scale.");
		return;
	}
	all_cached_instance_transforms[bullet_index] = scaled;
	note_bullet_basis_grew(scaled);
	if (own_shape_basis) {
		all_cached_shape_transforms[bullet_index] = shape_scaled;
	}
	present_bullet_transform(bullet_index, Vector2(0, 0));
}

TypedArray<Vector2> BulletVolley2D::all_bullets_get_scale(int bullet_index_start, int bullet_index_end_inclusive) const {
	return collect_range<TypedArray<Vector2>>(bullet_index_start, bullet_index_end_inclusive, "all_bullets_get_scale", [&](int i) { return get_bullet_scale(i); });
}

void BulletVolley2D::all_bullets_set_scale(const Vector2 &new_scale, int bullet_index_start, int bullet_index_end_inclusive) {
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_scale", [&](int i) { set_bullet_scale(i, new_scale); });
}

void BulletVolley2D::set_bullet_direction_towards_position(int bullet_index, const Vector2 &target_position) {
	if (!validate_bullet_index(bullet_index, "set_bullet_direction_towards_position")) {
		return;
	}
	if (!target_position.is_finite()) {
		UtilityFunctions::push_error("set_bullet_direction_towards_position: target_position must be finite.");
		return;
	}

	if (direction_curve_owns_direction(bullet_index)) {
		return;
	}

	if (bullet_index < 0 || bullet_index >= (int)all_cached_direction.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_instance_origin.size()) {
		return;
	}
	const Vector2 to_target = target_position - all_cached_instance_origin[bullet_index];
	if (to_target.length_squared() < 0.000001) {
		UtilityFunctions::push_error("set_bullet_direction_towards_position: bullet is already at the target position, keeping the old direction.");
		return;
	}
	all_cached_direction[bullet_index] = safe_normalized2d(to_target);
	refresh_cached_velocity(bullet_index);
}

void BulletVolley2D::all_bullets_set_direction_towards_position(const Vector2 &target_position, int bullet_index_start, int bullet_index_end_inclusive) {
	// A shared direction curve owns every bullet: one warning, not one per bullet.
	if (target_position.is_finite() && shared_bullet_curves_data.is_valid() && (shared_bullet_curves_data->x_direction_curve.is_valid() || shared_bullet_curves_data->y_direction_curve.is_valid())) {
		if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_direction_towards_position")) {
			return;
		}
		if (bullet_index_start <= bullet_index_end_inclusive) {
			direction_curve_owns_direction(bullet_index_start);
		}
		return;
	}
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_direction_towards_position", [&](int i) { set_bullet_direction_towards_position(i, target_position); });
}

void BulletVolley2D::set_bullet_direction_towards_node2d(int bullet_index, const Node2D *target_node) {
	if (!validate_bullet_index(bullet_index, "set_bullet_direction_towards_node2d")) {
		return;
	}

	if (target_node == nullptr) {
		UtilityFunctions::push_error("The target_node provided to set_bullet_direction_towards_node2d is null. Cannot set direction towards a null node.");
		return;
	}

	const Vector2 target_position = target_node->get_global_position();
	if (!target_position.is_finite()) {
		UtilityFunctions::push_error("set_bullet_direction_towards_node2d: target position must be finite.");
		return;
	}
	if (direction_curve_owns_direction(bullet_index)) {
		return;
	}
	if (bullet_index < 0 || bullet_index >= (int)all_cached_direction.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_instance_origin.size()) {
		return;
	}
	const Vector2 to_node = target_position - all_cached_instance_origin[bullet_index];
	if (to_node.length_squared() < 0.000001) {
		UtilityFunctions::push_error("set_bullet_direction_towards_node2d: bullet is already at the target position, keeping the old direction.");
		return;
	}
	all_cached_direction[bullet_index] = safe_normalized2d(to_node);
	refresh_cached_velocity(bullet_index);
}

void BulletVolley2D::all_bullets_set_direction_towards_node2d(const Node2D *target_node, int bullet_index_start, int bullet_index_end_inclusive) {
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_direction_towards_node2d")) {
		return;
	}

	if (target_node == nullptr) {
		UtilityFunctions::push_error("The target_node provided to all_bullets_set_direction_towards_node2d is null. Cannot set direction towards a null node.");
		return;
	}

	const Vector2 target_position = target_node->get_global_position();

	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		set_bullet_direction_towards_position(i, target_position);
	}
}

void BulletVolley2D::set_bullet_texture_rotation_towards_position(int bullet_index, const Vector2 &target_position) {
	if (!validate_bullet_index(bullet_index, "set_bullet_texture_rotation_towards_position")) {
		return;
	}
	if (!target_position.is_finite()) {
		UtilityFunctions::push_error("set_bullet_texture_rotation_towards_position: target_position must be finite.");
		return;
	}
	if (bullet_index >= (int)all_cached_instance_transforms.size() || bullet_index >= (int)all_cached_instance_origin.size()) {
		return;
	}

	Transform2D &transf = all_cached_instance_transforms[bullet_index];

	Vector2 pos = all_cached_instance_origin[bullet_index];
	const Vector2 to_target = target_position - pos;
	if (to_target.length_squared() < 0.000001) {
		UtilityFunctions::push_error("set_bullet_texture_rotation_towards_position: bullet is already at the target position, keeping the old rotation.");
		return;
	}
	Vector2 dir = safe_normalized2d(to_target);
	real_t angle = Math::atan2(dir.y, dir.x);

	// Compose with the volley-wide texture offset like the spawn path does
	// (generate_texture_transform adds cache_texture_rotation_radians):
	// without it the visual faces the target while the physics shape
	// (synced with -cache stripped) sits off by exactly the offset, and
	// adjust_direction_based_on_rotation re-derives a wrong direction.
	Vector2 scale = transf.get_scale();
	transf.set_rotation_and_scale(angle + cache_texture_rotation_radians, scale);
	transf.set_origin(pos);
	present_bullet_transform(bullet_index, Vector2(0, 0));
}

void BulletVolley2D::all_bullets_set_texture_rotation_towards_position(const Vector2 &target_position, int bullet_index_start, int bullet_index_end_inclusive) {
	for_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_texture_rotation_towards_position", [&](int i) { set_bullet_texture_rotation_towards_position(i, target_position); });
}

void BulletVolley2D::set_bullet_texture_rotation_towards_node2d(int bullet_index, const Node2D *target_node) {
	if (!validate_bullet_index(bullet_index, "set_bullet_texture_rotation_towards_node2d")) {
		return;
	}

	if (target_node == nullptr) {
		UtilityFunctions::push_error("The target_node provided to set_bullet_texture_rotation_towards_node2d is null. Cannot set texture rotation towards a null node.");
		return;
	}

	const Vector2 target_position = target_node->get_global_position();
	set_bullet_texture_rotation_towards_position(bullet_index, target_position);
}

void BulletVolley2D::all_bullets_set_texture_rotation_towards_node2d(const Node2D *target_node, int bullet_index_start, int bullet_index_end_inclusive) {
	if (!ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_set_texture_rotation_towards_node2d")) {
		return;
	}

	if (target_node == nullptr) {
		UtilityFunctions::push_error("The target_node provided to all_bullets_set_texture_rotation_towards_node2d is null. Cannot set texture rotation towards a null node.");
		return;
	}

	const Vector2 target_position = target_node->get_global_position();

	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		set_bullet_texture_rotation_towards_position(i, target_position);
	}
}

void BulletVolley2D::set_up_movement_data(const TypedArray<BulletSpeedData2D> &new_speed_data, bool tile_short_arrays) {
	int speed_data_size = new_speed_data.size();

	// Ensure vectors are the correct size before we start indexing
	if ((int)all_cached_speed.size() != amount_bullets) {
		all_cached_speed.resize(amount_bullets);
		all_cached_max_speed.resize(amount_bullets);
		all_cached_acceleration.resize(amount_bullets);
		all_cached_direction.resize(amount_bullets);
		all_cached_velocity.resize(amount_bullets);
	}
	has_per_bullet_speed_data.assign(amount_bullets, 0);
	// Fresh ballistics every seed - leftover fall speed from the last owner would make the new volley drop instantly.
	all_gravity_velocity.assign(amount_bullets, Vector2(0, 0));

	// Strict rule: entry i drives bullet i only. Slots past the end keep
	// zeros here and fall back to shared afterwards (see the gap filler
	// below). With the tile checkbox, short arrays wrap (i % size).
	const bool exact_speed = (speed_data_size == amount_bullets);
	const bool tiled_speed = tile_short_arrays && speed_data_size > 0 && !exact_speed;
	Ref<BulletSpeedData2D> fallback_data;

	if (!exact_speed) {
		if (tiled_speed && speed_data_size > 0) {
			fallback_data = new_speed_data[0];
		}
		if (speed_data_size != 0 && speed_data_size < amount_bullets && !tile_short_arrays) {
			WarnOnce2D::warn(warn_data_id, 5u, speed_data_size, amount_bullets, "BulletVolley2D: all_bullet_speed_data size (" + String::num_int64(speed_data_size) + ") != bullets (" + String::num_int64(amount_bullets) + "); uncovered bullets fall back to shared/default" + String(" (check tile_all_bullet_speed_data to wrap, or provide one entry per bullet)."));
		}

		// In case no speed data was provided at all, create a default one (everything set to 0 by default)
		if (fallback_data.is_null()) {
			fallback_data.instantiate();
		}
	}

	for (int i = 0; i < amount_bullets; ++i) {
		const real_t rot = all_cached_shape_transforms[i].get_rotation();

		Ref<BulletSpeedData2D> data = fallback_data;
		// True only when this slot reads an entry the USER authored (exact,
		// tiled, or in-range short array). A synthesized default below is not
		// a user intent, so it must not claim presence - otherwise a volley
		// with no per-bullet speed data at all would freeze permanently
		// instead of picking up shared speed.
		bool user_authored_entry = false;

		if (exact_speed) {
			data = new_speed_data[i];
			user_authored_entry = true;
		} else if (tiled_speed && speed_data_size > 0) {
			data = new_speed_data[i % speed_data_size];
			user_authored_entry = true;
		} else if (i >= 0 && i < speed_data_size) {
			data = new_speed_data[i];
			user_authored_entry = true;
		}

		// Extract values with null safety
		real_t s = 0.0, m = 0.0, acc = 0.0;

		if (data.is_valid()) {
			s = data->speed;
			m = data->max_speed;
			acc = data->acceleration;
		}

		// Non-finite values would poison the tick path, so fail open to zeros like a missing entry.
		bool valid_entry = user_authored_entry && data.is_valid();
		if (!Math::is_finite(s) || !Math::is_finite(m) || !Math::is_finite(acc)) {
			UtilityFunctions::push_error("BulletVolley2D movement data contains NaN/Inf, using zeros for bullet index " + String::num_int64(i) + ".");
			s = 0.0;
			m = 0.0;
			acc = 0.0;
			valid_entry = false;
		}

		// Overwrite existing memory slots
		all_cached_speed[i] = s;
		all_cached_max_speed[i] = m;
		all_cached_acceleration[i] = acc;
		// Explicit presence: a VALID entry (even all-zero "don't move") must
		// never be mistaken for a gap by the shared fallback below.
		has_per_bullet_speed_data[i] = valid_entry ? 1 : 0;

		Vector2 dir = Vector2(Math::cos(rot), Math::sin(rot));
		all_cached_direction[i] = dir;
		all_cached_velocity[i] = within_real2d((dir * s) + bullet_drift(i));
	}
}

void BulletVolley2D::apply_shared_speed_fallback(const Ref<BulletSpeedData2D> &shared) {
	if (shared.is_null() || !Math::is_finite(shared->speed) || !Math::is_finite(shared->max_speed) || !Math::is_finite(shared->acceleration)) {
		UtilityFunctions::push_error("BulletVolley2D shared_bullet_speed_data contains NaN/Inf, ignoring shared fallback.");
		return;
	}
	if ((int)all_cached_speed.size() != amount_bullets) {
		return;
	}
	// The vector is sized in set_up_movement_data, but the fallback can also
	// run on a volley whose movement data was never seeded (or was cleared), so
	// normalize the size here rather than trusting the seed path.
	if ((int)has_per_bullet_speed_data.size() != amount_bullets) {
		has_per_bullet_speed_data.assign(amount_bullets, 0);
	}
	for (int i = 0; i < amount_bullets; ++i) {
		// Presence, not a zero-triple test. Bit 1 covers BOTH a valid per-bullet
		// entry and a slot this fallback already filled, so shared data never
		// overwrites a deliberate all-zero ("don't move") and never re-fills.
		// Bit 0 is a genuine gap (invalid entry, or never seeded).
		if (has_per_bullet_speed_data[i]) {
			continue;
		}
		if (shared->speed == 0.0 && shared->max_speed == 0.0 && shared->acceleration == 0.0) {
			continue;
		}
		all_cached_speed[i] = shared->speed;
		all_cached_max_speed[i] = shared->max_speed;
		all_cached_acceleration[i] = shared->acceleration;
		// Fill-once: mark the slot so a later set_shared_* does not re-apply.
		has_per_bullet_speed_data[i] = 1;
		// Derive a heading ONLY for an unseeded slot (a zero direction): the
		// spawn seed already set the same value from the same rotation
		// (set_up_movement_data), and a LIVE fill must keep the heading the
		// bullet steered onto - resetting it would contradict the documented
		// "a write keeps the direction" composition.
		const Vector2 dir0 = all_cached_direction[i];
		if (dir0.x * dir0.x + dir0.y * dir0.y < (real_t)0.5) {
			const real_t rot = (i >= 0 && i < (int)all_cached_shape_transforms.size()) ? all_cached_shape_transforms[i].get_rotation() : 0.0;
			all_cached_direction[i] = Vector2(Math::cos(rot), Math::sin(rot));
		}
		// The documented composition (direction x speed + drift + fall speed):
		// a gravity volley whose slots are filled late must keep its fall.
		refresh_cached_velocity(i);
	}
}

void BulletVolley2D::apply_shared_rotation_fallback(const Ref<BulletRotationData2D> &shared, bool new_rotate_only_textures) {
	if (shared.is_null() || !Math::is_finite(shared->rotation_speed) || !Math::is_finite(shared->max_rotation_speed) || !Math::is_finite(shared->rotation_acceleration)) {
		UtilityFunctions::push_error("BulletVolley2D shared_bullet_rotation_data contains NaN/Inf, ignoring shared fallback.");
		return;
	}
	// No rotation seeded at all (empty array path): shared seeds everything.
	// Fan out to all N slots directly (a 1-entry set_rotation_data call
	// would only cover slot 0 under strict indexing). This also activates
	// rotation so the tick spins every slot, not just slot 0.
	if (!is_rotation_data_active) {
		if ((int)all_rotation_speed.size() != amount_bullets) {
			visit_rotation_trio([&](std::vector<real_t> &v) { v.assign(amount_bullets, 0.0); });
		}
		has_per_bullet_rotation_data.assign(amount_bullets, 1);
		for (int i = 0; i < amount_bullets; ++i) {
			all_rotation_speed[i] = shared->rotation_speed;
			all_max_rotation_speed[i] = shared->max_rotation_speed;
			all_rotation_acceleration[i] = shared->rotation_acceleration;
		}
		is_rotation_data_active = true;
		rotate_only_textures = new_rotate_only_textures;
		return;
	}
	// Rotation active from per-bullet seeding: only fill slots the seed marked
	// as gaps. Presence, not a zero-triple test - a valid all-zero entry
	// ("no spin") must survive, and a slot this fallback already filled must
	// not be re-filled.
	if ((int)all_rotation_speed.size() != amount_bullets) {
		return;
	}
	if ((int)has_per_bullet_rotation_data.size() != amount_bullets) {
		has_per_bullet_rotation_data.assign(amount_bullets, 0);
	}
	bool filled_any = false;
	for (int i = 0; i < amount_bullets; ++i) {
		if (has_per_bullet_rotation_data[i]) {
			continue;
		}
		if (shared->rotation_speed == 0.0 && shared->max_rotation_speed == 0.0 && shared->rotation_acceleration == 0.0) {
			continue;
		}
		all_rotation_speed[i] = shared->rotation_speed;
		all_max_rotation_speed[i] = shared->max_rotation_speed;
		all_rotation_acceleration[i] = shared->rotation_acceleration;
		has_per_bullet_rotation_data[i] = 1;
		filled_any = true;
	}
	// Visual follow mode only changes when the fallback actually filled
	// something; flipping it on a no-op write would silently re-target
	// shapes mid-flight.
	if (filled_any) {
		rotate_only_textures = new_rotate_only_textures;
	}
}

} // namespace BlastBullets2D
