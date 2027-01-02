// Explosions, the statuses of nodes that are no hurtbox, late sounds and the
// shaking camera. An explosion's picture is thrown at once (it is only drawn);
// what it does to targets and bullets waits for flush_combat in the next sweep:
// physics queries and user code.

#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "combat/bullet_hurtbox2d.hpp"
#include "core/color_math2d.hpp"
#include "core/cosmetic_rng2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "factory/bullet_factory2d_internal.hpp"
#include "factory/shape_footprint2d.hpp"

#include <godot_cpp/classes/camera2d.hpp>
#include <godot_cpp/classes/scene_tree.hpp>
#include <godot_cpp/classes/viewport.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

BulletFactory2D *BulletFactory2D::find_for(const CanvasItem &node, uint64_t &r_known_id) {
	// CanvasItems in one viewport share its World2D, even across CanvasLayers.
	// Different viewports may share a world too. Resolve that case lazily and
	// keep nothing across calls (reparenting and world changes are immediate).
	const auto *viewport = node.get_viewport();
	Ref<World2D> world;
	auto same_world = [&](const BulletFactory2D *factory) {
		if (viewport && factory->get_viewport() == viewport) {
			return true;
		}
		if (world.is_null()) {
			world = node.get_world_2d();
		}
		return factory->get_world_2d() == world;
	};
	if (r_known_id != 0) {
		BulletFactory2D *known = Object::cast_to<BulletFactory2D>(ObjectDB::get_instance(ObjectID(r_known_id)));
		if (known != nullptr && known->is_inside_tree() && !known->is_queued_for_deletion() && same_world(known)) {
			return known;
		}
		r_known_id = 0;
	}
	for (BulletFactory2D *factory : factories_in_tree) {
		if (!factory->is_queued_for_deletion() && same_world(factory)) {
			r_known_id = (uint64_t)factory->get_instance_id();
			return factory;
		}
	}
	return nullptr;
}

// ---- Later sounds ------------------------------------------------------------------

void BulletFactory2D::play_sound_later(const Ref<BulletSoundData2D> &sound, const Vector2 &position, double delay_sec, float volume_offset_db, const SoundListenerSpec2D &listener, int volley_amount) {
	if (is_tearing_down || sound.is_null()) {
		return;
	}
	CombatQueue2D::LateSound late;
	late.sound = sound;
	late.position = position;
	late.left_sec = delay_sec;
	late.volume_offset_db = volume_offset_db;
	late.listener = listener;
	late.volley_amount = volley_amount;
	combat.sounds.push_back(late);
}

// ---- Explosions --------------------------------------------------------------------

bool BulletFactory2D::explode(const Ref<BulletExplosion2D> &explosion, const Vector2 &position, double rotation, double scale, const Color &color, int64_t collision_mask, const Variant &source, const Variant &custom_data) {
	const auto refuse = [](const char *why) {
		UtilityFunctions::push_error(String("BulletFactory2D.explode: ") + why);
		return false;
	};
	if (explosion.is_null()) {
		return refuse("explosion is null, nothing explodes.");
	}
	if (!position.is_finite() || !is_finite_real2d(rotation) || !color_is_finite2d(color)) {
		return refuse("position, rotation and color must be finite, nothing explodes.");
	}
	if (!is_finite_real2d(scale) || !(scale > 0.0)) {
		return refuse("scale must be a finite number > 0, nothing explodes.");
	}
	if (collision_mask < 0 || collision_mask > (int64_t)UINT32_MAX) {
		return refuse("collision_mask must be between 0 and 4294967295, nothing explodes.");
	}
	if (is_tearing_down || !is_inside_tree()) {
		return refuse("the factory is not in the scene tree, nothing explodes.");
	}
	Object *by = nullptr;
	if (!live_argument2d<Object>(source, "BulletFactory2D.explode", "source", "Object", by)) {
		return false;
	}
	ExplosionCall2D call;
	call.explosion = explosion;
	call.position = position;
	call.rotation = rotation;
	call.scale = scale;
	call.color = color;
	call.collision_mask = collision_mask != 0 ? (uint32_t)collision_mask : UINT32_MAX;
	call.source_id = by != nullptr ? (uint64_t)by->get_instance_id() : 0;
	call.spared_id = Object::cast_to<BulletHurtbox2D>(by) != nullptr ? call.source_id : 0;
	call.custom_data = custom_data;
	return set_off(call);
}

