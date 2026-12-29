// BulletFactory2D: zones (src/zone/). Fields act right before the volleys
// move; the other zones look at the way every bullet flew right after, and
// answer the ones they met: clear, turn back, turn into pickups.

#include "bullet_spawner/pattern_spawner2d.hpp"
#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/emit_guard2d.hpp"
#include "factory/bullet_factory2d.hpp"
#include "laser/laser_volley2d.hpp"
#include "zone/bullet_zone2d.hpp"

#include <godot_cpp/classes/time.hpp>
#include <godot_cpp/classes/world2d.hpp>

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <utility>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {

BulletZone2D *zone_by_id(uint64_t id) {
	return Object::cast_to<BulletZone2D>(ObjectDB::get_instance(ObjectID(id)));
}

// The volley of an earlier look, null once user code ended its life.
BulletVolley2D *same_volley(const ZoneVolley2D &seen) {
	BulletVolley2D *volley = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(seen.id)));
	return volley != nullptr && volley->is_active && !volley->is_queued_for_deletion() && volley->get_life_id() == seen.life_id ? volley : nullptr;
}

bool still_flies(const BulletVolley2D &volley, const ZoneTouch2D &touch) {
	return volley.all_bullets_enabled_set.contains(touch.bullet) && volley.collision_epoch_for_bullet(touch.bullet) == touch.epoch;
}

// Which way a bullet leaves the zone.
struct Reflection {
	enum Kind {
		NONE, // it flies on
		HOLD_OUT, // already on its way out, but the zone caught up with it
		MIRROR,
		TURN, // to `heading`
	};
	Kind kind = NONE;
	Vector2 heading;
};

// Everything is judged by the way the bullet really flies (its fall and drift
// included), not by the way it points.
Reflection reflection_of(const BulletVolley2D &volley, const ZoneTouch2D &touch, const ZoneShape2D &shape, int mode) {
	const Reflection stays{ touch.side == ZoneShape2D::SIDE_INSIDE ? Reflection::NONE : Reflection::HOLD_OUT, Vector2() };
	const Vector2 flight = safe_normalized2d(volley.all_cached_velocity[(size_t)touch.bullet]);
	const bool inward = (double)flight.x * touch.normal.x + (double)flight.y * touch.normal.y < 0.0;
	if (flight == Vector2()) {
		return stays; // a resting bullet is pushed along
	}
	Vector2 heading;
	if (mode == BulletZone2D::REFLECT_AT_SHOOTER) {
		const PatternSpawner2D *shooter = Object::cast_to<PatternSpawner2D>(ObjectDB::get_instance(ObjectID(volley.owner_spawner_id)));
		const Vector2 way = shooter != nullptr && shooter->is_inside_tree() ? shooter->get_global_position() - touch.at : Vector2();
		heading = way.is_finite() ? safe_normalized2d(way) : Vector2();
		if (heading == Vector2()) {
			mode = BulletZone2D::REFLECT_BACK; // nobody there any more
		} else if (!touch.fresh && (double)flight.x * heading.x + (double)flight.y * heading.y > 0.99) {
			return Reflection(); // on its way to the shooter, through the zone if need be
		}
	}
	const bool anyway = touch.fresh && (mode == BulletZone2D::REFLECT_AT_SHOOTER || mode == BulletZone2D::REFLECT_OUTWARD);
	if (!inward && !anyway) {
		return stays;
	}
	switch (mode) {
		case BulletZone2D::REFLECT_MIRROR:
			return Reflection{ Reflection::MIRROR, flight.bounce(touch.normal) };
		case BulletZone2D::REFLECT_BACK:
			heading = -flight;
			break;
		case BulletZone2D::REFLECT_OUTWARD: {
			const ZoneShape2D::Point from_center = shape.to_local(touch.at);
			const double distance = from_center.length();
			heading = touch.side == ZoneShape2D::SIDE_HOLE || !(distance > 0.0) ? touch.normal : shape.turn_to_global(ZoneShape2D::Point{ from_center.x / distance, from_center.y / distance });
			break;
		}
		default:
			break;
	}
	return Reflection{ Reflection::TURN, heading };
}

} // namespace

