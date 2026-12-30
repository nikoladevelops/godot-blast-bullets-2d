#include "factory/bullet_factory2d.hpp"

#include "actor/bullet_actor2d.hpp"

#include <algorithm>
#include <cmath>
#include <godot_cpp/classes/engine.hpp>
#include <limits>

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
	crowd_contacts.clear();
	crowd_cells.clear();
	const double delta = get_physics_process_delta_time();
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
		const auto *state = actor->current();
		if (state == nullptr && actor->active == 0) {
			for (int i = 0, n = actor->get_child_count(); i < n; ++i) {
				const auto *candidate = actor->state_at(i);
				if (candidate != nullptr && candidate->can_process()) {
					state = candidate;
					break;
				}
			}
		}
		const ActorState2D::Move move = state != nullptr ? state->get_move() : ActorState2D::MOVE_STAY;
		const bool prescribed = state != nullptr && !(move == ActorState2D::MOVE_STAY || move == ActorState2D::MOVE_CHASE || move == ActorState2D::MOVE_WANDER || move == ActorState2D::MOVE_ORBIT || move == ActorState2D::MOVE_KEEP_DISTANCE);
		double scale = (actor->can_process() && !prescribed) ? get_time_scale() * actor->get_time_scale() : 0.0;
		if (scale > 0 && has_mask_time_scales()) {
			scale *= mask_time_factor(actor->get_collision_layer());
		}
		crowd.back().travel = scale > 0 ? capped_volley_delta(delta, scale) * actor->get_speed_scale() * actor->settings.separation_strength : 0;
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
	const auto find_cell = [&](int x, int y) {
		for (size_t c = crowd_heads[bucket(x, y)]; c != SIZE_MAX; c = crowd_cells[c].next) {
			if (crowd_cells[c].x == x && crowd_cells[c].y == y) {
				return c;
			}
		}
		return SIZE_MAX;
	};
	for (size_t i = 0; i < crowd.size(); ++i) {
		auto &a = crowd[i];
		a.x = cell(a.position.x);
		a.y = cell(a.position.y);
		a.cell = find_cell(a.x, a.y);
		if (a.cell == SIZE_MAX) {
			auto &head = crowd_heads[bucket(a.x, a.y)];
			a.cell = crowd_cells.size();
			crowd_cells.push_back({ a.x, a.y, head, SIZE_MAX, 0, {} });
			head = a.cell;
		}
		auto &group = crowd_cells[a.cell];
		a.next = group.first;
		group.first = i;
		++group.count;
		group.center += (a.position - group.center) / (real_t)group.count;
	}

	expand_packed_cells(width);

	// Work on separation alone. Each pass relaxes the remaining penetration
	// along the original contact normal, using the same snapshot at both ends.
	// Longer ticks require more passes to transmit pressure through
	// the group. These are solver iterations, not a limit on neighbors.
	const double ticks = 60 * delta;
	const int passes = (int)std::clamp(std::round(10 * ticks * ticks), 10.0, 32.0);
	for (size_t i = 0; i < crowd.size(); ++i) {
		auto &a = crowd[i];
		if (a.expanded) {
			continue;
		}
		for (int y = a.y - 1; y <= a.y + 1; ++y) {
			for (int x = a.x - 1; x <= a.x + 1; ++x) {
				const size_t c = find_cell(x, y);
				if (c == SIZE_MAX) {
					continue;
				}
				for (size_t j = crowd_cells[c].first; j != SIZE_MAX; j = crowd[j].next) {
					if (j >= i) {
						continue;
					}
					auto &b = crowd[j];
					const Vector2 d = a.position - b.position;
					const double reach = a.radius + b.radius;
					const double squared = (double)d.x * d.x + (double)d.y * d.y;
					if (!(squared < reach * reach)) {
						continue;
					}
					const double distance = std::sqrt(squared);
					const Vector2 normal = distance > 0 ? d / (real_t)distance : Vector2::from_angle((real_t)(i * 2.39996323 + j));
					// At one sixth overlap, the initial repulsion speed is
					// separation_strength. Each side closes at most 20% per pass.
					const double sa = std::min(0.2, 6 * a.travel / (passes * reach));
					const double sb = std::min(0.2, 6 * b.travel / (passes * reach));
					crowd_contacts.push_back({ i, j, normal, reach - distance, sa, sb });
					a.weight += sa;
					b.weight += sb;
				}
			}
		}
	}
	relax_contacts(passes);
}