bool BulletFactory2D::set_off(const ExplosionCall2D &asked) {
	if (is_tearing_down || !is_inside_tree() || asked.explosion.is_null()) {
		return false;
	}
	GuardedScope2D scope(this, emit_guard); // the last Ref of a part may go below
	ExplosionCall2D call = asked; // holds the explosion, whatever a handler does
	const BulletExplosion2D::Settings settings = call.explosion->read();
	if (settings.recolor) {
		call.color = settings.color;
	}
	// Only the picture: fragments fly the same way in every run.
	const double turned = call.rotation + (settings.random_rotation ? CosmeticRng2D::randf() * Math::TAU : 0.0);
	const LifeWatch watch = watch_life();
	const real_t across = (real_t)std::min(2.0 * settings.radius * call.scale, (double)std::numeric_limits<real_t>::max());
	for (int64_t i = 0; i < settings.bursts.size(); ++i) {
		const Ref<LookBurst2D> burst = settings.bursts[i];
		if (burst.is_valid()) {
			throw_burst(burst, Transform2D((real_t)turned, call.position), Vector2(across, across), Vector2(), call.color, settings.z_index, 0.0);
			if (watch.died() || !is_inside_tree()) {
				return true;
			}
		}
	}
	if (settings.sound.is_valid()) {
		SoundListenerSpec2D everybody;
		sound_offer(settings.sound.ptr(), call.position, 0.0f, everybody);
	}
	camera_shake.start(settings.shake_px, settings.shake_sec);
	if (settings.hit_stop_sec > 0.0) {
		hit_stop(settings.hit_stop_sec);
	}
	if (call.custom_data.get_type() == Variant::NIL && settings.custom_data.is_valid()) {
		call.custom_data = settings.custom_data;
	}
	call.left_sec = settings.damage_delay_sec;
	combat.explosions.push_back(call);
	return true;
}

std::vector<BulletFactory2D::BlastTarget2D> BulletFactory2D::find_targets_in_circle(const Vector2 &center, double radius, uint32_t mask) {
	std::vector<BlastTarget2D> found;
	PhysicsServer2D *server = PhysicsServer2D::get_singleton();
	PhysicsDirectSpaceState2D *space = is_inside_tree() && mask != 0 && radius > 0.0 ? server->space_get_direct_state(get_world_2d()->get_space()) : nullptr;
	if (space == nullptr) {
		return found;
	}
	const Ref<PhysicsShapeQueryParameters2D> query = sweep_query.query();
	query->set_collision_mask(mask);
	query->set_collide_with_bodies(true);
	query->set_collide_with_areas(true);
	query->set_margin(0.0);
	query->set_motion(Vector2());
	ShapeFootprint2D footprint;
	// Godot's 2D physics BVH drops rectangle queries whose half-extent exceeds float range.
	const real_t reach = (real_t)std::min(radius, 1.0e10);
	BulletCrowd2D &crowd = bullet_crowd();
	// Every shape its box touches, also behind a crowd of bullets; how far each
	// of them really is, is worked out from the shape.
	crowd.for_tiles(Rect2(center - Vector2(reach, reach), Vector2(reach, reach) * (real_t)2.0), [&](const Rect2 &tile) {
		const Vector2 half = tile.size * (real_t)0.5;
		sweep_query.set_box(half, Transform2D(0.0, tile.position + half));
		query->set_exclude(TypedArray<RID>());
		for (int turn = 0; turn < 64; ++turn) {
			const TypedArray<Dictionary> hits = crowd.intersect_shape(*this, space, query, MAX_BLAST_HITS);
			TypedArray<RID> seen = query->get_exclude();
			for (int64_t i = 0; i < hits.size(); ++i) {
				const Dictionary hit = hits[i];
				const RID rid = hit["rid"];
				const uint64_t id = (uint64_t)(int64_t)hit["collider_id"];
				CollisionObject2D *target = Object::cast_to<CollisionObject2D>(ObjectDB::get_instance(ObjectID(id)));
				const Area2D *area = Object::cast_to<Area2D>(target);
				if (target == nullptr || (area != nullptr && !area->is_monitorable()) || hit_target_gone2d(target)) {
					continue;
				}
				const bool is_area = area != nullptr;
				const Transform2D stands = is_area ? server->area_get_transform(rid) : (Transform2D)server->body_get_state(rid, PhysicsServer2D::BODY_STATE_TRANSFORM);
				footprint.read(server, rid, is_area, (int)hit["shape"], stands);
				const double away = footprint.distance_to(center.x, center.y);
				if (!(away <= radius)) {
					continue;
				}
				const auto known = std::find_if(found.begin(), found.end(), [&](const BlastTarget2D &one) { return one.id == id; });
				if (known == found.end()) {
					found.push_back({ id, away });
				} else {
					known->away = std::min(known->away, away);
				}
			}
			if (hits.size() < MAX_BLAST_HITS) {
				break;
			}
			// More than one answer holds: those are left out of the next.
			for (int64_t i = 0; i < hits.size(); ++i) {
				seen.push_back(((Dictionary)hits[i])["rid"]);
			}
			query->set_exclude(seen);
		}
	});
	query->set_exclude(TypedArray<RID>());
	// The nearest first, then the older: the same in every run.
	std::sort(found.begin(), found.end(), [](const BlastTarget2D &a, const BlastTarget2D &b) { return a.away != b.away ? a.away < b.away : a.id < b.id; });
	return found;
}

