// Bullets and the zones around them (BulletZone2D): which bullets met a zone
// since the last pass, turning one back, and the forces of a field. The factory
// drives it (bullet_factory2d_zone.cpp); nothing here runs user code.

#include "bullet_volley/bullet_volley2d_internal.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace godot;

namespace BlastBullets2D {

namespace {

// Cheap tests that spare most bullets the exact one.
_ALWAYS_INLINE_ bool out_of_reach(const Vector2 &at, const ZoneShape2D &zone, double reach) {
	const double x = (double)at.x - zone.center_x;
	const double y = (double)at.y - zone.center_y;
	return x * x + y * y > reach * reach;
}

bool out_of_reach(const ZoneVolley2D &seen, const ZoneShape2D &zone, double reach) {
	return seen.low.x - reach > zone.center_x || seen.high.x + reach < zone.center_x || seen.low.y - reach > zone.center_y || seen.high.y + reach < zone.center_y;
}

// Four numbers a compiler keeps in one register. NaN never replaces a number.
struct Four {
	real_t v[4];

	explicit Four(real_t all) :
			v{ all, all, all, all } {}
	explicit Four(const Vector2 *two) { std::memcpy(v, (const void *)two, sizeof(v)); }
	explicit Four(const Vector2 &one) :
			v{ one.x, one.y, one.x, one.y } {}
	_ALWAYS_INLINE_ void lower_to(const Four &o) {
		for (int k = 0; k < 4; ++k) {
			v[k] = o.v[k] < v[k] ? o.v[k] : v[k];
		}
	}
	_ALWAYS_INLINE_ void raise_to(const Four &o) {
		for (int k = 0; k < 4; ++k) {
			v[k] = o.v[k] > v[k] ? o.v[k] : v[k];
		}
	}
	_ALWAYS_INLINE_ void raise_to_square(const Four &a, const Four &b) {
		for (int k = 0; k < 4; ++k) {
			const real_t d = a.v[k] - b.v[k];
			v[k] = d * d > v[k] ? d * d : v[k];
		}
	}
};

} // namespace

void BulletVolley2D::note_jump(int bullet_index) {
	note_new_place(bullet_index);
	if (bullet_index >= 0 && bullet_index < (int)all_cached_instance_origin.size()) {
		const Vector2 &place = all_cached_instance_origin[(size_t)bullet_index];
		zone_way.jump(bullet_index, place);
		clash_way.jump(bullet_index, place);
		if (look_enabled) {
			look_note_jump(bullet_index);
		}
	}
}

const Vector2 *BulletVolley2D::zone_way_starts() const {
	return zone_way.starts(volley_generation, all_cached_instance_origin.size());
}

ZoneVolley2D BulletVolley2D::zone_measure() {
	ZoneVolley2D seen;
	seen.volley = this;
	seen.id = get_cached_instance_id();
	seen.life_id = volley_generation;
	// Every bullet of a volley anywhere in the world pays for this: bounds only
	// (never too small), four numbers at a time. Taken out bullets are measured
	// along while most still fly; they only make the box larger.
	const std::vector<int> &live = all_bullets_enabled_set.get_active_indexes();
	const size_t known = MIN(all_cached_instance_origin.size(), all_cached_instance_transforms.size());
	const Vector2 *places = all_cached_instance_origin.data();
	const Vector2 *starts = zone_way_starts();
	if (starts == nullptr) {
		starts = places;
	}
	Four low(Math::INF), high(-Math::INF), way(0.0), stretch(0.0);
	const auto measure = [&](const Four &at, const Four &from) {
		low.lower_to(at);
		high.raise_to(at);
		way.raise_to_square(at, from);
	};
	const auto measure_pose = [&](size_t i) {
		stretch.raise_to_square(Four(all_cached_instance_transforms[i].columns), Four(0.0));
	};
	if (live.size() * 4 >= known) {
		size_t i = 0;
		for (; i + 1 < known; i += 2) {
			measure(Four(places + i), Four(starts + i));
		}
		if (i < known) {
			measure(Four(places[i]), Four(starts[i]));
		}
		for (i = 0; i < known; ++i) {
			measure_pose(i);
		}
	} else {
		for (const int i : live) {
			if (i >= 0 && (size_t)i < known) {
				measure(Four(places[i]), Four(starts[i]));
				measure_pose((size_t)i);
			}
		}
	}
	seen.low = Vector2(MIN(low.v[0], low.v[2]), MIN(low.v[1], low.v[3]));
	seen.high = Vector2(MAX(high.v[0], high.v[2]), MAX(high.v[1], high.v[3]));
	// A little more for the rounding; absurd distances overflow to "very far".
	const auto bound = [](double squares) { return MIN(std::sqrt(squares) * 1.00001, 1e39); };
	seen.longest_way = bound((double)MAX(way.v[0], way.v[2]) + MAX(way.v[1], way.v[3]));
	const double widest = bound(MAX((double)stretch.v[0] + stretch.v[1], (double)stretch.v[2] + stretch.v[3]));
	seen.largest_radius = graze_shape_bound_radius2d(cached_effective_shape_type, cached_circle_radius, cached_rect_size, cached_capsule_height) * widest;
	return seen;
}

void BulletVolley2D::zone_look(const ZoneLook2D &look, const ZoneVolley2D &seen, const ZoneMarks2D *marks, ZoneCatch2D &r_catch) const {
	const ZoneShape2D &zone = look.now;
	const double reach = zone.reach() + look.shift + seen.longest_way + (look.count_bullet_size ? seen.largest_radius : 0.0);
	if (marks != nullptr && marks->inside <= 0) {
		marks = nullptr;
	}
	if (marks == nullptr && out_of_reach(seen, zone, reach)) {
		return;
	}
	const Vector2 *starts = look.swept ? zone_way_starts() : nullptr;
	const size_t steps = look.path.size() - 1;
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i < 0 || i >= (int)all_cached_instance_origin.size() || i >= (int)all_cached_instance_transforms.size()) {
			continue;
		}
		const Vector2 &at = all_cached_instance_origin[(size_t)i];
		const uint64_t epoch = marks != nullptr ? collision_epoch_for_bullet(i) : 0;
		const ZoneMarks2D::Mark *mark = marks != nullptr ? marks->find(i, epoch) : nullptr;
		if (mark == nullptr && out_of_reach(at, zone, reach)) {
			continue;
		}
		const double radius = look.count_bullet_size ? (double)clash_bullet_radius(i) : 0.0;
		const Vector2 &from = starts != nullptr ? starts[i] : at;
		const ZoneShape2D::Point here = zone.to_local(at);
		ZoneTouch2D touch;
		touch.bullet = i;
		touch.epoch = marks != nullptr ? epoch : collision_epoch_for_bullet(i);
		touch.at = at;
		if (mark != nullptr) {
			if (!zone.touches(here, radius)) {
				r_catch.left.push_back(i);
				continue;
			}
			if (!look.solid) {
				continue;
			}
			touch.fresh = false;
			// Around the ends of an arc a bullet gets from one side to the other.
			touch.side = starts != nullptr ? zone.met_side(look.before.to_local(from), mark->side) : mark->side;
			// Deeper than it can have come in one step: it was let in, or
			// began inside. It is turned where it is, never thrown out.
			const double way = std::hypot((double)at.x - from.x, (double)at.y - from.y) + look.shift + std::abs(look.turned) * here.length() + 1.0;
			ZoneShape2D::WayOut out = zone.way_out(here, radius, touch.side);
			if (zone.is_arc() && touch.side != ZoneShape2D::SIDE_INSIDE && out.depth > way * out.leverage) {
				// In past one end, across the hollow and into its other side?
				const ZoneShape2D::Side across = touch.side == ZoneShape2D::SIDE_HOLE ? ZoneShape2D::SIDE_OUTSIDE : ZoneShape2D::SIDE_HOLE;
				const ZoneShape2D::WayOut back = zone.way_out(here, radius, across);
				if (back.depth <= way * back.leverage) {
					touch.side = across;
					out = back;
				}
			}
			if (touch.side != ZoneShape2D::SIDE_INSIDE && out.depth > way * out.leverage) {
				touch.side = ZoneShape2D::SIDE_INSIDE;
				out = zone.way_out(here, radius, touch.side);
			}
			touch.normal = zone.turn_to_global(out.normal);
			if (touch.side != ZoneShape2D::SIDE_INSIDE) {
				touch.at = zone.to_global(ZoneShape2D::Point{ here.x + out.normal.x * out.depth, here.y + out.normal.y * out.depth });
			}
			r_catch.touches.push_back(touch);
			continue;
		}
		// Its whole way since the last pass, in the frame of the zone that
		// moved meanwhile.
		ZoneShape2D::Point met = here;
		bool touches = false;
		if (starts == nullptr) {
			touches = zone.touches(here, radius);
		} else {
			ZoneShape2D::Point a = look.path[0].to_local(from);
			for (size_t k = 1; k <= steps && !touches; ++k) {
				const double share = (double)k / (double)steps;
				const ZoneShape2D::Point b = k == steps ? here : look.path[k].to_local(from.x + ((double)at.x - from.x) * share, from.y + ((double)at.y - from.y) * share);
				const double t = zone.first_touch(a, b, radius);
				if (t >= 0.0) {
					touches = true;
					met = ZoneShape2D::Point{ a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
				}
				a = b;
			}
		}
		if (!touches) {
			continue;
		}
		touch.side = starts != nullptr ? zone.met_side(met, look.before.side_of(look.before.to_local(from), radius)) : ZoneShape2D::SIDE_INSIDE;
		const bool inside = touch.side == ZoneShape2D::SIDE_INSIDE;
		const ZoneShape2D::WayOut out = zone.way_out(inside ? here : met, radius, touch.side);
		touch.normal = zone.turn_to_global(out.normal);
		if (!inside) {
			touch.at = zone.to_global(ZoneShape2D::Point{ met.x + out.normal.x * out.depth, met.y + out.normal.y * out.depth });
		}
		r_catch.touches.push_back(touch);
	}
}

