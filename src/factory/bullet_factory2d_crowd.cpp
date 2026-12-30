#include "factory/bullet_factory2d.hpp"

#include "actor/bullet_actor2d.hpp"

#include <algorithm>
#include <cmath>
#include <godot_cpp/classes/engine.hpp>

namespace BlastBullets2D {

// Snapshot all positions before the first participant moves. The grid retains
// only numbers between callbacks, so a freed or reparented neighbor is safe.
void BulletFactory2D::prepare_crowd() {
	const uint64_t frame = Engine::get_singleton()->get_physics_frames();
	if (crowd_frame == frame) {
		return;
	}
	crowd_frame = frame;
	crowd.clear();
	double width = 0;
	for (auto *box : BulletHurtbox2D::all_in_tree()) {
		auto *actor = Object::cast_to<BulletActor2D>(box);
		if (!actor || !(actor->settings.separation_radius > 0) || !(actor->settings.separation_strength > 0) || actor->is_dead() || actor->is_queued_for_deletion() || actor->get_bullet_factory() != this) {
			continue;
		}
		const Vector2 position = actor->get_global_position();
		if (!position.is_finite()) {
			continue;
		}
		actor->crowd_slot = crowd.size();
		crowd.push_back({ actor->get_instance_id(), position, actor->settings.separation_radius });
		width = std::max(width, 2 * actor->settings.separation_radius);
	}
	if (crowd.empty()) {
		return;
	}
	crowd_heads.assign(crowd.size() * 2, SIZE_MAX);
	const auto bucket = [&](int x, int y) {
		return (((uint32_t)x * 73856093u) ^ ((uint32_t)y * 19349663u)) % crowd_heads.size();
	};
	const auto cell = [width](double value) {
		return (int)std::clamp(std::floor(value / width), -1e9, 1e9);
	};
	for (size_t i = 0; i < crowd.size(); ++i) {
		auto &a = crowd[i];
		a.x = cell(a.position.x);
		a.y = cell(a.position.y);
		for (int y = a.y - 1; y <= a.y + 1; ++y) {
			for (int x = a.x - 1; x <= a.x + 1; ++x) {
				for (size_t j = crowd_heads[bucket(x, y)]; j != SIZE_MAX; j = crowd[j].next) {
					auto &b = crowd[j];
					if (b.x != x || b.y != y) {
						continue;
					}
					const Vector2 d = a.position - b.position;
					const double reach = a.radius + b.radius;
					const double squared = (double)d.x * d.x + (double)d.y * d.y;
					if (!(squared < reach * reach)) {
						continue;
					}
					const double distance = std::sqrt(squared);
					// Coincident centers have no normal. Use traversal order, never
					// instance IDs, so replaying a scene gives the same directions.
					const Vector2 normal = distance > 0 ? d / (real_t)distance : Vector2::from_angle((real_t)(i * 2.39996323 + j));
					const Vector2 push = normal * (real_t)(1 - distance / reach);
					a.push += push;
					b.push -= push;
					a.stiffness += 1 / reach;
					b.stiffness += 1 / reach;
				}
			}
		}
		auto &head = crowd_heads[bucket(a.x, a.y)];
		a.next = head;
		head = i;
	}
}

Vector2 BulletFactory2D::crowd_motion(const BulletActor2D &actor, const Vector2 &motion, double delta) {
	prepare_crowd();
	if (actor.crowd_slot >= crowd.size()) {
		return motion;
	}
	const auto &one = crowd[actor.crowd_slot];
	if (one.id != actor.get_instance_id() || !(one.stiffness > 0)) {
		return motion;
	}
	// Dampen both the desired step and the repulsion together. Even in
	// dense cells a tick cannot reverse the overlap and cause oscillation.
	const double force = actor.settings.separation_strength * delta;
	const double damping = std::max(1.0, 2 * force * one.stiffness);
	const Vector2 step = motion / (real_t)damping + one.push * (real_t)(force / damping);
	return step.length_squared() < 1e-10f ? Vector2() : step;
}
} // namespace BlastBullets2D