Object *BulletFactory2D::get_explosion_source() const {
	return exploding != nullptr && exploding->source_id != 0 ? ObjectDB::get_instance(ObjectID(exploding->source_id)) : nullptr;
}

// ---- Who is near -------------------------------------------------------------------

template <typename F>
void BulletFactory2D::each_hurtbox_near(const Vector2 &at, uint32_t mask, double &reach, const F &take) const {
	if (is_tearing_down || !is_inside_tree()) {
		return;
	}
	const RID space = get_world_2d()->get_space();
	ShapeFootprint2D footprint;
	for (BulletHurtbox2D *hurtbox : BulletHurtbox2D::all_in_tree()) {
		const double away = hurtbox->distance_from(at, reach, mask, space, footprint);
		if (away <= reach && away < INFINITY) { // (`reach` may have no end)
			const Vector2 stands = hurtbox->get_global_position();
			take(NearHurtbox2D{ hurtbox, away, std::hypot((double)stands.x - at.x, (double)stands.y - at.y), (uint64_t)hurtbox->get_instance_id() });
		}
	}
}

static bool layers_are_valid(const char *function_name, int64_t collision_mask) {
	if (collision_mask < 0 || collision_mask > (int64_t)UINT32_MAX) {
		UtilityFunctions::push_error("BulletFactory2D.", function_name, ": collision_mask must be between 0 and 4294967295 (0 = every layer), nobody found.");
		return false;
	}
	return true;
}

TypedArray<BulletHurtbox2D> BulletFactory2D::get_hurtboxes_in_circle(const Vector2 &center, double radius, int64_t collision_mask) const {
	TypedArray<BulletHurtbox2D> found;
	if (!center.is_finite() || !is_finite_real2d(radius) || radius < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D.get_hurtboxes_in_circle: center must be finite, radius a finite number >= 0, nobody found.");
		return found;
	}
	if (!layers_are_valid("get_hurtboxes_in_circle", collision_mask)) {
		return found;
	}
	near_hurtboxes.clear();
	each_hurtbox_near(center, collision_mask != 0 ? (uint32_t)collision_mask : UINT32_MAX, radius, [&](const NearHurtbox2D &one) { near_hurtboxes.push_back(one); });
	std::sort(near_hurtboxes.begin(), near_hurtboxes.end());
	found.resize((int64_t)near_hurtboxes.size());
	for (size_t i = 0; i < near_hurtboxes.size(); ++i) {
		found[(int64_t)i] = near_hurtboxes[i].hurtbox;
	}
	return found;
}

