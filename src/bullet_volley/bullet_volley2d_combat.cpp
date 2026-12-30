// What the bullets of a volley do to whom they hit (HitPayload2D: damage,
// statuses, an explosion) and the script API to change it in flight.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "combat/bullet_explosion2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletVolley2D::set_damage(double value) {
	if (reject_pooled_handle("set_damage")) {
		return;
	}
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("set_damage: damage must be finite and >= 0, keeping the old value.");
		return;
	}
	hits.damage = value;
}

void BulletVolley2D::set_damage_scale(double value) {
	if (reject_pooled_handle("set_damage_scale")) {
		return;
	}
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("set_damage_scale: damage_scale must be finite and >= 0, keeping the old value.");
		return;
	}
	hits.damage_scale = value;
}

void BulletVolley2D::set_hit_statuses(const TypedArray<BulletStatus2D> &value) {
	if (reject_pooled_handle("set_hit_statuses")) {
		return;
	}
	const TypedArray<BulletStatus2D> old = hits.hit_statuses; // the last holder lets go at the end
	hits.hit_statuses = value;
}

Ref<BulletExplosion2D> BulletVolley2D::get_explosion() const {
	return hits.explosion;
}

void BulletVolley2D::set_explosion(const Ref<BulletExplosion2D> &value) {
	if (reject_pooled_handle("set_explosion")) {
		return;
	}
	const Ref<BulletExplosion2D> old = hits.explosion;
	hits.explosion = value;
}

void BulletVolley2D::set_explosion_triggers(int64_t value) {
	if (reject_pooled_handle("set_explosion_triggers")) {
		return;
	}
	if ((value & ~BulletVolleyData2D::EXPLOSION_TRIGGERS) != 0) {
		UtilityFunctions::push_error("set_explosion_triggers: explosion_triggers holds an unknown trigger, keeping the old value.");
		return;
	}
	hits.explosion_triggers = value;
}

void BulletVolley2D::explode_at(int bullet_index, const Transform2D &at) {
	if (bullet_factory != nullptr && factory_alive()) {
		hits.explode(*bullet_factory, at.get_origin(), at.get_rotation(), hits.damage_scale, (uint32_t)get_collision_mask(), owner_spawner_id, gun_mask >= 0, custom_data_of(bullet_index));
	}
}

bool BulletVolley2D::explode_bullet(int bullet_index) {
	return validate_bullet_index(bullet_index, "explode_bullet") && all_bullets_explode(bullet_index, bullet_index) > 0;
}

int BulletVolley2D::all_bullets_explode(int bullet_index_start, int bullet_index_end_inclusive) {
	if (reject_pooled_handle("all_bullets_explode") || !ensure_indexes_match_amount_bullets_range(bullet_index_start, bullet_index_end_inclusive, "all_bullets_explode")) {
		return 0;
	}
	if (hits.explosion.is_null()) {
		UtilityFunctions::push_error("all_bullets_explode: these bullets have no explosion (BulletVolleyData2D.explosion or set_explosion), nothing changed.");
		return 0;
	}
	std::vector<int> going;
	for (int i = bullet_index_start; i <= bullet_index_end_inclusive; ++i) {
		if (all_bullets_enabled_set.contains(i)) {
			going.push_back(i);
		}
	}
	if (going.empty()) {
		return 0;
	}
	if (_bullet_enable_depth == 0 && !hits.explodes_on(EFFECT_ON_CLEAR)) { // else they explode as they leave
		for (const int i : going) {
			explode_at(i, all_cached_instance_transforms[(size_t)i]);
		}
	}
	return disable_bullets_bulk(going, EFFECT_ON_CLEAR, nullptr, SPLIT_CAUSE_CLEAR, false, "clear");
}

} // namespace BlastBullets2D
