#include "data/bullet_modifiers2d.hpp"

#include "core/assign_if_changed2d.hpp"
#include "core/live_object2d.hpp"
#include "core/transform_math2d.hpp"
#include "data/bullet_volley_data2d.hpp"
#include "patterns/pattern_inputs2d.hpp"
#include "patterns/pattern_knobs2d.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cfloat>

using namespace godot;

namespace BlastBullets2D {

void BulletModifiers2D::store_scale(double &field, double value, const char *property_name) {
	if (!is_finite_real2d(value) || !((real_t)value > 0.0f)) {
		UtilityFunctions::push_error(String("BulletModifiers2D: ") + property_name + " must be finite and > 0, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(field, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_enabled(bool value) {
	if (assign_if_changed2d(enabled, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_bullets_scale(double value) {
	store_scale(bullets_scale, value, "bullets_scale");
}

void BulletModifiers2D::set_extra_bullets(int value) {
	if (assign_if_changed2d(extra_bullets, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_spread_scale(double value) {
	store_scale(spread_scale, value, "spread_scale");
}

void BulletModifiers2D::set_min_bullet_angle_degrees(double value) {
	if (!Math::is_finite(value) || value < 0.0 || value > 360.0) {
		UtilityFunctions::push_error("BulletModifiers2D: min_bullet_angle_degrees must be between 0 and 360 (0 = off), keeping the old value.");
		return;
	}
	if (assign_if_changed2d(min_bullet_angle_degrees, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_fire_rate_scale(double value) {
	store_scale(fire_rate_scale, value, "fire_rate_scale");
}

void BulletModifiers2D::set_size_scale(double value) {
	store_scale(size_scale, value, "size_scale");
}

void BulletModifiers2D::set_speed_scale(double value) {
	store_scale(speed_scale, value, "speed_scale");
}

void BulletModifiers2D::set_life_time_scale(double value) {
	store_scale(life_time_scale, value, "life_time_scale");
}

void BulletModifiers2D::set_custom_data(const Ref<Resource> &value) {
	if (value.ptr() == (Resource *)this) {
		UtilityFunctions::push_error("BulletModifiers2D: custom_data can't be the modifiers themselves, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(custom_data, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_extra_hits(int value) {
	if (assign_if_changed2d(extra_hits, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_extra_bounces(int value) {
	if (value < 0) {
		UtilityFunctions::push_error("BulletModifiers2D: extra_bounces must be >= 0, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(extra_bounces, value)) {
		emit_changed();
	}
}

void BulletModifiers2D::set_bounce_mask(int64_t value) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		UtilityFunctions::push_error("BulletModifiers2D: bounce_mask must be between 0 and 4294967295, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(bounce_mask, (uint32_t)value)) {
		emit_changed();
	}
}

namespace {

// A product that leaves float32 (thousands of stacked scales) stops growing
// instead of turning a shot into INF or nothing.
void scale_by(double &total, double value) {
	const double product = total * value;
	if (is_finite_real2d(product) && (real_t)product > 0.0f) {
		total = product;
	}
}

int clamp_to_int(int64_t value, int64_t lowest) {
	return (int)Math::clamp(value, lowest, (int64_t)INT32_MAX);
}

} // namespace

BulletModifierSum2D BulletModifierSum2D::of(const Array &modifiers) {
	BulletModifierSum2D sum;
	const int64_t count = modifiers.size();
	for (int64_t i = 0; i < count; ++i) {
		const BulletModifiers2D *each = live_object2d<BulletModifiers2D>(modifiers[i]);
		if (each == nullptr || !each->enabled) {
			continue;
		}
		scale_by(sum.bullets_scale, each->bullets_scale);
		sum.extra_bullets += each->extra_bullets;
		scale_by(sum.spread_scale, each->spread_scale);
		sum.min_bullet_angle_degrees = MAX(sum.min_bullet_angle_degrees, each->min_bullet_angle_degrees);
		scale_by(sum.fire_rate_scale, each->fire_rate_scale);
		scale_by(sum.size_scale, each->size_scale);
		scale_by(sum.speed_scale, each->speed_scale);
		scale_by(sum.life_time_scale, each->life_time_scale);
		if (each->custom_data.is_valid()) {
			sum.custom_data_id = each->custom_data->get_instance_id();
		}
		sum.extra_hits += each->extra_hits;
		sum.extra_bounces += each->extra_bounces;
		sum.bounce_mask |= each->bounce_mask;
	}
	return sum;
}

int BulletModifierSum2D::bullets(int amount) const {
	const int limit = pattern_max_bullets();
	const double scaled = Math::round((double)amount * bullets_scale); // clamped as a double: an int cast past its range is undefined
	const int64_t total = (int64_t)Math::clamp(scaled, 1.0, (double)MAX(limit, 1)) + extra_bullets;
	return (int)Math::clamp(total, (int64_t)1, (int64_t)MAX(limit, 1));
}

double BulletModifierSum2D::spread(double radians, int amount) const {
	const double scaled = radians * spread_scale;
	if (min_bullet_angle_degrees <= 0.0 || amount < 2) {
		return is_finite_real2d(scaled) ? scaled : radians;
	}
	// Never narrower than the smallest angle between two neighbors asks for,
	// which itself never opens past an even circle.
	const double wanted = Math::min(Math::deg_to_rad(min_bullet_angle_degrees) * (amount - 1), Math::TAU * (amount - 1) / amount);
	const double widened = Math::abs(scaled) >= wanted ? scaled : (scaled < 0.0 ? -wanted : wanted);
	return is_finite_real2d(widened) ? widened : radians;
}

void BulletModifierSum2D::apply_to_pattern(PatternKnobs2D &knobs) const {
	knobs.helper_bullets_amount = bullets(knobs.helper_bullets_amount);
	knobs.helper_fan_spread = spread(knobs.helper_fan_spread, knobs.helper_bullets_amount);
	knobs.helper_aimed_spread = spread(knobs.helper_aimed_spread, knobs.helper_bullets_amount);
}

void BulletModifierSum2D::apply_to_data(BulletVolleyData2D &copy) const {
	if (life_time_scale != 1.0) {
		scale_by(copy.max_life_time, life_time_scale);
		if (!copy.all_bullet_life_times.is_empty()) {
			PackedFloat64Array scaled = copy.all_bullet_life_times;
			double *values = scaled.ptrw();
			for (int64_t i = 0; i < scaled.size(); ++i) {
				if (values[i] > 0.0) { // an entry that is no lifetime falls back to max_life_time
					scale_by(values[i], life_time_scale);
				}
			}
			copy.all_bullet_life_times = scaled;
		}
	}
	if (custom_data_id != 0) {
		if (Resource *data = Object::cast_to<Resource>(ObjectDB::get_instance(ObjectID(custom_data_id)))) {
			copy.shared_bullets_custom_data = Ref<Resource>(data);
		}
	}
	if (copy.bullet_max_collision_count > 0) { // 0 = no hit ever kills it
		copy.bullet_max_collision_count = clamp_to_int((int64_t)copy.bullet_max_collision_count + extra_hits, 1);
	}
	if (extra_bounces > 0) {
		const bool bounced_before = copy.bounce_mask != 0;
		copy.bounce_mask = (int)((uint32_t)copy.bounce_mask | bounce_mask);
		copy.collision_mask = (int)((uint32_t)copy.collision_mask | bounce_mask);
		if (!bounced_before) {
			copy.bounce_max_count = clamp_to_int(extra_bounces, 1);
		} else if (copy.bounce_max_count > 0) { // 0 = bounces forever
			copy.bounce_max_count = clamp_to_int((int64_t)copy.bounce_max_count + extra_bounces, 1);
		}
	}
}

void BulletModifiers2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_enabled"), &BulletModifiers2D::get_enabled);
	ClassDB::bind_method(D_METHOD("set_enabled", "value"), &BulletModifiers2D::set_enabled);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "enabled"), "set_enabled", "get_enabled");

	ADD_GROUP("Pattern", "");
	ClassDB::bind_method(D_METHOD("get_bullets_scale"), &BulletModifiers2D::get_bullets_scale);
	ClassDB::bind_method(D_METHOD("set_bullets_scale", "value"), &BulletModifiers2D::set_bullets_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bullets_scale", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_bullets_scale", "get_bullets_scale");
	ClassDB::bind_method(D_METHOD("get_extra_bullets"), &BulletModifiers2D::get_extra_bullets);
	ClassDB::bind_method(D_METHOD("set_extra_bullets", "value"), &BulletModifiers2D::set_extra_bullets);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "extra_bullets", PROPERTY_HINT_RANGE, "-20,20,1,or_less,or_greater"), "set_extra_bullets", "get_extra_bullets");
	ClassDB::bind_method(D_METHOD("get_spread_scale"), &BulletModifiers2D::get_spread_scale);
	ClassDB::bind_method(D_METHOD("set_spread_scale", "value"), &BulletModifiers2D::set_spread_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "spread_scale", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_spread_scale", "get_spread_scale");
	ClassDB::bind_method(D_METHOD("get_min_bullet_angle_degrees"), &BulletModifiers2D::get_min_bullet_angle_degrees);
	ClassDB::bind_method(D_METHOD("set_min_bullet_angle_degrees", "value"), &BulletModifiers2D::set_min_bullet_angle_degrees);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "min_bullet_angle_degrees", PROPERTY_HINT_RANGE, "0,360,0.1"), "set_min_bullet_angle_degrees", "get_min_bullet_angle_degrees");

	ADD_GROUP("Shooting", "");
	ClassDB::bind_method(D_METHOD("get_fire_rate_scale"), &BulletModifiers2D::get_fire_rate_scale);
	ClassDB::bind_method(D_METHOD("set_fire_rate_scale", "value"), &BulletModifiers2D::set_fire_rate_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "fire_rate_scale", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_fire_rate_scale", "get_fire_rate_scale");

	ADD_GROUP("Bullets", "");
	ClassDB::bind_method(D_METHOD("get_size_scale"), &BulletModifiers2D::get_size_scale);
	ClassDB::bind_method(D_METHOD("set_size_scale", "value"), &BulletModifiers2D::set_size_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "size_scale", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_size_scale", "get_size_scale");
	ClassDB::bind_method(D_METHOD("get_speed_scale"), &BulletModifiers2D::get_speed_scale);
	ClassDB::bind_method(D_METHOD("set_speed_scale", "value"), &BulletModifiers2D::set_speed_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "speed_scale", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_speed_scale", "get_speed_scale");
	ClassDB::bind_method(D_METHOD("get_life_time_scale"), &BulletModifiers2D::get_life_time_scale);
	ClassDB::bind_method(D_METHOD("set_life_time_scale", "value"), &BulletModifiers2D::set_life_time_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "life_time_scale", PROPERTY_HINT_RANGE, "0.01,10,0.01,or_greater"), "set_life_time_scale", "get_life_time_scale");
	ClassDB::bind_method(D_METHOD("get_custom_data"), &BulletModifiers2D::get_custom_data);
	ClassDB::bind_method(D_METHOD("set_custom_data", "value"), &BulletModifiers2D::set_custom_data);
	ADD_PROPERTY(PropertyInfo(Variant::OBJECT, "custom_data", PROPERTY_HINT_RESOURCE_TYPE, "Resource"), "set_custom_data", "get_custom_data");

	ADD_GROUP("Hits and Bounces", "");
	ClassDB::bind_method(D_METHOD("get_extra_hits"), &BulletModifiers2D::get_extra_hits);
	ClassDB::bind_method(D_METHOD("set_extra_hits", "value"), &BulletModifiers2D::set_extra_hits);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "extra_hits", PROPERTY_HINT_RANGE, "-20,20,1,or_less,or_greater"), "set_extra_hits", "get_extra_hits");
	ClassDB::bind_method(D_METHOD("get_extra_bounces"), &BulletModifiers2D::get_extra_bounces);
	ClassDB::bind_method(D_METHOD("set_extra_bounces", "value"), &BulletModifiers2D::set_extra_bounces);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "extra_bounces", PROPERTY_HINT_RANGE, "0,20,1,or_greater"), "set_extra_bounces", "get_extra_bounces");
	ClassDB::bind_method(D_METHOD("get_bounce_mask"), &BulletModifiers2D::get_bounce_mask);
	ClassDB::bind_method(D_METHOD("set_bounce_mask", "value"), &BulletModifiers2D::set_bounce_mask);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "bounce_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_bounce_mask", "get_bounce_mask");
}

} // namespace BlastBullets2D