BulletHurtbox2D *BulletFactory2D::get_nearest_hurtbox(const Vector2 &position, int64_t collision_mask, double max_distance, const Variant &except) const {
	if (!position.is_finite() || !(max_distance >= 0.0)) {
		UtilityFunctions::push_error("BulletFactory2D.get_nearest_hurtbox: position must be finite, max_distance a number >= 0, nobody found.");
		return nullptr;
	}
	Node *left_out = nullptr;
	if (!layers_are_valid("get_nearest_hurtbox", collision_mask) || !live_argument2d<Node>(except, "BulletFactory2D.get_nearest_hurtbox", "except", "Node", left_out)) {
		return nullptr;
	}
	NearHurtbox2D best;
	each_hurtbox_near(position, collision_mask != 0 ? (uint32_t)collision_mask : UINT32_MAX, max_distance, [&](const NearHurtbox2D &one) {
		if ((best.hurtbox == nullptr || one < best) && (left_out == nullptr || (left_out != one.hurtbox && !left_out->is_ancestor_of(one.hurtbox)))) {
			best = one;
			max_distance = one.away;
		}
	});
	return best.hurtbox;
}

bool BulletFactory2D::explode_now(const ExplosionCall2D &call, const bool &alive) {
	const BulletExplosion2D::Settings settings = call.explosion->read();
	emit_on2d(this, "exploded", call.explosion, call.position);
	if (!sweep_may_continue(alive) || !is_inside_tree()) {
		return false;
	}
	const uint32_t mask = !call.gun_mask && settings.collision_mask != 0 ? settings.collision_mask : call.collision_mask;
	const double reach = (settings.damage_radius > 0.0 ? settings.damage_radius : settings.radius) * call.scale;
	if (settings.damage > 0.0 || has_valid_status2d(settings.statuses)) {
		for (const BlastTarget2D &target : find_targets_in_circle(call.position, reach, mask)) {
			if (target.id == call.spared_id) {
				continue;
			}
			Object *node = ObjectDB::get_instance(ObjectID(target.id));
			if (hit_target_gone2d(node)) {
				continue;
			}
			const double share = 1.0 - settings.damage_falloff * std::clamp(target.away / reach, 0.0, 1.0);
			double damage = 0.0;
			if (settings.damage > 0.0 && share > 0.0 && call.damage_scale > 0.0) {
				const double raw = settings.damage * share * call.damage_scale;
				damage = std::isfinite(raw) ? raw : std::numeric_limits<double>::max();
			}
			++combat_stats.targets_hit;
			emit_on2d(this, "explosion_hit", Variant(node), call.explosion, call.position, damage);
			if (!sweep_may_continue(alive) || !is_inside_tree()) {
				return false;
			}
			BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(ObjectDB::get_instance(ObjectID(target.id)));
			if (!hit_target_gone2d(hurtbox)) {
				hurtbox->take_hit(damage, settings.statuses, call.damage_scale, call.source_id);
				if (!sweep_may_continue(alive) || !is_inside_tree()) {
					return false;
				}
			}
		}
	}
	const real_t bullet_reach = (real_t)std::min(reach, (double)std::numeric_limits<real_t>::max());
	if (settings.bullet_response == BulletExplosion2D::BULLETS_CLEAR) {
		clear_bullets_in_circle(call.position, bullet_reach, settings.bullet_mask);
	} else if (settings.bullet_response == BulletExplosion2D::BULLETS_PUSH_AWAY) {
		push_bullets(call.position, reach, settings.push_speed, settings.bullet_mask);
	} else if (settings.bullet_response == BulletExplosion2D::BULLETS_GET_STATUSES && !settings.statuses.is_empty()) {
		std::vector<Ref<BulletStatus2D>> to_give;
		for (int64_t k = 0; k < settings.statuses.size(); ++k) {
			const Ref<BulletStatus2D> s = settings.statuses[k];
			if (s.is_valid()) {
				to_give.push_back(s);
			}
		}
		if (!to_give.empty()) {
			give_statuses_in_circle_picked(call.position, bullet_reach, to_give, settings.bullet_mask, -1.0, call.damage_scale, call.source_id, &alive);
		}
	}
	if (!sweep_may_continue(alive) || !is_inside_tree()) {
		return false;
	}
	if (settings.fragments.is_valid()) {
		std::vector<Transform2D> ways((size_t)settings.fragment_count);
		for (size_t i = 0; i < ways.size(); ++i) {
			ways[i] = Transform2D((real_t)(call.rotation + Math::TAU * (double)i / (double)ways.size()), call.position);
		}
		// They belong to whoever's bullet blew up: its spawner hears their hits.
		const BulletSpawner2D *owner = Object::cast_to<BulletSpawner2D>(ObjectDB::get_instance(ObjectID(call.source_id)));
		spawn_volley_span(settings.fragments, ways.data(), (int)ways.size(), Vector2(), owner != nullptr && !owner->is_queued_for_deletion() ? call.source_id : 0, nullptr, call.gun_mask ? (int64_t)mask : -1);
	}
	return sweep_may_continue(alive) && is_inside_tree();
}

