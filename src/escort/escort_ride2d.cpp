#include "escort/escort_ride2d.hpp"

#include "core/transform_math2d.hpp"
#include "factory/graze_detector2d.hpp"

#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace BlastBullets2D {

namespace {
Vector2 unit_at(double degrees) {
	const double angle = Math::deg_to_rad(std::fmod(degrees, 360.0));
	return Vector2((real_t)Math::cos(angle), (real_t)Math::sin(angle));
}

double distance_squared(const Vector2 &a, const Vector2 &b) {
	const double dx = (double)a.x - b.x;
	const double dy = (double)a.y - b.y;
	return dx * dx + dy * dy;
}
} // namespace

Vector2 EscortSeat2D::hunting_place(const EscortSettings2D &settings) const {
	if (settings.hunt_radius <= 0.0) {
		return place;
	}
	const Vector2 way = safe_normalized2d(place);
	return (way != Vector2() ? way : unit_at((double)number * 137.50776405)) * (real_t)settings.hunt_radius; // the golden angle
}

bool EscortRide2D::search_is_due(int bullet_index) const {
	const double interval = tick.settings->hunt_search_sec;
	if (interval <= tick.delta) {
		return true;
	}
	const double turn = (double)bullet_index * 0.61803398875;
	const double phase = turn - std::floor(turn);
	return std::floor(clock / interval + phase) != std::floor((clock - tick.delta) / interval + phase);
}

void EscortRide2D::advance(double delta) {
	const EscortSettings2D &s = escort->get_settings();
	tick = EscortTick2D();
	tick.settings = &s;
	tick.delta = delta;
	clock += delta;
	tick.clock = clock;
	spin_angle = std::fmod(spin_angle + s.spin_speed_degrees * delta, 360.0);
	tick.spin = unit_at(spin_angle);
	tick.tilt = unit_at(s.tilt_degrees);
	const double turn = s.turn_speed_degrees * delta;
	if (s.turn_speed_degrees > 0.0 && turn < 180.0) {
		const Vector2 step = unit_at(turn);
		tick.cos_turn = step.x;
		tick.sin_turn = step.y;
	}
}

int EscortRide2D::target_of(const EscortSeat2D &seat) {
	if (tick.targets == nullptr) {
		return -1;
	}
	const GrazeTargetList2D &list = *tick.targets;
	if (!tick.slots_mapped) {
		tick.slots_mapped = true;
		target_at_slot.assign(list.slot_ids.size(), -1);
		for (int k = 0; k < list.count(); ++k) {
			target_at_slot[list.slots[(size_t)k]] = k;
		}
	}
	if (seat.target_slot >= target_at_slot.size() || list.slot_ids[seat.target_slot] != seat.target_id) {
		return -1;
	}
	return target_at_slot[seat.target_slot];
}

Vector2 escort_place2d(const EscortTick2D &tick, const Vector2 &place, const Vector2 &ahead, int number) {
	const EscortSettings2D &s = *tick.settings;
	Vector2 at = turned_by2d(turned_by2d(place, tick.spin), ahead);
	if (s.pulse_amount > 0.0) {
		const double share = tick.clock / s.pulse_sec + (double)number * s.pulse_spread;
		at *= (real_t)(1.0 + s.pulse_amount * Math::sin(Math::TAU * (share - std::floor(share))));
	}
	if (s.flatness > 0.0) {
		// A circle seen from the side: pressed together across the tilted axis.
		const Vector2 axis = s.tilt_step_degrees != 0.0 ? unit_at(s.tilt_degrees + s.tilt_step_degrees * (double)number) : tick.tilt;
		const real_t across = (axis.x * at.y - axis.y * at.x) * (real_t)s.flatness;
		at -= Vector2(-axis.y, axis.x) * across;
	}
	return at;
}

Vector2 escort_turned2d(const EscortTick2D &tick, const Vector2 &ahead, const Vector2 &wanted) {
	if (ahead.x * wanted.x + ahead.y * wanted.y >= tick.cos_turn) {
		return wanted;
	}
	const bool left = ahead.x * wanted.y - ahead.y * wanted.x >= (real_t)0.0;
	const Vector2 next = turned_by2d(ahead, Vector2(tick.cos_turn, left ? tick.sin_turn : -tick.sin_turn));
	return next / (real_t)std::hypot((double)next.x, (double)next.y); // stays a unit vector over the hours
}

int nearest_target_within2d(const GrazeTargetList2D &list, const Vector2 &from, double range, const Vector2 *post, double leash) {
	int best = -1;
	double best_squared = range * range;
	const auto look = [&](const Vector2 &at, int index) {
		const double squared = distance_squared(at, from);
		const bool nearer = squared < best_squared || (squared == best_squared && (best < 0 || index < best)); // ties: tree order
		if (nearer && (post == nullptr || distance_squared(at, *post) <= leash * leash)) {
			best_squared = squared;
			best = index;
		}
	};
	if (!list.by_x_valid) {
		for (int k = 0; k < list.count(); ++k) {
			look(list.targets[(size_t)k].position, k);
		}
		return best;
	}
	// Many targets: only those as near as that in x.
	const std::vector<Vector2> &by_x = list.view_centers;
	auto it = std::lower_bound(by_x.begin(), by_x.end(), (double)from.x - range, [](const Vector2 &at, double x) { return (double)at.x < x; });
	for (; it != by_x.end() && (double)it->x - from.x <= range; ++it) {
		look(*it, (int)list.view_order[(size_t)(it - by_x.begin())]);
	}
	return best;
}

} // namespace BlastBullets2D