bool BulletFactory2D::zone_is_here(const BulletZone2D &zone) const {
	return is_ready && !is_tearing_down && is_inside_tree() && zone.is_inside_tree() && zone.get_world_2d() == get_world_2d();
}

bool BulletFactory2D::zone_may_take(const BulletZone2D &zone, const BulletVolley2D &volley) const {
	return volley.is_active && !volley.is_pickup_volley() && !volley.is_queued_for_deletion() && can_hit(zone.get_settings().can_hit_mask, volley.get_collision_mask());
}

bool BulletFactory2D::any_zone_may_take(const std::vector<BulletZone2D *> &zones, const BulletVolley2D &volley) const {
	return std::any_of(zones.begin(), zones.end(), [&](const BulletZone2D *zone) { return zone_may_take(*zone, volley); });
}

// A volley no zone may take costs one test here, whatever its size.
void BulletFactory2D::prepare_zones() {
	zone_stats = ZoneStats2D();
	std::vector<BulletZone2D *> answering;
	std::vector<std::pair<BulletZone2D *, ZoneFieldRules2D>> fields;
	std::vector<BulletZone2D *> pulling;
	for (BulletZone2D *zone : BulletZone2D::zones_in_tree) {
		if (!zone->is_on() || !zone_is_here(*zone)) {
			continue;
		}
		++zone_stats.zones;
		if (zone->has_answer()) {
			answering.push_back(zone);
		}
		ZoneFieldRules2D rules;
		if (zone->read_field(rules)) {
			fields.emplace_back(zone, rules);
			pulling.push_back(zone);
		}
	}
	if (answering.empty() && fields.empty()) {
		return;
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();
	for (const VolleyIterationEntry &entry : iteration_scratch) {
		BulletVolley2D *volley = entry.volley;
		if (volley == nullptr) {
			continue;
		}
		const bool answered = any_zone_may_take(answering, *volley);
		const bool pulled = any_zone_may_take(pulling, *volley);
		if (answered) {
			volley->zone_way.begin(volley->all_cached_instance_origin, volley->volley_generation, sweep_counter);
		}
		if (pulled) {
			const ZoneVolley2D seen = volley->zone_measure();
			for (const auto &[zone, rules] : fields) {
				if (zone_may_take(*zone, *volley)) {
					volley->zone_add_field(rules, seen, sweep_counter);
				}
			}
		}
		if (answered || pulled) {
			zone_stats.bullets += volley->get_active_bullet_count();
		}
	}
	zone_stats.pass_usec = Time::get_singleton()->get_ticks_usec() - started;
}

void BulletFactory2D::measure_volleys_for_zones(const std::vector<BulletZone2D *> &zones, std::vector<ZoneVolley2D> &r_seen) const {
	r_seen.clear();
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		if (any_zone_may_take(zones, *volley)) {
			r_seen.push_back(volley->zone_measure());
		}
	}
}

bool BulletFactory2D::run_zone_pass() {
	++zone_passes;
	std::vector<uint64_t> zones;
	std::vector<BulletZone2D *> answering; // until user code runs
	for (BulletZone2D *zone : BulletZone2D::zones_in_tree) {
		if (zone->is_on() && zone_is_here(*zone) && zone->has_answer()) {
			zones.push_back((uint64_t)zone->get_instance_id());
			answering.push_back(zone);
		}
	}
	const uint64_t started = zones.empty() ? 0 : Time::get_singleton()->get_ticks_usec();
	const LifeWatch watch = watch_life();
	const uint64_t self_id = (uint64_t)get_instance_id();
	std::vector<ZoneVolley2D> seen;
	if (!zones.empty()) {
		measure_volleys_for_zones(answering, seen);
	}
	double longest_way = 0.0;
	for (const ZoneVolley2D &entry : seen) {
		longest_way = MAX(longest_way, entry.longest_way);
	}
	for (const uint64_t id : zones) {
		BulletZone2D *zone = zone_by_id(id);
		ZoneLook2D look;
		if (zone == nullptr || !zone->is_on() || !zone_is_here(*zone) || !zone->has_answer() || !zone->begin_look(self_id, zone_passes, longest_way, look)) {
			continue;
		}
		int answered = 0;
		if (!answer_zone(*zone, look, seen, false, answered) || watch.died()) {
			return false;
		}
		if (sweep_paused()) {
			break;
		}
	}
	for (BulletVolley2D *volley : living_volleys.in_order()) {
		volley->zone_way.end();
	}
	if (!zones.empty()) {
		zone_stats.pass_usec += Time::get_singleton()->get_ticks_usec() - started;
	}
	return true;
}

