#include "actor/bullet_actor2d.hpp"
#include <algorithm>
#include <cmath>
#include <godot_cpp/classes/curve2d.hpp>
#include <godot_cpp/classes/navigation_server2d.hpp>
#include <godot_cpp/classes/path2d.hpp>
#include <godot_cpp/classes/world2d.hpp>

namespace BlastBullets2D {
void BulletActor2D::face(const Vector2 &motion, double delta) {
	if (settings.facing == FACING_NONE || (settings.facing == FACING_TARGET && !target.found)) {
		return;
	}
	double want = 0;
	if (!local_angle_to(settings.facing == FACING_TARGET ? target.at : get_global_position() + motion, want)) {
		return;
	}
	const double max_turn = Math::deg_to_rad(settings.turn_speed_degrees) * delta;
	const double turn = std::remainder(want - angle_now(), Math::TAU);
	if (turn != 0) {
		set_rotation((real_t)(angle_now() + (max_turn > 0 ? std::clamp(turn, -max_turn, max_turn) : turn)));
	}
}

// Straight at where the target is now, whatever it does later.
void BulletActor2D::lock_dash(double distance) {
	const Vector2 here = get_global_position();
	destination = here + here.direction_to(target.at) * (real_t)distance;
	has_destination = true;
	dash_from = time;
}

bool BulletActor2D::move_actor(const ActorState2D::Settings &c, double delta) {
	using S = ActorState2D;
	const Vector2 here = get_global_position();
	if (c.move == S::MOVE_DASH) {
		if (!has_destination && target.found) {
			lock_dash(c.distance); // it began before anybody was there
		}
		delta = std::clamp(time + delta - dash_from - c.windup_sec, 0.0, delta);
	}
	const double step = settings.speed * c.speed_scale * delta;
	if (!std::isfinite(step)) {
		return false;
	}
	Vector2 to = here;
	bool arrived = false;
	bool jump = false;
	switch (c.move) {
		case S::MOVE_PATH: {
			auto *s = current();
			if (!s || c.path.is_empty()) {
				return false;
			}
			auto *path = Object::cast_to<Path2D>(s->get_node_or_null(c.path));
			if (!path || path->is_queued_for_deletion() || path->get_global_transform().determinant() == 0) {
				return false;
			}
			const Ref<Curve2D> curve = path->get_curve();
			if (curve.is_null() || curve->get_point_count() < 2) {
				return false;
			}
			const double length = curve->get_baked_length();
			if (!(length > 0)) {
				return false;
			}
			if (curve_id != curve->get_instance_id()) {
				curve_id = curve->get_instance_id();
				offset = curve->get_closest_offset(path->to_local(here));
			}
			offset += step;
			double sample;
			if (c.path_mode == S::PATH_ONCE) {
				sample = std::min(length, offset);
				arrived = offset >= length;
			} else if (c.path_mode == S::PATH_PING_PONG) {
				offset = std::fmod(offset, 2 * length);
				sample = length - std::abs(length - offset);
			} else {
				offset = std::fmod(offset, length);
				sample = offset;
			}
			to = path->to_global(curve->sample_baked((real_t)sample));
			break;
		}
		case S::MOVE_PATROL: {
			if (c.points.is_empty()) {
				return false;
			}
			point %= c.points.size();
			const Vector2 goal = start + c.points[point];
			to = here.move_toward(goal, (real_t)step);
			if (to == goal) {
				point = (point + 1) % c.points.size();
			}
			break;
		}
		case S::MOVE_WANDER: {
			if (wait > 0) {
				wait -= delta;
				return false;
			}
			if (!has_destination) {
				destination = start + Vector2::from_angle((real_t)(target_random() * Math::TAU)) * (real_t)(c.radius * std::sqrt(target_random()));
				has_destination = true;
			}
			to = here.move_toward(destination, (real_t)step);
			if (to == destination) {
				wait = c.pause_sec;
				has_destination = false;
			}
			break;
		}
		case S::MOVE_CHASE:
			if (!target.found) {
				return false;
			}
			to = here.move_toward(target.at, (real_t)step);
			break;
		case S::MOVE_KEEP_DISTANCE:
		case S::MOVE_ORBIT: {
			if (!target.found) {
				return false;
			}
			const Vector2 relative = here - target.at;
			const double distance = relative.length();
			const double radius = c.move == S::MOVE_ORBIT ? c.radius : std::clamp(distance, c.min_distance, std::max(c.min_distance, c.max_distance));
			const Vector2 out = distance > 0 ? relative.normalized() : Vector2(1, 0);
			const double left = step - std::abs(distance - radius);
			if (left <= 0 || !radius) {
				to = here.move_toward(target.at + out * (real_t)radius, (real_t)step);
			} else {
				to = target.at + out.rotated((real_t)((c.clockwise ? left : -left) / radius)) * (real_t)radius;
			}
			break;
		}
		case S::MOVE_DASH:
			if (!has_destination || delta <= 0) {
				return false;
			}
			to = here.move_toward(destination, (real_t)step);
			arrived = to == destination;
			break;
		case S::MOVE_NAVIGATE: {
			if (!target.found) {
				route.clear();
				return false;
			}
			if (here.distance_to(target.at) <= c.arrive_distance) {
				return true;
			}
			if (route_target != target.id) {
				route.clear();
				route_target = target.id;
			}
			repath_left -= delta;
			if (repath_left <= 0) {
				repath_left = c.repath_sec;
				route.clear();
				point = 0;
				auto *server = NavigationServer2D::get_singleton();
				const RID map = get_world_2d()->get_navigation_map();
				if (server && map.is_valid() && c.navigation_layers && server->map_get_iteration_id(map)) {
					route = server->map_get_path(map, here, target.at, true, c.navigation_layers);
					// A disconnected island gives a partial path. Never walk through a wall to finish it.
					if (!route.is_empty() && (route[0].distance_to(here) > 0.01 || route[route.size() - 1].distance_to(target.at) > std::max(0.01, c.arrive_distance))) {
						route.clear();
					}
				}
			}
			double left = step;
			while (point < route.size() && left > 0) {
				const Vector2 corner = route[point];
				const double dist = to.distance_to(corner);
				to = to.move_toward(corner, (real_t)left);
				if (to != corner) {
					break;
				}
				++point;
				left -= dist;
			}
			arrived = to.distance_to(target.at) <= c.arrive_distance;
			break;
		}
		case S::MOVE_RETURN:
			jump = c.teleport;
			to = jump ? start : here.move_toward(start, (real_t)step);
			arrived = to == start;
			break;
		default:
			return false;
	}
	if (!to.is_finite()) {
		return false;
	}
	if (to != here) {
		const uint64_t id = get_instance_id();
		set_global_position(to);
		if (jump && !user_code_freed2d(this, id) && goes_on()) {
			reset_physics_interpolation();
		}
	}
	return arrived;
}
} // namespace BlastBullets2D