int BulletVolley2D::zone_count(const ZoneShape2D &zone, bool count_bullet_size) const {
	int count = 0;
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i >= 0 && i < (int)all_cached_instance_origin.size() && i < (int)all_cached_instance_transforms.size()) {
			count += zone.touches(zone.to_local(all_cached_instance_origin[(size_t)i]), count_bullet_size ? (double)clash_bullet_radius(i) : 0.0) ? 1 : 0;
		}
	}
	return count;
}

bool BulletVolley2D::zone_cannot_turn(int bullet_index) const {
	if (is_bullet_held(bullet_index)) {
		return true; // its formation or its leader decides where it is
	}
	// A StayLocked orbit owns the displacement (same rule as wall bounces).
	return bullet_index < (int)all_orbiting_status.size() && bullet_index < (int)all_orbiting_data.size() && all_orbiting_status[bullet_index] && all_orbiting_data[bullet_index].is_locked_orbiting && all_orbiting_data[bullet_index].lock_policy == StayLocked;
}

void BulletVolley2D::put_on_way(int bullet_index, const Vector2 &at) {
	nudge_bullet(bullet_index, at);
	show_moved_bullet(bullet_index);
}

// The volley was drawn before the zones looked at it.
void BulletVolley2D::show_moved_bullet(int bullet_index) {
	if (look_enabled || bullet_factory == nullptr || !bullet_factory->use_physics_interpolation) {
		draw_bullet(bullet_index);
	}
	write_trail_instances(bullet_index);
}

