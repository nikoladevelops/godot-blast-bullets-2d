// BulletVolley2D clashes: arming (clash_set_config is THE choke point), the
// script API, and the responses the factory's clash pass applies
// (bullet_factory2d_clash.cpp detects the contacts).

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/graze_targets2d.hpp"
#include "core/user_code_scope2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "factory/clash_solver2d.hpp"

using namespace godot;

namespace BlastBullets2D {

void BulletVolley2D::clash_set_config(const std::shared_ptr<ClashConfig2D> &config) {
	const bool had = clash_config != nullptr;
	const bool has = config != nullptr;
	// The old config drops last: its resource's script PREDELETE is user code
	// that may free this volley (or the factory). Every write comes first.
	std::shared_ptr<ClashConfig2D> dropped = std::move(clash_config);
	clash_config = config;
	clash_hits.clear();
	if (had != has && bullet_factory != nullptr && factory_alive()) {
		bullet_factory->clash_note_armed(has ? 1 : -1);
	}
	dropped.reset(); // nothing of this volley is touched after this
}

bool BulletVolley2D::clash_join(const Ref<BulletClash2D> &clash) {
	// A replaced Ref's script PREDELETE may free this volley: refused here
	// (finished with queue_free), so the rest runs on a live one.
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("clash_join")) {
		return false;
	}
	if (bullet_factory == nullptr || !factory_alive()) {
		UtilityFunctions::push_error("clash_join: this volley was never spawned by a BulletFactory2D, nothing changed.");
		return false;
	}
	if (clash.is_null()) {
		clash_set_config(nullptr);
		return true;
	}
	std::shared_ptr<ClashConfig2D> config(new ClashConfig2D());
	config->clash = clash;
	clash_set_config(config);
	return true;
}

void BulletVolley2D::clash_leave() {
	GuardedScope2D drop_guard(this, emit_guard);
	if (reject_pooled_handle("clash_leave")) {
		return;
	}
	clash_set_config(nullptr);
}

Ref<BulletClash2D> BulletVolley2D::get_clash() const {
	const BulletClash2D *rules = clash_rules();
	return rules != nullptr ? clash_config->clash : Ref<BulletClash2D>();
}

bool BulletVolley2D::is_clashing() const {
	return clash_rules() != nullptr;
}

int BulletVolley2D::bullet_get_clash_count(int bullet_index) const {
	if (!validate_bullet_index(bullet_index, "bullet_get_clash_count")) {
		return 0;
	}
	return bullet_index < (int)clash_hits.size() ? clash_hits[bullet_index] : 0;
}

real_t BulletVolley2D::clash_bullet_radius(int bullet_index) const {
	const Transform2D &pose = all_cached_instance_transforms[bullet_index];
	const real_t sx = pose.columns[0].x * pose.columns[0].x + pose.columns[0].y * pose.columns[0].y;
	const real_t sy = pose.columns[1].x * pose.columns[1].x + pose.columns[1].y * pose.columns[1].y;
	const real_t r = graze_shape_bound_radius2d(cached_effective_shape_type, cached_circle_radius, cached_rect_size, cached_capsule_height) * Math::sqrt(MAX(sx, sy));
	return Math::is_finite(r) && r > (real_t)0.0 ? r : (real_t)0.0;
}

real_t BulletVolley2D::get_crowd_reach() const {
	const std::vector<int> &live = all_bullets_enabled_set.get_active_indexes();
	if (live.empty() || live[0] < 0 || live[0] >= (int)all_cached_instance_transforms.size()) {
		return 0.0;
	}
	const Vector2 scale = all_cached_instance_transforms[live[0]].get_scale().abs();
	const real_t reach = shape_corner_radius() * Math::max(scale.x, scale.y) + cache_collision_shape_offset.length();
	return Math::is_finite(reach) && reach > (real_t)0.0 ? reach : (real_t)0.0;
}

