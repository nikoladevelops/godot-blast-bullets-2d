// BulletSpawner2D: the Modifiers list (BulletModifiers2D). The list is summed
// up at the start of every shot (an array edited in place counts too); the
// pattern part changes the knobs a pattern is generated from, size and speed
// reach the shot's own bullets, the rest rides in the spawner-owned copy of
// the spawn data (shot_prepare). The user's resources are never written.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/live_object2d.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"
#include "core/user_code_scope2d.hpp"

using namespace godot;

namespace BlastBullets2D {

TypedArray<BulletModifiers2D> BulletSpawner2D::get_modifiers() const {
	return modifiers;
}

void BulletSpawner2D::set_modifiers(const Array &value) {
	TypedArray<BulletModifiers2D> entries;
	for (int64_t i = 0; i < value.size(); ++i) {
		const Variant &entry = value[i];
		if (entry.get_type() == Variant::NIL) {
			entries.push_back(Variant());
			continue;
		}
		BulletModifiers2D *each = live_object2d<BulletModifiers2D>(entry);
		if (each == nullptr) {
			UtilityFunctions::push_error("BulletSpawner2D: modifiers entries must be BulletModifiers2D or null, keeping the old value.");
			return;
		}
		entries.push_back(Ref<BulletModifiers2D>(each));
	}
	connect_modifiers(false);
	// Dropping the old list may destroy a script resource whose PREDELETE
	// frees this spawner: held across the store, dropped here, and nothing
	// below reads `this` when that happened (see set_graze_zones).
	const uint64_t self_id = get_instance_id();
	{
		const TypedArray<BulletModifiers2D> previous = modifiers;
		modifiers = entries;
	}
	if (user_code_freed2d(this, self_id)) {
		return;
	}
	connect_modifiers(true);
	_on_modifiers_changed();
}

void BulletSpawner2D::connect_modifiers(bool connect) {
	const Callable on_changed = callable_mp_safe(this, &BulletSpawner2D::_on_modifiers_changed);
	const StringName changed("changed");
	for (int64_t i = 0; i < modifiers.size(); ++i) {
		BulletModifiers2D *each = live_object2d<BulletModifiers2D>(modifiers[i]);
		if (each == nullptr) {
			continue;
		}
		const bool connected = each->is_connected(changed, on_changed);
		if (connect && !connected) { // the same resource twice stacks, but reports once
			each->connect(changed, on_changed);
		} else if (!connect && connected) {
			each->disconnect(changed, on_changed);
		}
	}
}

uint32_t BulletSpawner2D::sum_modifiers() {
	const BulletModifierSum2D sum = modifiers.is_empty() ? BulletModifierSum2D() : BulletModifierSum2D::of(modifiers);
	uint32_t changed = 0;
	if (!sum.same_pattern(modifier_sum)) {
		changed |= MODIFIED_PATTERN;
	}
	if (sum.size_scale != modifier_sum.size_scale) {
		changed |= MODIFIED_SIZE;
	}
	modifier_sum = sum;
	if (cadence.fire_rate != sum.fire_rate_scale) {
		cadence.fire_rate = sum.fire_rate_scale;
		cadence.clamp_wait_to_settings(); // a faster trigger never waits out the old, longer interval
	}
	return changed;
}

void BulletSpawner2D::_on_modifiers_changed() {
	const uint32_t changed = sum_modifiers();
	on_config_changed();
	if (changed & MODIFIED_PATTERN) {
		on_pattern_changed();
	} else if ((changed & MODIFIED_SIZE) && preview.draw_collision_rings) {
		rebuild_preview();
	}
}

double BulletSpawner2D::get_projectile_speed() const {
	if (spawn_data.is_null()) {
		return 0.0;
	}
	Ref<BulletSpeedData2D> speed = spawn_data->shared_bullet_speed_data;
	if (!spawn_data->all_bullet_speed_data.is_empty()) {
		speed = spawn_data->all_bullet_speed_data[0];
	}
	const BulletFactory2D *factory = get_bullet_factory();
	const double factory_time = factory != nullptr ? factory->get_time_scale() * factory->mask_time_factor(shot_collision_mask()) : 1.0;
	return speed.is_valid() ? speed->speed * modifier_sum.speed_scale * get_fired_time_factor() * factory_time : 0.0;
}

void BulletSpawner2D::sum_modifiers_for_shot() {
	// Edits of a listed resource were summed when it reported them; this
	// finds what a script did to the array in place.
	if (sum_modifiers() & MODIFIED_PATTERN) {
		mark_pattern_dirty();
		queue_preview_rebuild(); // not now: a rebuild can run user code, and the shot goes on
	}
}

void BulletSpawner2D::apply_size_modifier(std::vector<Transform2D> &transforms) const {
	if (modifier_sum.size_scale == 1.0) {
		return;
	}
	const real_t scale = (real_t)modifier_sum.size_scale;
	for (Transform2D &t : transforms) {
		Transform2D sized = t;
		sized.columns[0] *= scale;
		sized.columns[1] *= scale;
		if (BulletVolley2D::is_transform_invertible_safe(sized)) { // else it left float32: the pattern's own size
			t = sized;
		}
	}
}

} // namespace BlastBullets2D