Dictionary BulletFactory2D::debug_get_zone_stats() const {
	Dictionary d;
	d["zones"] = zone_stats.zones;
	d["bullets"] = zone_stats.bullets;
	d["pass_usec"] = (int64_t)zone_stats.pass_usec;
	return d;
}

int BulletFactory2D::zone_pulse(BulletZone2D &zone) {
	if (is_factory_busy) {
		UtilityFunctions::push_error("BulletZone2D.pulse: BulletFactory2D is busy (bullets are being taken out right now). Pulse after it, e.g. from the next frame, nothing answered.");
		return 0;
	}
	ZoneLook2D look;
	if (!zone.is_usable() || !zone.read_shape(look.now)) {
		return 0;
	}
	look.set_path(look.now, look.now, 0.0);
	look.count_bullet_size = zone.get_settings().count_bullet_size;
	look.solid = zone.get_settings().response == BulletZone2D::RESPONSE_REFLECT;
	std::vector<ZoneVolley2D> seen;
	measure_volleys_for_zones({ &zone }, seen);
	int answered = 0;
	answer_zone(zone, look, seen, true, answered);
	return answered;
}

int BulletFactory2D::zone_count(const BulletZone2D &zone, const ZoneShape2D &shape) const {
	int count = 0;
	for (const BulletVolley2D *volley : living_volleys.in_order()) {
		if (zone_may_take(zone, *volley)) {
			count += volley->zone_count(shape, zone.get_settings().count_bullet_size);
		}
	}
	return count;
}