// The farther out, the weaker the push. Runs no user code.
void BulletFactory2D::push_bullets(const Vector2 &center, double radius, double speed, int64_t can_hit_mask) {
	std::vector<int> found;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue;
		}
		found.clear();
		volley->collect_indexes_in_circle(center, (real_t)std::min(radius, (double)std::numeric_limits<real_t>::max()), found);
		for (const int index : found) {
			const Vector2 way = volley->get_bullet_transform(index).get_origin() - center;
			const double away = std::hypot((double)way.x, (double)way.y);
			const double share = 1.0 - 0.75 * std::clamp(away / radius, 0.0, 1.0);
			const Vector2 out = away > 0.001 ? way / (real_t)away : Vector2::from_angle((real_t)(CosmeticRng2D::randf() * Math::TAU));
			const Vector2 velocity = volley->get_bullet_velocity(index) + out * (real_t)(speed * share);
			if (velocity.is_finite()) {
				volley->apply_velocity(index, velocity, true);
			}
		}
	}
}

int BulletFactory2D::give_statuses_in_circle_picked(const Vector2 &center, real_t radius, std::vector<Ref<BulletStatus2D>> &to_give, int64_t can_hit_mask, double duration_sec, double strength, uint64_t source_id, const bool *alive) {
	GuardedStatusDrop2D drop_guard{ this, life_token(), &to_give, nullptr };
	if (!center.is_finite() || !is_finite_real2d(radius) || radius < (real_t)0.0 || to_give.empty()) {
		return 0;
	}
	struct Picked {
		BulletVolley2D *volley = nullptr;
		uint64_t volley_id = 0;
		int life_id = 0;
		std::vector<std::pair<int, uint64_t>> bullets;
	};
	std::vector<Picked> picked;
	std::vector<int> found;
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (!volley->is_active || volley->is_queued_for_deletion() || !can_hit(can_hit_mask, volley->get_collision_mask())) {
			continue;
		}
		found.clear();
		volley->collect_indexes_in_circle(center, radius, found);
		if (found.empty()) {
			continue;
		}
		Picked entry;
		entry.volley = volley;
		entry.volley_id = volley->get_instance_id();
		entry.life_id = volley->get_life_id();
		entry.bullets.reserve(found.size());
		for (const int idx : found) {
			entry.bullets.emplace_back(idx, volley->collision_epoch_for_bullet(idx));
		}
		picked.push_back(std::move(entry));
	}
	const LifeWatch watch = watch_life();
	int given = 0;
	for (const Picked &entry : picked) {
		for (const auto &[idx, epoch] : entry.bullets) {
			for (const Ref<BulletStatus2D> &status : to_give) {
				if (alive != nullptr ? (!sweep_may_continue(*alive) || !is_inside_tree()) : (watch.died() || is_queued_for_deletion())) {
					return given;
				}
				BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(entry.volley_id)));
				if (volley != entry.volley || !volley->is_active || volley->is_queued_for_deletion() || volley->get_life_id() != entry.life_id) {
					break;
				}
				if (!volley->all_bullets_enabled_set.contains(idx) || volley->collision_epoch_for_bullet(idx) != epoch) {
					break;
				}
				if (volley->status_give_bullet(idx, status, duration_sec, strength, source_id)) {
					++given;
				}
			}
		}
	}
	return given;
}