void BulletVolley2D::clash_gather(ClashSolver2D &solver, uint64_t sweep) {
	const BulletClash2D *rules = clash_rules();
	ClashGroup2D group;
	group.volley = this;
	group.volley_id = get_cached_instance_id();
	group.owner_id = owner_spawner_id;
	group.life = (uint32_t)get_life_id();
	group.rules.clash_layer = rules->clash_layer;
	group.rules.clash_mask = rules->clash_mask;
	group.rules.response = (int)rules->response;
	group.rules.durability = rules->durability;
	group.rules.bounce_strength = rules->bounce_strength;
	group.rules.with_same_volley = rules->with_same_volley;
	group.rules.with_same_spawner = rules->with_same_spawner;
	for (int64_t k = 0; k < rules->gives_statuses.size(); ++k) {
		const Ref<BulletStatus2D> s = rules->gives_statuses[k];
		if (s.is_valid()) {
			group.gives_statuses.push_back(s);
		}
	}
	ClashBody2D body;
	body.group = solver.add_group(group);
	const size_t bullets = all_cached_instance_origin.size();
	const Vector2 *starts = clash_way.noted_in(sweep) ? clash_way.starts(volley_generation, bullets) : nullptr;
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i < 0 || i >= amount_bullets || i >= (int)bullets || !all_cached_instance_origin[(size_t)i].is_finite()) {
			continue;
		}
		body.radius = clash_bullet_radius(i) * rules->radius_scale;
		if (!Math::is_finite(body.radius)) {
			continue;
		}
		body.at = all_cached_instance_origin[(size_t)i];
		body.from = starts != nullptr ? starts[i] : body.at;
		body.bullet = i;
		body.hits_left = rules->durability - (i < (int)clash_hits.size() ? clash_hits[(size_t)i] : 0);
		solver.add_body(body);
	}
	clash_way.end();
}

bool BulletVolley2D::clash_bounce(int bullet_index, const Vector2 &normal, real_t strength, const Vector2 &to) {
	if (bullet_index < 0 || bullet_index >= amount_bullets || bullet_index >= (int)all_cached_direction.size() || bullet_index >= (int)all_cached_speed.size() || bullet_index >= (int)all_cached_velocity.size() || bullet_index >= (int)all_cached_instance_origin.size() || bullet_index >= (int)all_cached_instance_transforms.size()) {
		return false;
	}
	if (!all_bullets_enabled_set.contains(bullet_index) || !normal.is_finite() || normal.length_squared() < 0.00000001) {
		return false;
	}
	// A StayLocked orbit owns the displacement (same rule as wall bounces).
	if (bullet_index < (int)all_orbiting_status.size() && bullet_index < (int)all_orbiting_data.size() && all_orbiting_status[bullet_index] && all_orbiting_data[bullet_index].is_locked_orbiting && all_orbiting_data[bullet_index].lock_policy == StayLocked) {
		return false;
	}
	const Vector2 n = normal.normalized();
	Vector2 dir = all_cached_direction[bullet_index];
	real_t speed = all_cached_speed[bullet_index];
	if (!Math::is_finite((double)speed)) {
		speed = 0.0;
	}
	if (!dir.is_finite() || dir.length_squared() < 0.00000001) {
		return false; // no heading to reflect (a still bullet is only pushed by the pass)
	}
	dir = dir.normalized();
	const bool reversed = speed < 0.0;
	if (reversed) {
		dir = -dir;
		speed = -speed;
	}
	// Only a flight INTO the other one reflects; one already leaving it keeps
	// its heading (it was overtaken from behind, or the two are parting).
	Vector2 new_dir = dir;
	real_t new_speed = speed;
	if (dir.dot(n) < 0.0) {
		const Vector2 refl = (dir * speed).bounce(n) * strength;
		if (!refl.is_finite()) {
			return false;
		}
		new_speed = refl.length();
		if (!Math::is_finite((double)new_speed)) {
			return false;
		}
		new_dir = new_speed > 0.0001 ? refl / new_speed : dir;
		if (!new_dir.is_finite()) {
			new_dir = dir;
		}
	} else {
		strength = 1.0; // nothing reflected: a push only
	}
	const Vector2 stored_dir = reversed ? -new_dir : new_dir;
	const real_t stored_speed = reversed ? -new_speed : new_speed;
	if (!commit_reflection(bullet_index, n, new_dir, new_speed, stored_dir, stored_speed, strength, to.is_finite() ? to : all_cached_instance_origin[bullet_index])) {
		return false;
	}
	show_moved_bullet(bullet_index);
	sound_fire(BulletSoundData2D::SOUND_ON_BOUNCE, bullet_index, all_cached_instance_transforms[bullet_index].get_origin());
	fire_event(EFFECT_ON_BOUNCE, bullet_index, all_cached_instance_transforms[bullet_index]);
	fx_fire_oneshot(EFFECT_ON_BOUNCE, bullet_index, all_cached_instance_transforms[bullet_index]);
	return true;
}

