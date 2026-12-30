#include "combat/hit_payload2d.hpp"

#include "combat/bullet_explosion2d.hpp"
#include "combat/bullet_hurtbox2d.hpp"
#include "factory/bullet_factory2d.hpp"

using namespace godot;

namespace BlastBullets2D {

HitPayload2D::HitPayload2D(int64_t p_explosion_triggers) :
		explosion_triggers(p_explosion_triggers) {}
HitPayload2D::HitPayload2D(const HitPayload2D &other) = default;
HitPayload2D &HitPayload2D::operator=(const HitPayload2D &other) = default;
HitPayload2D::~HitPayload2D() = default;

void HitPayload2D::deal_to(BulletHurtbox2D &target, double scale, uint64_t source_id) const {
	const double dealt = damage * scale;
	target.take_hit(is_finite_real2d(dealt) ? dealt : damage, hit_statuses, scale, source_id);
}

void HitPayload2D::explode(BulletFactory2D &factory, const Vector2 &at, double rotation, double scale, uint32_t mask, uint64_t source_id, bool gun_mask, const Variant &custom_data) const {
	if (!at.is_finite() || !Math::is_finite(rotation)) {
		return;
	}
	ExplosionCall2D call;
	call.explosion = explosion;
	call.position = at;
	call.rotation = rotation;
	call.damage_scale = scale;
	call.gun_mask = gun_mask;
	call.collision_mask = mask;
	call.source_id = source_id;
	call.custom_data = explosion->custom_data_or(custom_data);
	factory.set_off(call);
}

void HitPayload2D::forget() {
	const HitPayload2D old = *this; // the last holder of a status lets go at the end
	*this = HitPayload2D();
}

} // namespace BlastBullets2D