bool BulletVolley2D::zone_mirror(int bullet_index, const Vector2 &normal, real_t speed_scale, const Vector2 &at) {
	// Flying backwards along its heading (a negative speed) it still does.
	const real_t sign = all_cached_speed[(size_t)bullet_index] < 0.0 ? (real_t)-1.0 : (real_t)1.0;
	const Vector2 heading = safe_normalized2d(all_cached_direction[(size_t)bullet_index] * sign).bounce(normal);
	const real_t speed = Math::abs(all_cached_speed[(size_t)bullet_index]) * speed_scale;
	if (!Math::is_finite(speed) || !commit_reflection(bullet_index, normal, heading, speed, heading * sign, speed * sign, speed_scale, at)) {
		return false;
	}
	show_moved_bullet(bullet_index);
	zone_fire_reflect_triggers(bullet_index);
	return true;
}

bool BulletVolley2D::zone_turn(int bullet_index, const Vector2 &heading, real_t speed_scale, const Vector2 &at) {
	const size_t i = (size_t)bullet_index;
	const Vector2 flight = safe_normalized2d(all_cached_velocity[i]);
	const real_t speed = all_cached_speed[i] * speed_scale;
	const Vector2 fall = i < all_gravity_velocity.size() ? all_gravity_velocity[i] * speed_scale : Vector2();
	if (flight == Vector2() || !Math::is_finite(speed) || !fall.is_finite()) {
		return false;
	}
	if (speed_scale != (real_t)1.0) {
		all_cached_speed[i] = speed;
		if (i < all_cached_max_speed.size() && all_cached_max_speed[i] > 0.0 && Math::abs(speed) > all_cached_max_speed[i]) {
			all_cached_max_speed[i] = Math::abs(speed);
		}
		if (i < all_gravity_velocity.size()) {
			all_gravity_velocity[i] = fall;
		}
		scale_curve_speed(bullet_index, speed_scale);
	}
	turn_bullet(bullet_index, flight.x * heading.x + flight.y * heading.y, flight.x * heading.y - flight.y * heading.x);
	put_on_way(bullet_index, at);
	zone_fire_reflect_triggers(bullet_index);
	return true;
}

