#include "data/bullet_clash2d.hpp"

#include "core/assign_if_changed2d.hpp"
#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;
namespace BlastBullets2D {

BulletClash2D::ClashResponse BulletClash2D::get_response() const { return response; }
void BulletClash2D::set_response(ClashResponse value) {
	if (value < CLASH_BOUNCE || value > CLASH_REPORT) {
		UtilityFunctions::push_error("BulletClash2D: response must be 0 (Bounce), 1 (Destroy) or 2 (Report), keeping the old value.");
		return;
	}
	if (assign_if_changed2d(response, value)) {
		emit_changed();
	}
}

bool BulletClash2D::store_mask(uint32_t &field, int64_t value, const char *property_name) {
	if (value < 0 || value > (int64_t)UINT32_MAX) {
		UtilityFunctions::push_error(String("BulletClash2D: ") + property_name + " must be between 0 and 4294967295 (layers 1..32), keeping the old value.");
		return false;
	}
	return assign_if_changed2d(field, (uint32_t)value);
}

int64_t BulletClash2D::get_clash_layer() const { return (int64_t)clash_layer; }
void BulletClash2D::set_clash_layer(int64_t value) {
	if (store_mask(clash_layer, value, "clash_layer")) {
		emit_changed();
	}
}

int64_t BulletClash2D::get_clash_mask() const { return (int64_t)clash_mask; }
void BulletClash2D::set_clash_mask(int64_t value) {
	if (store_mask(clash_mask, value, "clash_mask")) {
		emit_changed();
	}
}

bool BulletClash2D::get_with_same_volley() const { return with_same_volley; }
void BulletClash2D::set_with_same_volley(bool value) {
	if (assign_if_changed2d(with_same_volley, value)) {
		emit_changed();
	}
}

bool BulletClash2D::get_with_same_spawner() const { return with_same_spawner; }
void BulletClash2D::set_with_same_spawner(bool value) {
	if (assign_if_changed2d(with_same_spawner, value)) {
		emit_changed();
	}
}

real_t BulletClash2D::get_bounce_strength() const { return bounce_strength; }
void BulletClash2D::set_bounce_strength(real_t value) {
	if (!Math::is_finite(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletClash2D: bounce_strength must be finite and >= 0, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(bounce_strength, value)) {
		emit_changed();
	}
}

int BulletClash2D::get_durability() const { return durability; }
void BulletClash2D::set_durability(int value) {
	if (value < 1) {
		UtilityFunctions::push_error("BulletClash2D: durability must be at least 1, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(durability, value)) {
		emit_changed();
	}
}

real_t BulletClash2D::get_radius_scale() const { return radius_scale; }
void BulletClash2D::set_radius_scale(real_t value) {
	if (!Math::is_finite(value) || value <= 0.0 || value > 1000.0) {
		UtilityFunctions::push_error("BulletClash2D: radius_scale must be finite, > 0 and at most 1000, keeping the old value.");
		return;
	}
	if (assign_if_changed2d(radius_scale, value)) {
		emit_changed();
	}
}

TypedArray<BulletStatus2D> BulletClash2D::get_gives_statuses() const { return gives_statuses; }
void BulletClash2D::set_gives_statuses(const TypedArray<BulletStatus2D> &value) {
	const TypedArray<BulletStatus2D> old = gives_statuses; // the last holder lets go at the end
	gives_statuses = value;
	emit_changed();
}

void BulletClash2D::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_response"), &BulletClash2D::get_response);
	ClassDB::bind_method(D_METHOD("set_response", "value"), &BulletClash2D::set_response);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "response", PROPERTY_HINT_ENUM, "Bounce:0,Destroy:1,Report:2"), "set_response", "get_response");

	ClassDB::bind_method(D_METHOD("get_clash_layer"), &BulletClash2D::get_clash_layer);
	ClassDB::bind_method(D_METHOD("set_clash_layer", "value"), &BulletClash2D::set_clash_layer);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "clash_layer", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_clash_layer", "get_clash_layer");

	ClassDB::bind_method(D_METHOD("get_clash_mask"), &BulletClash2D::get_clash_mask);
	ClassDB::bind_method(D_METHOD("set_clash_mask", "value"), &BulletClash2D::set_clash_mask);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "clash_mask", PROPERTY_HINT_LAYERS_2D_PHYSICS), "set_clash_mask", "get_clash_mask");

	ClassDB::bind_method(D_METHOD("get_with_same_volley"), &BulletClash2D::get_with_same_volley);
	ClassDB::bind_method(D_METHOD("set_with_same_volley", "value"), &BulletClash2D::set_with_same_volley);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "with_same_volley"), "set_with_same_volley", "get_with_same_volley");

	ClassDB::bind_method(D_METHOD("get_with_same_spawner"), &BulletClash2D::get_with_same_spawner);
	ClassDB::bind_method(D_METHOD("set_with_same_spawner", "value"), &BulletClash2D::set_with_same_spawner);
	ADD_PROPERTY(PropertyInfo(Variant::BOOL, "with_same_spawner"), "set_with_same_spawner", "get_with_same_spawner");

	ClassDB::bind_method(D_METHOD("get_bounce_strength"), &BulletClash2D::get_bounce_strength);
	ClassDB::bind_method(D_METHOD("set_bounce_strength", "value"), &BulletClash2D::set_bounce_strength);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "bounce_strength", PROPERTY_HINT_RANGE, "0,2,0.01,or_greater"), "set_bounce_strength", "get_bounce_strength");

	ClassDB::bind_method(D_METHOD("get_durability"), &BulletClash2D::get_durability);
	ClassDB::bind_method(D_METHOD("set_durability", "value"), &BulletClash2D::set_durability);
	ADD_PROPERTY(PropertyInfo(Variant::INT, "durability", PROPERTY_HINT_RANGE, "1,100,1,or_greater"), "set_durability", "get_durability");

	ClassDB::bind_method(D_METHOD("get_radius_scale"), &BulletClash2D::get_radius_scale);
	ClassDB::bind_method(D_METHOD("set_radius_scale", "value"), &BulletClash2D::set_radius_scale);
	ADD_PROPERTY(PropertyInfo(Variant::FLOAT, "radius_scale", PROPERTY_HINT_RANGE, "0.01,4,0.01,or_greater"), "set_radius_scale", "get_radius_scale");

	ClassDB::bind_method(D_METHOD("get_gives_statuses"), &BulletClash2D::get_gives_statuses);
	ClassDB::bind_method(D_METHOD("set_gives_statuses", "value"), &BulletClash2D::set_gives_statuses);
	ADD_PROPERTY(PropertyInfo(Variant::ARRAY, "gives_statuses", PROPERTY_HINT_ARRAY_TYPE, vformat("%d/%d:BulletStatus2D", (int64_t)Variant::OBJECT, (int64_t)PROPERTY_HINT_RESOURCE_TYPE)), "set_gives_statuses", "get_gives_statuses");

	BIND_ENUM_CONSTANT(CLASH_BOUNCE);
	BIND_ENUM_CONSTANT(CLASH_DESTROY);
	BIND_ENUM_CONSTANT(CLASH_REPORT);
}

} // namespace BlastBullets2D