int BulletFactory2D::give_status_in_circle(const Vector2 &center, real_t radius, const Ref<BulletStatus2D> &status, int64_t can_hit_mask, double duration_sec, double strength, const Variant &source) {
	Rect2 unused;
	if (!area_args_valid("give_status_in_circle", true, center, radius, Rect2(), unused) || !can_hit_mask_valid("give_status_in_circle", can_hit_mask)) {
		return 0;
	}
	if (status.is_null()) {
		UtilityFunctions::push_error("BulletFactory2D.give_status_in_circle: status is null, nothing changed.");
		return 0;
	}
	if (!is_finite_real2d(duration_sec) || !is_finite_real2d(strength) || strength < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D.give_status_in_circle: duration_sec and strength must be finite, strength >= 0, nothing changed.");
		return 0;
	}
	Object *by = nullptr;
	if (!live_argument2d<Object>(source, "BulletFactory2D.give_status_in_circle", "source", "Object", by)) {
		return 0;
	}
	if (is_factory_busy) {
		UtilityFunctions::push_error("BulletFactory2D.give_status_in_circle: BulletFactory2D is busy (bullets are being taken out right now), nothing changed.");
		return 0;
	}
	if (!is_ready || is_tearing_down) {
		UtilityFunctions::push_error("BulletFactory2D.give_status_in_circle: BulletFactory2D is not ready or is being freed, nothing changed.");
		return 0;
	}
	const uint64_t source_id = by != nullptr ? (uint64_t)by->get_instance_id() : 0;
	std::vector<Ref<BulletStatus2D>> to_give;
	to_give.push_back(status);
	return give_statuses_in_circle_picked(center, radius, to_give, can_hit_mask, duration_sec, strength, source_id, nullptr);
}

bool BulletFactory2D::flush_combat(double delta, const bool &alive) {
	combat_stats.targets_hit = 0;
	combat_stats.explosions = 0;
	if (combat.is_empty() && worn_statuses.empty()) {
		return true;
	}
	const double step = capped_volley_delta(delta, time_scale);
	// Both batches hold the last Refs of what they play: they go under the guard.
	bool goes_on = true;
	guarded_user_call2d(this, emit_guard, [&]() {
		{
			const std::vector<CombatQueue2D::LateSound> sounds = CombatQueue2D::take_due(combat.sounds, step);
			for (const CombatQueue2D::LateSound &late : sounds) {
				sound_offer(late.sound.ptr(), late.position, late.volume_offset_db, late.listener, late.volley_amount);
			}
		}
		{
			// What these set off waits for the next sweep: no endless chain.
			std::vector<ExplosionCall2D> due = CombatQueue2D::take_due(combat.explosions, step);
			for (size_t i = 0; i < due.size() && goes_on; ++i) {
				if (sweep_paused()) { // a handler paused the factory: the rest waits
					combat.explosions.insert(combat.explosions.begin(), due.begin() + (ptrdiff_t)i, due.end());
					break;
				}
				++combat_stats.explosions;
				exploding = &due[i];
				goes_on = explode_now(due[i], alive);
				exploding = nullptr; // (the guard above keeps the factory until its end)
			}
		}
		if (goes_on && !worn_statuses.empty() && !sweep_paused()) {
			goes_on = tick_worn_statuses(step, alive);
		}
	});
	return goes_on && alive;
}

Dictionary BulletFactory2D::debug_get_combat_stats() const {
	Dictionary info;
	info["explosions_last"] = combat_stats.explosions;
	info["targets_hit_last"] = combat_stats.targets_hit;
	info["explosions_waiting"] = (int64_t)combat.explosions.size();
	info["sounds_waiting"] = (int64_t)combat.sounds.size();
	info["nodes_with_statuses"] = (int64_t)worn_statuses.size();
	return info;
}

// What waited goes with a reset: its last Refs may run a script's farewell.
void BulletFactory2D::drop_combat() {
	camera_shake.stop();
	if (combat.is_empty() && worn_statuses.empty()) {
		return;
	}
	guarded_user_call2d(this, emit_guard, [&]() {
		const CombatQueue2D gone = std::move(combat);
		combat = CombatQueue2D();
		std::vector<WornStatuses2D> worn;
		worn.swap(worn_statuses);
		for (WornStatuses2D &one : worn) {
			strip(one);
		}
	});
}

// ---- Statuses on any node ----------------------------------------------------------