bool BulletFactory2D::answer_zone(BulletZone2D &zone, const ZoneLook2D &look, const std::vector<ZoneVolley2D> &seen, bool pulse, int &r_answered) {
	const uint64_t zone_id = (uint64_t)zone.get_instance_id();
	const uint64_t self_id = (uint64_t)get_instance_id();
	const LifeWatch watch = watch_life();
	const bool remembers = zone.get_settings().enabled && (zone.get_settings().response == BulletZone2D::RESPONSE_REFLECT || zone.get_settings().response == BulletZone2D::RESPONSE_LET_THROUGH);
	// ---- Who met it, who left it (no user code).
	std::vector<ZoneCatch2D> catches;
	for (const ZoneVolley2D &entry : seen) {
		const BulletVolley2D *volley = same_volley(entry);
		if (volley == nullptr || !zone_may_take(zone, *volley)) {
			continue;
		}
		ZoneCatch2D found;
		// A pulse meets everyone anew, wherever the zone found them before.
		volley->zone_look(look, entry, remembers && !pulse ? zone.find_marks(self_id, entry, zone_passes) : nullptr, found);
		if (found.touches.empty() && found.left.empty()) {
			continue;
		}
		found.seen = entry;
		if (remembers) {
			ZoneMarks2D &marks = zone.marks_for(self_id, entry, zone_passes);
			for (const int bullet : found.left) {
				marks.clear(bullet);
			}
			for (const ZoneTouch2D &touch : found.touches) {
				if (pulse && marks.find(touch.bullet, touch.epoch) != nullptr) {
					continue; // it came from where it came from
				}
				marks.set(touch.bullet, volley->amount_bullets, touch.epoch, touch.side);
			}
		}
		catches.push_back(std::move(found));
	}
	if (!pulse) {
		zone.end_look(self_id, zone_passes);
	}
	// A handler may free anything, or switch the zone off to spare the bullets.
	auto goes_on = [&]() { return !watch.died() && !user_code_freed2d(&zone, zone_id) && zone.is_usable() && (pulse || zone.get_settings().enabled); };

	// ---- Signals first: every bullet is still what it was.
	for (const bool entering : { true, false }) {
		const StringName signal = entering ? "bullets_entered" : "bullets_exited";
		for (const ZoneCatch2D &found : catches) {
			if (!zone.has_connections(signal)) {
				break;
			}
			BulletVolley2D *volley = same_volley(found.seen);
			PackedInt32Array indexes;
			PackedVector2Array positions;
			if (volley == nullptr) {
				continue;
			}
			if (entering) {
				for (const ZoneTouch2D &touch : found.touches) {
					if (touch.fresh && still_flies(*volley, touch)) {
						indexes.push_back(touch.bullet);
						positions.push_back(touch.at);
					}
				}
			} else {
				for (const int bullet : found.left) {
					if (volley->all_bullets_enabled_set.contains(bullet)) {
						indexes.push_back(bullet);
					}
				}
			}
			if (indexes.is_empty()) {
				continue;
			}
			note_user_code();
			if (entering) {
				emit_guarded2d(&zone, zone.emit_guard, signal, volley, indexes, positions);
			} else {
				emit_guarded2d(&zone, zone.emit_guard, signal, volley, indexes);
			}
			if (!goes_on()) {
				return !watch.died();
			}
		}
	}

	// ---- The answer.
	const bool had_room = !zone.is_used_up();
	switch (zone.get_settings().response) {
		case BulletZone2D::RESPONSE_CLEAR:
			zone_clear(zone, look, catches, r_answered);
			break;
		case BulletZone2D::RESPONSE_REFLECT:
			zone_reflect(zone, look.now, catches, pulse, r_answered);
			break;
		case BulletZone2D::RESPONSE_PICKUPS:
			zone_convert(zone, catches, r_answered);
			break;
		default: {
			for (const ZoneCatch2D &found : catches) {
				r_answered += (int)found.touches.size();
			}
			Ref<BulletStatus2D> status = !user_code_freed2d(&zone, zone_id) ? zone.get_bullet_status() : Ref<BulletStatus2D>();
			GuardedStatusDrop2D drop_guard{ this, life_token(), nullptr, &status };
			if (status.is_valid()) {
				for (const ZoneCatch2D &found : catches) {
					for (const ZoneTouch2D &touch : found.touches) {
						if (!touch.fresh) {
							continue;
						}
						if (!goes_on()) {
							return !watch.died();
						}
						BulletVolley2D *volley = same_volley(found.seen);
						if (volley != nullptr && still_flies(*volley, touch)) {
							volley->status_give_bullet(touch.bullet, status, -1.0, 1.0, zone_id);
						}
					}
				}
			}
			break;
		}
	}
	if (watch.died()) {
		return false;
	}
	if (!user_code_freed2d(&zone, zone_id) && had_room && zone.is_used_up()) {
		note_user_code();
		emit_guarded2d(&zone, zone.emit_guard, "used_up");
	}
	return !watch.died();
}

void BulletFactory2D::zone_clear(BulletZone2D &zone, const ZoneLook2D &look, const std::vector<ZoneCatch2D> &catches, int &r_answered) {
	const uint64_t zone_id = (uint64_t)zone.get_instance_id();
	const LifeWatch watch = watch_life();
	int room = zone.room();
	std::vector<BulletsTaken2D> records;
	int cleared = 0;
	is_factory_busy = true;
	for (const ZoneCatch2D &found : catches) {
		BulletVolley2D *volley = same_volley(found.seen);
		if (volley == nullptr || room <= 0) {
			continue;
		}
		std::vector<int> indexes;
		std::vector<uint64_t> epochs;
		for (const ZoneTouch2D &touch : found.touches) {
			if (room > 0 && still_flies(*volley, touch)) {
				indexes.push_back(touch.bullet);
				epochs.push_back(touch.epoch);
				--room;
			}
		}
		cleared += clear_picked_bullets(volley, found.seen.id, indexes, &epochs, records);
		if (watch.died()) {
			return;
		}
	}
	is_factory_busy = false;
	if (!user_code_freed2d(&zone, zone_id)) {
		if (zone.get_settings().ends_lasers) {
			for (LaserVolley2D *laser : living_lasers.in_order()) {
				if (room > 0 && laser_listed(laser) && laser->get_laser_data().is_valid() && can_hit(zone.get_settings().can_hit_mask, laser->get_laser_data()->get_collision_mask()) && laser->touches_zone(look)) {
					laser->end_laser(true); // no user code: the next tick announces it
					++cleared;
					--room;
				}
			}
		}
		zone.note_taken(cleared);
	}
	r_answered += cleared;
	announce_cleared_bullets(records);
}

