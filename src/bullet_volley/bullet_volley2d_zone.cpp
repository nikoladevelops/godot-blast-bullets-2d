// Bullets and the zones around them (BulletZone2D): which bullets met a zone
// since the last pass, turning one back, and the forces of a field. The factory
// drives it (bullet_factory2d_zone.cpp); nothing here runs user code.

#include "bullet_volley/bullet_volley2d_internal.hpp"

#include <algorithm>
#include <cmath>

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

} // namespace

void BulletVolley2D::zone_note_origins(uint64_t sweep) {
	// A handler ended the last sweep before any zone looked: both ways are one.
	const bool goes_on = zone_way_starts() != nullptr && zone_origins_sweep + 1 == sweep;
	zone_origins_sweep = sweep;
	if (goes_on) {
		return;
	}
	zone_origins = all_cached_instance_origin;
	zone_origins_life = volley_generation;
	zone_origins_pending = true;
}

void BulletVolley2D::note_jump(int bullet_index) {
	note_new_place(bullet_index);
	if (zone_origins_pending && bullet_index < (int)zone_origins.size()) {
		zone_origins[(size_t)bullet_index] = all_cached_instance_origin[(size_t)bullet_index];
	}
}

const Vector2 *BulletVolley2D::zone_way_starts() const {
	return zone_origins_pending && zone_origins_life == volley_generation && zone_origins.size() == all_cached_instance_origin.size() ? zone_origins.data() : nullptr;
}

ZoneVolley2D BulletVolley2D::zone_measure() {
	ZoneVolley2D seen;
	seen.volley = this;
	seen.id = get_cached_instance_id();
	seen.life_id = volley_generation;
	const Vector2 *starts = zone_way_starts();
	double way = 0.0;
	double stretch = 0.0;
	bool first = true;
	for (const int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i < 0 || i >= (int)all_cached_instance_origin.size() || i >= (int)all_cached_instance_transforms.size()) {
			continue;
		}
		const Vector2 &at = all_cached_instance_origin[(size_t)i];
		if (first) {
			seen.low = at;
			seen.high = at;
			first = false;
		}
		seen.low = Vector2(MIN(seen.low.x, at.x), MIN(seen.low.y, at.y));
		seen.high = Vector2(MAX(seen.high.x, at.x), MAX(seen.high.y, at.y));
		if (starts != nullptr) {
			const double x = (double)at.x - starts[i].x;
			const double y = (double)at.y - starts[i].y;
			way = std::max(way, x * x + y * y);
		}
		const Transform2D &pose = all_cached_instance_transforms[(size_t)i];
		const double wide = (double)pose.columns[0].x * pose.columns[0].x + (double)pose.columns[0].y * pose.columns[0].y;
		const double tall = (double)pose.columns[1].x * pose.columns[1].x + (double)pose.columns[1].y * pose.columns[1].y;
		stretch = std::max(stretch, std::max(wide, tall));
	}
	seen.longest_way = std::sqrt(way);
	seen.largest_radius = graze_shape_bound_radius2d(cached_effective_shape_type, cached_circle_radius, cached_rect_size, cached_capsule_height) * std::sqrt(stretch);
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
			touch.side = mark->side;
			// Deeper than it can have come in one step: it was let in, or
			// began inside. It is turned where it is, never thrown out.
			const double way = std::hypot((double)at.x - from.x, (double)at.y - from.y) + look.shift + std::abs(look.turned) * here.length() + 1.0;
			if (touch.side != ZoneShape2D::SIDE_INSIDE && zone.way_out(here, radius, touch.side).depth > way) {
				touch.side = ZoneShape2D::SIDE_INSIDE;
			}
			const ZoneShape2D::WayOut out = zone.way_out(here, radius, touch.side);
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
		touch.side = starts != nullptr ? look.before.side_of(look.before.to_local(from), radius) : ZoneShape2D::SIDE_INSIDE;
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
	if (formation_holds(bullet_index)) {
		return true; // its formation decides where it is
	}
	// A StayLocked orbit owns the displacement (same rule as wall bounces).
	return bullet_index < (int)all_orbiting_status.size() && bullet_index < (int)all_orbiting_data.size() && all_orbiting_status[bullet_index] && all_orbiting_data[bullet_index].is_locked_orbiting && all_orbiting_data[bullet_index].lock_policy == StayLocked;
}

void BulletVolley2D::zone_place(int bullet_index, const Vector2 &at) {
	nudge_bullet(bullet_index, at);
	show_moved_bullet(bullet_index);
}

// The volley was drawn before the zones looked at it.
void BulletVolley2D::show_moved_bullet(int bullet_index) {
	if (bullet_factory == nullptr || !bullet_factory->use_physics_interpolation) {
		multi->set_instance_transform_2d(bullet_index, to_local_for_multimesh(all_cached_instance_transforms[(size_t)bullet_index]));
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
	zone_place(bullet_index, at);
	zone_fire_reflect_triggers(bullet_index);
	return true;
}

void BulletVolley2D::zone_fire_reflect_triggers(int bullet_index) {
	const Transform2D &pose = all_cached_instance_transforms[(size_t)bullet_index];
	sound_fire(BulletSoundData2D::SOUND_ON_BOUNCE, bullet_index, pose.get_origin());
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