void BulletFactory2D::expand_packed_cells(double width) {
	// In an overfilled cell the same handful of pixels can contain the
	// whole wave. Expand about its center instead of building a quadratic
	// list of contacts. Subtract the mean so the cell never drives the walk.
	const double max_step = (double)std::numeric_limits<real_t>::max() * 0.25;
	for (auto &group : crowd_cells) {
		// At most eight cannot reach the area threshold (radius <= width / 2).
		if (group.count <= 8) {
			continue;
		}
		double area = 0;
		double max_r = 0;
		for (size_t i = group.first; i != SIZE_MAX; i = crowd[i].next) {
			area += crowd[i].radius * crowd[i].radius;
			max_r = std::max(max_r, crowd[i].radius);
		}
		if (area <= 2 * width * width) {
			continue;
		}
		// If large actors alone pack the cell, keep smaller actors outside their
		// reach in the cell list so they still solve normal pairwise separation.
		const double heavy_min = max_r * 0.5;
		double heavy_area = 0;
		size_t heavy_count = 0;
		Vector2 core;
		for (size_t i = group.first; i != SIZE_MAX; i = crowd[i].next) {
			if (crowd[i].radius >= heavy_min) {
				heavy_area += crowd[i].radius * crowd[i].radius;
				++heavy_count;
				core += (crowd[i].position - core) / (real_t)heavy_count;
			}
		}
		const bool isolate_core = heavy_area > 2 * width * width;
		if (!isolate_core && area - heavy_area <= 2 * width * width) {
			continue;
		}
		double core_reach = 0;
		if (isolate_core) {
			for (size_t i = group.first; i != SIZE_MAX; i = crowd[i].next) {
				if (crowd[i].radius >= heavy_min) {
					core_reach = std::max(core_reach, std::hypot((double)crowd[i].position.x - core.x, (double)crowd[i].position.y - core.y) + crowd[i].radius);
				}
			}
		}
		const Vector2 origin = isolate_core ? core : group.center;
		Vector2 drift;
		size_t kept_first = SIZE_MAX;
		size_t kept_count = 0;
		size_t expanded_first = SIZE_MAX;
		size_t expanded_count = 0;
		for (size_t i = group.first; i != SIZE_MAX;) {
			const size_t next = crowd[i].next;
			auto &a = crowd[i];
			const bool keep = isolate_core && a.radius < heavy_min && std::hypot((double)a.position.x - core.x, (double)a.position.y - core.y) >= core_reach + a.radius;
			if (keep) {
				a.next = kept_first;
				kept_first = i;
				++kept_count;
			} else {
				a.expanded = true;
				a.next = expanded_first;
				expanded_first = i;
				++expanded_count;
				const Vector2 d = a.position - origin;
				const Vector2 normal = d.is_zero_approx() ? Vector2::from_angle((real_t)(i * 2.39996323)) : d.normalized();
				a.push = normal * (real_t)std::min({ a.travel, width, max_step });
				drift += a.push;
			}
			i = next;
		}
		if (expanded_count > 0) {
			drift /= (real_t)expanded_count;
			for (size_t i = expanded_first; i != SIZE_MAX; i = crowd[i].next) {
				if (crowd[i].travel > 0) {
					crowd[i].push -= drift;
				}
			}
		}
		group.first = kept_first;
		group.count = kept_count;
	}
}

void BulletFactory2D::relax_contacts(int passes) {
	// Scale both ends by the same load. A participant cannot spend more
	// than a full correction per pass, even with many simultaneous contacts.
	const double max_step = (double)std::numeric_limits<real_t>::max() * 0.25;
	for (auto &contact : crowd_contacts) {
		const double load = std::max(crowd[contact.i].weight, crowd[contact.j].weight);
		if (load > 1) {
			contact.share_a /= load;
			contact.share_b /= load;
		}
	}
	for (int pass = 0; pass < passes; ++pass) {
		for (const auto &contact : crowd_contacts) {
			auto &a = crowd[contact.i];
			auto &b = crowd[contact.j];
			const double left = contact.depth - (double)(a.push - b.push).dot(contact.normal);
			if (left > 0.0) {
				a.change += contact.normal * (real_t)std::min(left * contact.share_a, max_step);
				b.change -= contact.normal * (real_t)std::min(left * contact.share_b, max_step);
			}
		}
		for (auto &one : crowd) {
			one.push += one.change;
			one.change = {};
		}
	}
}

Vector2 BulletFactory2D::crowd_motion(const BulletActor2D &actor, const Vector2 &motion, double delta) {
	prepare_crowd();
	if (actor.crowd_slot >= crowd.size()) {
		return motion;
	}
	const auto &one = crowd[actor.crowd_slot];
	if (one.id != actor.get_instance_id() || one.push == Vector2()) {
		return motion;
	}
	// A status may have expired between the snapshot and this actor's turn.
	const double travel = actor.settings.separation_strength * delta;
	const Vector2 push = travel < one.travel ? one.push * (real_t)(travel / one.travel) : one.push;
	const Vector2 step = motion + push;
	// Sleep only when opposing pressure cancels the walk to within 5%.
	if (motion.dot(push) < 0 && step.length_squared() < motion.length_squared() * 0.0025f) {
		return {};
	}
	return step.length_squared() < 1e-10f ? Vector2() : step;
}
} // namespace BlastBullets2D
