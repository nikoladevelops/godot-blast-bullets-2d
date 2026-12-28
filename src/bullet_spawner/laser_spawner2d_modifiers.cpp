// LaserSpawner2D: the Modifiers list (LaserModifiers2D). Summed up at the
// start of every shot (an array edited in place counts too). The pattern and
// the trigger are the base's (take_shot_modifiers); the rest rides with each
// laser as its LaserTuning2D. The user's resources are never written.

#include "bullet_spawner/laser_spawner2d.hpp"
#include "core/safe_callable2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void LaserSpawner2D::set_modifiers(const Array &value) {
	bool freed = false;
	if (!modifiers.replace(this, value, callable_mp_safe(this, &LaserSpawner2D::_on_modifiers_changed), freed)) {
		UtilityFunctions::push_error("LaserSpawner2D: modifiers entries must be LaserModifiers2D or null, keeping the old value.");
		return;
	}
	if (!freed) {
		_on_modifiers_changed();
	}
}

bool LaserSpawner2D::sum_modifiers() {
	const LaserModifierSum2D sum = modifiers.entries.is_empty() ? LaserModifierSum2D() : LaserModifierSum2D::of(modifiers.entries);
	const bool looks_different = tuning.length_scale != sum.laser.length_scale || tuning.width_scale != sum.laser.width_scale;
	tuning = sum.laser;
	return take_shot_modifiers(sum.shot) || looks_different;
}

void LaserSpawner2D::_on_modifiers_changed() {
	const bool looks_different = sum_modifiers();
	on_config_changed();
	if (looks_different) {
		on_pattern_changed();
	}
}

void LaserSpawner2D::sum_modifiers_for_shot() {
	// Edits of a listed resource were summed when it reported them; this
	// finds what a script did to the array in place.
	if (sum_modifiers()) {
		mark_pattern_dirty();
		queue_preview_rebuild(); // not now: a rebuild can run user code, and the shot goes on
	}
}

} // namespace BlastBullets2D