void BulletFactory2D::strip(WornStatuses2D &worn) {
	worn.carrier->take_off();
	if (Node *node = Object::cast_to<Node>(ObjectDB::get_instance(ObjectID(worn.node_id)))) {
		worn.carrier->slow_guns(*node, 1.0);
	}
}

BulletFactory2D::WornStatuses2D *BulletFactory2D::worn_by(uint64_t node_id) {
	const auto found = std::find_if(worn_statuses.begin(), worn_statuses.end(), [&](const WornStatuses2D &one) { return one.node_id == node_id; });
	return found == worn_statuses.end() ? nullptr : &*found;
}

bool BulletFactory2D::give_status(const Variant &target, const Ref<BulletStatus2D> &status, double duration_sec, double strength, const Variant &source) {
	CanvasItem *node = nullptr;
	Object *by = nullptr;
	if (!live_argument2d<CanvasItem>(target, "BulletFactory2D.give_status", "target", "CanvasItem", node) || !live_argument2d<Object>(source, "BulletFactory2D.give_status", "source", "Object", by)) {
		return false;
	}
	if (node == nullptr || status.is_null()) {
		UtilityFunctions::push_error("BulletFactory2D.give_status: target and status can't be null, nothing changed.");
		return false;
	}
	if (!is_finite_real2d(duration_sec) || !is_finite_real2d(strength) || strength < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D.give_status: duration_sec and strength must be finite, strength >= 0, nothing changed.");
		return false;
	}
	if (BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(node)) {
		return hurtbox->add_status(status, duration_sec, strength, source);
	}
	const uint64_t id = (uint64_t)node->get_instance_id();
	WornStatuses2D *worn = worn_by(id);
	if (worn == nullptr) {
		worn_statuses.push_back({ id, std::unique_ptr<StatusCarrier2D>(new StatusCarrier2D()) });
		worn = &worn_statuses.back();
	}
	std::vector<Ref<BulletStatus2D>> ended;
	Ref<BulletStatus2D> replaced;
	worn->carrier->look_again();
	worn->carrier->stack.add(status, duration_sec, strength, by != nullptr ? (uint64_t)by->get_instance_id() : 0, (float)CosmeticRng2D::randf(), ended, replaced);
	guarded_user_call2d(this, emit_guard, [&]() {
		for (const Ref<BulletStatus2D> &one : ended) {
			emit_on2d(this, "status_ended", Variant(ObjectDB::get_instance(ObjectID(id))), one);
		}
		ended.clear();
		replaced.unref();
	});
	return true;
}

bool BulletFactory2D::clear_status(const Variant &target, const StringName &status_name) {
	CanvasItem *node = live_object2d<CanvasItem>(target);
	if (node == nullptr) {
		return false;
	}
	if (BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(node)) {
		return hurtbox->clear_status(status_name);
	}
	WornStatuses2D *worn = worn_by((uint64_t)node->get_instance_id());
	if (worn == nullptr) {
		return false;
	}
	std::vector<Ref<BulletStatus2D>> ended;
	worn->carrier->stack.end([&](const BulletStatus2D &status) { return status_name.is_empty() || status.read().status_name == status_name; }, ended);
	const bool any = !ended.empty();
	guarded_user_call2d(this, emit_guard, [&]() {
		for (const Ref<BulletStatus2D> &one : ended) {
			emit_on2d(this, "status_ended", target, one);
		}
	});
	return any;
}

TypedArray<BulletStatus2D> BulletFactory2D::get_statuses(const Variant &target) const {
	const CanvasItem *node = live_object2d<CanvasItem>(target);
	if (const BulletHurtbox2D *hurtbox = Object::cast_to<BulletHurtbox2D>(node)) {
		return hurtbox->get_statuses();
	}
	TypedArray<BulletStatus2D> all;
	const WornStatuses2D *worn = node != nullptr ? const_cast<BulletFactory2D *>(this)->worn_by((uint64_t)node->get_instance_id()) : nullptr;
	if (worn != nullptr) {
		for (const ActiveStatus2D &one : worn->carrier->stack.all()) {
			if (!one.is_over) {
				all.push_back(one.status);
			}
		}
	}
	return all;
}

