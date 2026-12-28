// BulletSpawner2D: the Modifiers list (BulletModifiers2D). The list is summed
// up at the start of every shot (an array edited in place counts too); the
// pattern part changes the knobs a pattern is generated from, size and speed
// reach the shot's own bullets, the rest rides in the spawner-owned copy of
// the spawn data (shot_prepare). The user's resources are never written.

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/safe_callable2d.hpp"
#include "core/transform_math2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletSpawner2D::set_modifiers(const Array &value) {
	bool freed = false;
	if (!modifiers.replace(this, value, callable_mp_safe(this, &BulletSpawner2D::_on_modifiers_changed), freed)) {
		UtilityFunctions::push_error("BulletSpawner2D: modifiers entries must be BulletModifiers2D or null, keeping the old value.");
		return;
	}
	if (!freed) {
		_on_modifiers_changed();
	}
}

uint32_t BulletSpawner2D::sum_modifiers() {
	const double size_before = modifier_sum.size_scale;
	modifier_sum = modifiers.entries.is_empty() ? BulletModifierSum2D() : BulletModifierSum2D::of(modifiers.entries);
	uint32_t changed = take_shot_modifiers(modifier_sum.shot) ? MODIFIED_PATTERN : 0;
	if (modifier_sum.size_scale != size_before) {
		changed |= MODIFIED_SIZE;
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
