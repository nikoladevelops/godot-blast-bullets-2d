// Shape Burst group: the pattern flies apart (or together) as one shape. The
// aim and the start are worked into the collected slots (patterns/shape_burst2d),
// so a shot, collect_spawn_transforms() and the preview agree; the speeds ride
// with the shot like the other speed factors (fire_shot).

#include "bullet_spawner/pattern_spawner2d_internal.hpp"
#include "core/transform_math2d.hpp"

using namespace godot;

namespace BlastBullets2D {

static_assert((int)BulletSpawner2D::SHAPE_BURST_OFF == (int)ShapeBurst2D::OFF && (int)BulletSpawner2D::SHAPE_BURST_GROW == (int)ShapeBurst2D::GROW && (int)BulletSpawner2D::SHAPE_BURST_SHRINK == (int)ShapeBurst2D::SHRINK, "the bound ids are the saved ones");

void BulletSpawner2D::set_shape_burst_mode(ShapeBurstMode value) {
	if (value < SHAPE_BURST_OFF || value > SHAPE_BURST_SHRINK) {
		UtilityFunctions::push_error("BulletSpawner2D: shape_burst_mode must be 0 (Off), 1 (Grow) or 2 (Shrink), keeping the old value.");
		return;
	}
	if (shape_burst.mode == (int)value) {
		return;
	}
	shape_burst.mode = (int)value;
	notify_property_list_changed(); // the other two show while it is on
	on_shape_burst_changed();
}

void BulletSpawner2D::set_shape_burst_angle_degrees(double value) {
	if (!is_finite_real2d(value)) {
		UtilityFunctions::push_error("BulletSpawner2D: shape_burst_angle_degrees must be finite, keeping the old value.");
		return;
	}
	if (shape_burst.angle_degrees != value) {
		shape_burst.angle_degrees = value;
		on_shape_burst_changed();
	}
}

void BulletSpawner2D::set_shape_burst_start_scale(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletSpawner2D: shape_burst_start_scale must be finite and >= 0, keeping the old value.");
		return;
	}
	if (shape_burst.start_scale != value) {
		shape_burst.start_scale = value;
		on_shape_burst_changed();
	}
}

void BulletSpawner2D::on_shape_burst_changed() {
	on_pattern_changed(); // where the bullets start and fly: the preview draws it
}

void BulletSpawner2D::arrange_slots(const Vector2 &middle, std::vector<Transform2D> &slots) const {
	shape_burst.apply(middle, slots, shape_burst_shares);
}

void BulletSpawner2D::apply_shape_burst_speeds(size_t count) {
	if (!shape_burst.active() || shape_burst_shares.empty() || shape_burst_shares.size() < count) {
		return;
	}
	shot_speed_factors.resize(count, (real_t)1.0);
	for (size_t i = 0; i < count; ++i) {
		shot_speed_factors[i] *= shape_burst_shares[i];
	}
}

} // namespace BlastBullets2D