void BulletFactory2D::zone_convert(BulletZone2D &zone, const std::vector<ZoneCatch2D> &catches, int &r_answered) {
	const Ref<BulletPickupData2D> pickup = zone.get_pickup();
	Node2D *collector = zone.collector();
	if (pickup.is_null() || collector == nullptr) {
		return;
	}
	const uint64_t zone_id = (uint64_t)zone.get_instance_id();
	const LifeWatch watch = watch_life();
	int room = zone.room();
	PickupSelection selection;
	selection.kind = PickupSelection::PICKED;
	for (const ZoneCatch2D &found : catches) {
		const BulletVolley2D *volley = same_volley(found.seen);
		if (volley == nullptr) {
			continue;
		}
		std::vector<int> indexes;
		for (const ZoneTouch2D &touch : found.touches) {
			if (room > 0 && still_flies(*volley, touch)) {
				indexes.push_back(touch.bullet);
				--room;
			}
		}
		if (!indexes.empty()) {
			selection.picked.emplace_back(found.seen.volley, std::move(indexes));
		}
	}
	if (selection.picked.empty()) {
		return;
	}
	int converted = 0;
	convert_to_pickups_impl("BulletZone2D", pickup, collector, selection, &converted);
	r_answered += converted;
	if (watch.died() || user_code_freed2d(&zone, zone_id)) {
		return;
	}
	if (converted == 0) {
		zone.note_refused();
	} else {
		zone.note_taken(converted);
	}
}

void BulletFactory2D::zone_reflect(BulletZone2D &zone, const ZoneShape2D &shape, const std::vector<ZoneCatch2D> &catches, bool pulse, int &r_answered) {
	const uint64_t zone_id = (uint64_t)zone.get_instance_id();
	const LifeWatch watch = watch_life();
	for (const ZoneCatch2D &found : catches) {
		// `data` of the last round may have been the last Ref: a script's
		// PREDELETE is user code.
		if (watch.died() || user_code_freed2d(&zone, zone_id)) {
			return;
		}
		BulletVolley2D *volley = same_volley(found.seen);
		if (volley == nullptr) {
			continue;
		}
		const ZoneSettings2D &s = zone.get_settings();
		const Ref<BulletVolleyData2D> data = zone.get_reflected_data();
		int room = zone.room();
		std::vector<ZoneTouch2D> turned;
		std::vector<Transform2D> poses;
		for (const ZoneTouch2D &touch : found.touches) {
			if (!still_flies(*volley, touch)) {
				continue;
			}
			const bool stays_put = volley->zone_cannot_turn(touch.bullet);
			if (stays_put && data.is_null()) {
				continue;
			}
			const Reflection r = reflection_of(*volley, touch, shape, s.reflect_mode);
			if (r.kind == Reflection::NONE || room <= 0) {
				continue;
			}
			if (r.kind == Reflection::HOLD_OUT) {
				if (!stays_put) {
					volley->put_on_way(touch.bullet, touch.at);
				}
				continue;
			}
			if (data.is_valid()) {
				poses.emplace_back(r.heading.angle(), touch.at);
			} else if (!(r.kind == Reflection::MIRROR ? volley->zone_mirror(touch.bullet, touch.normal, (real_t)s.reflect_speed_scale, touch.at) : volley->zone_turn(touch.bullet, r.heading, (real_t)s.reflect_speed_scale, touch.at))) {
				continue;
			}
			turned.push_back(touch);
			--room;
		}
		if (turned.empty()) {
			continue;
		}
		// `volley` carries them from here on: itself, or their replacements.
		if (data.is_valid()) {
			volley = replace_reflected_bullets(zone, found.seen, data, turned, poses);
			if (watch.died()) {
				return;
			}
		}
		if (volley == nullptr) {
			if (user_code_freed2d(&zone, zone_id)) {
				return;
			}
			continue;
		}
		r_answered += (int)turned.size();
		if (user_code_freed2d(&zone, zone_id)) {
			return;
		}
		zone.note_taken((int)turned.size());
		if (zone.has_connections("bullets_reflected")) {
			PackedInt32Array indexes;
			for (size_t k = 0; k < turned.size(); ++k) {
				indexes.push_back(data.is_valid() ? (int32_t)k : turned[k].bullet);
			}
			note_user_code();
			emit_guarded2d(&zone, zone.emit_guard, "bullets_reflected", volley, indexes);
		}
		if (watch.died() || user_code_freed2d(&zone, zone_id)) {
			return;
		}
		{
			Ref<BulletStatus2D> status = zone.get_bullet_status();
			GuardedStatusDrop2D drop_guard{ this, life_token(), nullptr, &status };
			if (status.is_valid() && (pulse || zone.get_settings().enabled)) {
				const uint64_t volley_id = (uint64_t)volley->get_instance_id();
				const int volley_life = volley->get_life_id();
				for (size_t k = 0; k < turned.size(); ++k) {
					if (!turned[k].fresh) {
						continue;
					}
					BulletVolley2D *live = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(volley_id)));
					if (live != volley || !live->is_active || live->is_queued_for_deletion() || live->get_life_id() != volley_life) {
						break;
					}
					const int bullet = data.is_valid() ? (int)k : turned[k].bullet;
					if (!live->all_bullets_enabled_set.contains(bullet)) {
						continue;
					}
					if (data.is_null() && live->collision_epoch_for_bullet(bullet) != turned[k].epoch) {
						continue;
					}
					live->status_give_bullet(bullet, status, -1.0, 1.0, zone_id);
					if (watch.died() || user_code_freed2d(&zone, zone_id)) {
						return;
					}
				}
			}
		}
		if (watch.died() || user_code_freed2d(&zone, zone_id)) {
			return;
		}
		if (!zone.is_usable() || !(pulse || zone.get_settings().enabled)) {
			return;
		}
	}
}

