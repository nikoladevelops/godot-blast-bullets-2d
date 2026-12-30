#include "data/shot_modifiers2d.hpp"

#include "core/transform_math2d.hpp"
#include "patterns/pattern_inputs2d.hpp"
#include "patterns/pattern_knobs2d.hpp"

#include <algorithm>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

void scale_modifier_by(double &total, double value) {
	const double product = total * value;
	if (is_finite_real2d(product) && (real_t)product > 0.0f) {
		total = product;
	}
}

void scale_modifier_down_to_0(double &total, double value) {
	if (value == 0.0) {
		total = 0.0;
	} else if (total > 0.0) {
		scale_modifier_by(total, value);
	}
}

double damage_scale_product(double a, double b) {
	return std::min(a * b, (double)std::numeric_limits<real_t>::max());
}

void scale_damage_modifier(double &total, double value) {
	const double product = damage_scale_product(total, value);
	if (value == 0.0 || (real_t)product > 0.0f) {
		total = product;
	}
}

int clamp_modifier_to_int(int64_t value, int64_t lowest) {
	return (int)Math::clamp(value, lowest, (int64_t)INT32_MAX);
}

void ShotModifierSum2D::add(double each_amount_scale, int64_t each_extra, double each_spread_scale, double each_min_angle, double each_fire_rate) {
	scale_modifier_by(amount_scale, each_amount_scale);
	extra_amount += each_extra;
	scale_modifier_by(spread_scale, each_spread_scale);
	min_angle_degrees = MAX(min_angle_degrees, each_min_angle);
	scale_modifier_by(fire_rate_scale, each_fire_rate);
}

int ShotModifierSum2D::amount(int unmodified) const {
	const int limit = pattern_max_bullets();
	const double scaled = Math::round((double)unmodified * amount_scale); // clamped as a double: an int cast past its range is undefined
	const int64_t total = (int64_t)Math::clamp(scaled, 1.0, (double)MAX(limit, 1)) + extra_amount;
	return (int)Math::clamp(total, (int64_t)1, (int64_t)MAX(limit, 1));
}

double ShotModifierSum2D::spread(double radians, int amount) const {
	const double scaled = radians * spread_scale;
	if (min_angle_degrees <= 0.0 || amount < 2) {
		return is_finite_real2d(scaled) ? scaled : radians;
	}
	// Never narrower than the smallest angle between two neighbors asks for,
	// which itself never opens past an even circle.
	const double wanted = Math::min(Math::deg_to_rad(min_angle_degrees) * (amount - 1), Math::TAU * (amount - 1) / amount);
	const double widened = Math::abs(scaled) >= wanted ? scaled : (scaled < 0.0 ? -wanted : wanted);
	return is_finite_real2d(widened) ? widened : radians;
}

void ShotModifierSum2D::apply_to_pattern(PatternKnobs2D &knobs) const {
	knobs.helper_bullets_amount = amount(knobs.helper_bullets_amount);
	knobs.helper_fan_spread = spread(knobs.helper_fan_spread, knobs.helper_bullets_amount);
	knobs.helper_aimed_spread = spread(knobs.helper_aimed_spread, knobs.helper_bullets_amount);
}

} // namespace BlastBullets2D