bool BulletVolley2D::clash_hit(int bullet_index, int durability) {
	if (bullet_index < 0 || bullet_index >= amount_bullets || !all_bullets_enabled_set.contains(bullet_index) || bullet_index >= (int)all_cached_instance_transforms.size()) {
		return false;
	}
	if ((int)clash_hits.size() < amount_bullets) {
		clash_hits.resize(amount_bullets, 0);
	}
	if (clash_hits[bullet_index] < INT32_MAX) {
		++clash_hits[bullet_index];
	}
	const Transform2D impact = all_cached_instance_transforms[bullet_index];
	if (clash_hits[bullet_index] < MAX(durability, 1)) {
		// A clash it survives: the hit triggers, like a survived collision.
		sound_fire(BulletSoundData2D::SOUND_ON_HIT, bullet_index, impact.get_origin());
		sound_fire(BulletSoundData2D::SOUND_ON_ANY_HIT, bullet_index, impact.get_origin());
		fire_event(EFFECT_ON_HIT, bullet_index, impact);
		fire_event(EFFECT_ON_ANY_HIT, bullet_index, impact);
		fx_fire_oneshot(EFFECT_ON_HIT, bullet_index, impact);
		fx_fire_oneshot(EFFECT_ON_ANY_HIT, bullet_index, impact);
		return false;
	}
	// Destroyed, exactly like a killing collision: a split first (the last
	// bullet's disable releases the life), then the death triggers.
	clash_hits[bullet_index] = 0; // a later wake starts from a clean count
	const int split = split_config != nullptr ? split_capture(bullet_index, SPLIT_CAUSE_HIT, impact) : 0;
	if (!(split & SPLIT_SILENCE_DEATH)) {
		sound_fire(BulletSoundData2D::SOUND_ON_DESTROY, bullet_index, impact.get_origin());
		fire_event(EFFECT_ON_DESTROY, bullet_index, impact);
	}
	sound_fire(BulletSoundData2D::SOUND_ON_ANY_HIT, bullet_index, impact.get_origin());
	fire_event(EFFECT_ON_ANY_HIT, bullet_index, impact);
	std::vector<ExplosionCall2D> death_explosions;
	if (statuses != nullptr) {
		status_collect_death_explosions(bullet_index, impact, death_explosions);
	}
	BulletFactory2D *const factory = bullet_factory;
	const std::shared_ptr<bool> f_life = factory_life;
	const uint64_t self_id = get_instance_id();
	disable_bullet_core(bullet_index, true, false, "clash");
	status_fire_explosions(factory, f_life, death_explosions);
	if (!survived_user_code(self_id)) {
		return true; // on_bullet_disable freed this volley or the factory
	}
	if (!(split & SPLIT_SILENCE_DEATH)) {
		fx_fire_oneshot(EFFECT_ON_DESTROY, bullet_index, impact);
	}
	fx_fire_oneshot(EFFECT_ON_ANY_HIT, bullet_index, impact);
	return true;
}

} // namespace BlastBullets2D
