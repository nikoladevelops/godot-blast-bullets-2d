#include "data/laser_modifiers2d.hpp"

#include "core/live_object2d.hpp"
#include "core/property_table2d.hpp"

using namespace godot;

namespace BlastBullets2D {

#define PROPERTY_CLASS LaserModifiers2D
#define PROPERTY_TABLE "data/laser_modifier_properties2d.inc"
#define PROPERTY_FIELD(name) name
#include "core/property_table_accessors2d.inc"
#undef PROPERTY_FIELD

void LaserModifiers2D::set_custom_data(const Ref<Resource> &value) {
	if (value.ptr() == (Resource *)this) {
		UtilityFunctions::push_error("LaserModifiers2D: custom_data can't be the modifiers themselves, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(custom_data, value)) {
		emit_changed();
	}
}

void LaserModifiers2D::set_reflect_mask(int64_t value) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		UtilityFunctions::push_error("LaserModifiers2D: reflect_mask must be between 0 and 4294967295, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(reflect_mask, (uint32_t)value)) {
		emit_changed();
	}
}

void LaserModifiers2D::_bind_methods() {
#include "core/property_table_binds2d.inc"
}

#undef PROPERTY_TABLE
#undef PROPERTY_CLASS

double LaserTuning2D::scaled(double value, double scale) {
	const double product = value * scale;
	return is_finite_real2d(product) ? product : value;
}

bool LaserTuning2D::operator==(const LaserTuning2D &o) const {
	return width_scale == o.width_scale && length_scale == o.length_scale && speed_scale == o.speed_scale && charge_time_scale == o.charge_time_scale && active_time_scale == o.active_time_scale && hit_rate_scale == o.hit_rate_scale && extra_pierces == o.extra_pierces && extra_chain_jumps == o.extra_chain_jumps && extra_reflections == o.extra_reflections && reflect_mask == o.reflect_mask && custom_data_id == o.custom_data_id;
}

LaserModifierSum2D LaserModifierSum2D::of(const Array &modifiers) {
	LaserModifierSum2D sum;
	const int64_t count = modifiers.size();
	for (int64_t i = 0; i < count; ++i) {
		const LaserModifiers2D *each = live_object2d<LaserModifiers2D>(modifiers[i]);
		if (each == nullptr || !each->enabled) {
			continue;
		}
		sum.shot.add(each->beams_scale, each->extra_beams, each->spread_scale, each->min_beam_angle_degrees, each->fire_rate_scale);
		scale_modifier_by(sum.laser.width_scale, each->width_scale);
		scale_modifier_by(sum.laser.length_scale, each->length_scale);
		scale_modifier_by(sum.laser.speed_scale, each->speed_scale);
		if (each->charge_time_scale == 0.0) {
			sum.laser.charge_time_scale = 0.0; // fires at once, whatever the others say
		} else if (sum.laser.charge_time_scale > 0.0) {
			scale_modifier_by(sum.laser.charge_time_scale, each->charge_time_scale);
		}
		scale_modifier_by(sum.laser.active_time_scale, each->active_time_scale);
		scale_modifier_by(sum.laser.hit_rate_scale, each->hit_rate_scale);
		sum.laser.extra_pierces += each->extra_pierces;
		sum.laser.extra_chain_jumps += each->extra_chain_jumps;
		sum.laser.extra_reflections += each->extra_reflections;
		sum.laser.reflect_mask |= each->reflect_mask;
		if (each->custom_data.is_valid()) {
			sum.laser.custom_data_id = each->custom_data->get_instance_id();
		}
	}
	return sum;
}

} // namespace BlastBullets2D