bool BulletFactory2D::tick_worn_statuses(double delta, const bool &alive) {
	std::vector<uint64_t> ids;
	for (const WornStatuses2D &worn : worn_statuses) {
		ids.push_back(worn.node_id);
	}
	for (const uint64_t id : ids) {
		WornStatuses2D *worn = worn_by(id);
		if (worn == nullptr) {
			continue; // a handler ended it
		}
		CanvasItem *node = Object::cast_to<CanvasItem>(ObjectDB::get_instance(ObjectID(id)));
		if (node == nullptr || node->is_queued_for_deletion()) {
			const WornStatuses2D gone = std::move(*worn); // (under the caller's guard)
			worn_statuses.erase(worn_statuses.begin() + (worn - worn_statuses.data()));
			continue;
		}
		if (!node->is_inside_tree()) {
			continue; // it waits outside, and they with it
		}
		StatusStack2D::Tick tick;
		worn->carrier->stack.advance(delta, tick);
		worn->carrier->slow_guns(*node, worn->carrier->stack.fire_rate_scale());
		const StatusSpot2D spot = tick.thrown.empty() && tick.ended.empty() ? StatusSpot2D() : StatusCarrier2D::spot_of(*node);
		const CollisionObject2D *physical = Object::cast_to<CollisionObject2D>(node);
		const uint32_t own_layer = physical != nullptr ? physical->get_collision_layer() : 0;
		if (!StatusCarrier2D::throw_bursts(*this, tick.thrown, spot) || !sweep_may_continue(alive)) {
			return false;
		}
		for (const StatusStack2D::Damage &damage : tick.damage) {
			emit_on2d(this, "status_damage", Variant(ObjectDB::get_instance(ObjectID(id))), damage.status, damage.amount);
			if (!sweep_may_continue(alive)) {
				return false;
			}
		}
		for (const Ref<BulletStatus2D> &status : tick.ended) {
			ExplosionCall2D call;
			call.explosion = status->read().end_explosion;
			call.position = spot.at;
			call.collision_mask = own_layer;
			call.source_id = id;
			call.spared_id = id;
			set_off(call);
			emit_on2d(this, "status_ended", Variant(ObjectDB::get_instance(ObjectID(id))), status);
			if (!sweep_may_continue(alive)) {
				return false;
			}
		}
		worn = worn_by(id);
		node = Object::cast_to<CanvasItem>(ObjectDB::get_instance(ObjectID(id)));
		if (worn == nullptr || node == nullptr) {
			continue;
		}
		if (worn->carrier->stack.is_empty()) {
			WornStatuses2D gone = std::move(*worn);
			worn_statuses.erase(worn_statuses.begin() + (worn - worn_statuses.data()));
			strip(gone);
		} else {
			worn->carrier->paint(*node, Color(0, 0, 0, 0)); // (no list of ours is touched under it: the carrier stays where it is)
		}
		if (!sweep_may_continue(alive)) {
			return false;
		}
	}
	return true;
}

// ---- The camera --------------------------------------------------------------------

bool BulletFactory2D::shake_camera(double strength_px, double duration_sec) {
	if (!is_finite_real2d(strength_px) || !is_finite_real2d(duration_sec) || strength_px < 0.0 || duration_sec < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D.shake_camera: strength_px and duration_sec must be finite and >= 0, nothing shakes.");
		return false;
	}
	camera_shake.start(strength_px, duration_sec);
	return true;
}

void BulletFactory2D::set_camera_shake_scale(double value) {
	if (!is_finite_real2d(value) || value < 0.0) {
		UtilityFunctions::push_error("BulletFactory2D: camera_shake_scale must be a finite number >= 0 (0 = no shaking), keeping the old value.");
		return;
	}
	camera_shake_scale = value;
}

void BulletFactory2D::advance_camera_shake() {
	if (!camera_shake.is_on() || !is_inside_tree()) {
		return;
	}
	const SceneTree *tree = get_tree();
	const Viewport *viewport = get_viewport();
	camera_shake.advance(tree->is_paused() ? 0.0 : get_process_delta_time(), tree->is_paused() ? 0.0 : camera_shake_scale, viewport != nullptr ? viewport->get_camera_2d() : nullptr);
}

} // namespace BlastBullets2D