BulletVolley2D *BulletFactory2D::replace_reflected_bullets(BulletZone2D &zone, const ZoneVolley2D &seen, const Ref<BulletVolleyData2D> &data, const std::vector<ZoneTouch2D> &turned, const std::vector<Transform2D> &poses) {
	const uint64_t zone_id = (uint64_t)zone.get_instance_id();
	const uint64_t self_id = (uint64_t)get_instance_id();
	const LifeWatch watch = watch_life();
	const real_t speed_scale = (real_t)zone.get_settings().reflect_speed_scale;
	// The new ones first: a refused spawn never costs a bullet.
	BulletVolley2D *fresh = spawn_volley_span(data, poses.data(), (int)poses.size());
	if (watch.died()) {
		return nullptr;
	}
	if (fresh == nullptr) {
		if (!user_code_freed2d(&zone, zone_id)) {
			zone.note_refused(); // the spawn said why
		}
		return nullptr;
	}
	if (speed_scale != (real_t)1.0) {
		fresh->apply_speed_factors(std::vector<real_t>(poses.size(), speed_scale).data(), (int)poses.size());
	}
	ZoneVolley2D born;
	born.id = (uint64_t)fresh->get_instance_id();
	born.life_id = fresh->get_life_id();
	if (!user_code_freed2d(&zone, zone_id) && zone.is_on()) {
		// They leave the zone: it answered them already.
		ZoneMarks2D &marks = zone.marks_for(self_id, born, zone_passes);
		for (int i = 0; i < fresh->amount_bullets; ++i) {
			marks.set(i, fresh->amount_bullets, fresh->collision_epoch_for_bullet(i), ZoneShape2D::SIDE_OUTSIDE);
		}
	}
	if (BulletVolley2D *old = same_volley(seen)) {
		std::vector<int> indexes;
		std::vector<uint64_t> epochs;
		for (const ZoneTouch2D &touch : turned) {
			if (still_flies(*old, touch)) {
				old->zone_fire_reflect_triggers(touch.bullet);
				indexes.push_back(touch.bullet);
				epochs.push_back(touch.epoch);
			}
		}
		is_factory_busy = true;
		old->disable_bullets_bulk(indexes, -1, &epochs, -1, false, "reflect"); // attachment callbacks: user code
		if (watch.died()) {
			return nullptr;
		}
		is_factory_busy = false;
	}
	return same_volley(born);
}

} // namespace BlastBullets2D