void BulletVolley2D::zone_fire_reflect_triggers(int bullet_index) {
	const Transform2D &pose = all_cached_instance_transforms[(size_t)bullet_index];
	sound_fire(BulletSoundData2D::SOUND_ON_BOUNCE, bullet_index, pose.get_origin());
	fire_event(EFFECT_ON_BOUNCE, bullet_index, pose);
	fx_fire_oneshot(EFFECT_ON_BOUNCE, bullet_index, pose);
}

void BulletVolley2D::zone_add_field(const ZoneFieldRules2D &rules, const ZoneVolley2D &seen, uint64_t sweep) {
	const ZoneShape2D &zone = rules.shape;
	const double reach = zone.reach() + (rules.count_bullet_size ? seen.largest_radius : 0.0);
	if (out_of_reach(seen, zone, reach)) {
		return;
	}
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i < 0 || i >= (int)all_cached_instance_origin.size() || i >= (int)all_cached_instance_transforms.size()) {
			continue;
		}
		if (out_of_reach(all_cached_instance_origin[(size_t)i], zone, reach)) {
			continue;
		}
		const ZoneShape2D::Point at = zone.to_local(all_cached_instance_origin[(size_t)i]);
		if (!zone.touches(at, rules.count_bullet_size ? (double)clash_bullet_radius(i) : 0.0)) {
			continue;
		}
		if (zone_fields_sweep != sweep) {
			zone_fields.assign((size_t)amount_bullets, ZoneField2D());
			zone_fields_sweep = sweep;
		}
		const double distance = at.length();
		ZoneField2D &field = zone_fields[(size_t)i];
		if (distance > 0.0) {
			const ZoneShape2D::Point in{ -at.x / distance, -at.y / distance };
			field.pull += zone.turn_to_global(ZoneShape2D::Point{ in.x * rules.pull + in.y * rules.swirl, in.y * rules.pull - in.x * rules.swirl });
		}
		field.pull += rules.wind;
		field.speed_scale *= (real_t)rules.speed_scale;
	}
}

} // namespace BlastBullets2D
