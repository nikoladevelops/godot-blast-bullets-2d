// BulletFactory2D clashes: the per-sweep clash pass. Gathers every armed bullet
// (BulletVolley2D::clash_rules) and laser beam, lets ClashSolver2D find who met
// whom during the tick, then lets each side react by its own BulletClash2D
// (what it reacts to: its clash_mask against the other's clash_layer): bounce
// off, count toward its durability (destroyed at it), or only report. A pair
// reacts once when it starts touching (Destroy, Report and the signal); a
// Bounce pair keeps pushing apart while it overlaps. Free while nothing is
// armed (one int check per sweep).

#include "factory/bullet_factory2d_internal.hpp"

#include "core/cached_string_names2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/signal_route2d.hpp"
#include "laser/laser_volley2d.hpp"

#include <godot_cpp/classes/time.hpp>

#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

void BulletFactory2D::set_clash_max_contacts(int value) {
	if (value < 0) {
		UtilityFunctions::push_error("BulletFactory2D: clash_max_contacts must be >= 0 (0 = no cap), keeping the old value.");
		return;
	}
	clash_max_contacts = value;
}

void BulletFactory2D::note_clash_ways() {
	for (const VolleyIterationEntry &entry : iteration_scratch) {
		if (entry.volley != nullptr && entry.volley->clash_rules() != nullptr) {
			entry.volley->clash_way.begin(entry.volley->all_cached_instance_origin, entry.volley->volley_generation, sweep_counter);
		}
	}
}

// Kept out of the sweep loop on purpose (§15.3).
_NO_INLINE_ bool BulletFactory2D::run_clash_pass(const bool &alive) {
	clash_stats = ClashStats2D();
	clash_stats.armed_volleys = clash_armed_volleys;
	if (clash_armed_volleys <= 0) {
		clash_solver.forget_pairs(); // the last armed volley left
		return true;
	}
	if (!(time_scale > 0.0)) {
		return true; // a frozen bullet world touches nothing new (contacts are kept)
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();

	// ---- Gather, meet and settle (no user code).
	clash_solver.begin(BulletClash2D::CLASH_BOUNCE, BulletClash2D::CLASH_DESTROY, clash_max_contacts);
	// Status Refs gathered into groups/beams must not outlive this pass (and
	// dropping a last Ref runs script PREDELETE: guarded).
	struct StatusDropGuard {
		BulletFactory2D *factory;
		const bool &alive;
		~StatusDropGuard() {
			if (alive) {
				guarded_user_call2d(factory, factory->emit_guard, [&]() { factory->clash_solver.drop_statuses(); });
			}
		}
	} status_drop_guard{ this, alive };
	const auto each_armed_volley = [this](const auto &visit) {
		for (BulletVolley2D *volley : living_volleys.in_order()) {
			if (volley->is_active && !volley->is_queued_for_deletion() && volley->clash_rules() != nullptr) {
				visit(volley, *volley->clash_rules());
			}
		}
	};
	ClashCensus2D census;
	each_armed_volley([&census](BulletVolley2D *, const BulletClash2D &rules) {
		census.add(rules.clash_layer, rules.clash_mask);
	});
	for (const LaserVolley2D *laser : living_lasers.in_order()) {
		if (!laser->is_queued_for_deletion() && laser->can_clash()) {
			census.add(laser->clash_rules()->clash_layer, 0); // beams never react
		}
	}
	each_armed_volley([this, &census](BulletVolley2D *volley, const BulletClash2D &rules) {
		if (census.concerns(rules.clash_layer, rules.clash_mask, rules.with_same_volley)) {
			volley->clash_gather(clash_solver, sweep_counter);
		} else {
			volley->clash_way.end(); // looked at: the next one starts here
		}
	});
	clash_stats.bullets = (int)clash_solver.get_bodies().size();
	if (clash_solver.get_bodies().empty()) {
		clash_solver.forget_pairs();
		clash_stats.pass_usec = Time::get_singleton()->get_ticks_usec() - started;
		return true;
	}
	clash_solver.meet_bodies();
	clash_stats.full = clash_solver.is_full();
	if (clash_stats.full && !clash_full_warned) {
		UtilityFunctions::push_warning(vformat("BulletFactory2D: clash_max_contacts (%d) reached, too many bullets overlap each other: the rest of this frame's clashes between bullets are skipped (smaller clash radius_scale, with_same_volley off, or raise it, 0 = no cap).", clash_max_contacts));
	}
	clash_full_warned = clash_stats.full;
	for (LaserVolley2D *laser : living_lasers.in_order()) {
		if (!laser->is_queued_for_deletion() && laser->can_clash()) {
			laser->clash_meet(clash_solver);
		}
	}
	clash_solver.settle();
	clash_stats.pairs_tested = clash_solver.get_pairs_tested();
	clash_stats.contacts = clash_solver.get_contacts_found();

	// ---- What moves (no user code). One bounce per bullet and pass; a pair
	// that keeps overlapping keeps being pushed apart.
	for (const ClashContact2D &k : clash_solver.get_bounces()) {
		const ClashGroup2D &group = clash_solver.group_of(k.self);
		// A beam is solid: the bullet takes the whole overlap (and a margin).
		const real_t push = k.push + (real_t)(k.beam >= 0 ? 1.0 : 0.5);
		if (group.volley->clash_bounce(clash_solver.get_bodies()[(size_t)k.self].bullet, k.normal, group.rules.bounce_strength, k.place + k.normal * push)) {
			++clash_stats.bounces;
		}
	}
	for (const ClashContact2D &k : clash_solver.get_ends()) {
		clash_solver.group_of(k.self).volley->put_on_way(clash_solver.get_bodies()[(size_t)k.self].bullet, k.place);
	}

	// ---- The signals, then Destroy (user code: re-check everything by id).
	auto lives = [this](int body) -> bool {
		const ClashGroup2D &g = clash_solver.group_of(body);
		BulletVolley2D *v = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(g.volley_id)));
		return v == g.volley && v->is_active && !v->is_queued_for_deletion() && (uint32_t)v->get_life_id() == g.life && v->all_bullets_enabled_set.contains(clash_solver.get_bodies()[(size_t)body].bullet);
	};
	const StringName &clash_signal = CachedStringNames2D::get().bullet_clashed;
	// Met on the way: a handler that takes one of the two out at its first
	// clash spares what it would have met later (the solver foresaw Destroy).
	std::vector<double> gone;
	if (clash_solver.has_passed()) {
		gone.assign(clash_solver.get_bodies().size(), Math::INF);
	}
	const auto note_gone = [&](int body, double t) {
		if (!gone.empty() && body >= 0 && gone[(size_t)body] > t && !lives(body)) {
			gone[(size_t)body] = t;
		}
	};
	for (const ClashContact2D &k : clash_solver.get_contacts()) {
		if (!lives(k.self) || (!gone.empty() && k.other >= 0 && gone[(size_t)k.other] < k.t)) {
			continue; // destroyed by an earlier contact, or a handler took it
		}
		const ClashGroup2D &group = clash_solver.group_of(k.self);
		const int bullet = clash_solver.get_bodies()[(size_t)k.self].bullet;
		if (debugger_hears_bullets) {
			group.volley->clash_mark(bullet, k.place, k.beam >= 0 ? "clashed with a laser" : "clashed with a bullet");
		}
		// The signal first, while the bullet is alive in the handler (like hits).
		Object *emitter = this;
		if (group.owner_id != 0) {
			Object *owner = ObjectDB::get_instance(ObjectID(group.owner_id));
			emitter = owner != nullptr ? route_owned_signal2d(owner, this, clash_signal) : this;
		}
		if (emitter != nullptr && emitter->has_connections(clash_signal)) {
			Object *other = nullptr;
			int other_index = -1;
			if (k.beam >= 0) {
				const ClashBeam2D &beam = clash_solver.get_beams()[(size_t)k.beam];
				other = ObjectDB::get_instance(ObjectID(beam.laser_id)) == (Object *)beam.laser ? (Object *)beam.laser : nullptr;
				other_index = beam.beam;
			} else {
				const ClashGroup2D &o = clash_solver.group_of(k.other);
				other = ObjectDB::get_instance(ObjectID(o.volley_id)) == (Object *)o.volley ? (Object *)o.volley : nullptr;
				other_index = clash_solver.get_bodies()[(size_t)k.other].bullet;
			}
			note_user_code();
			emit_on2d(emitter, clash_signal, group.volley, bullet, other, other_index, k.point);
			if (!sweep_may_continue(alive)) {
				return false;
			}
			++clash_stats.reports;
			note_gone(k.other, k.t);
			if (!lives(k.self)) {
				note_gone(k.self, k.t);
				continue; // the handler cleared, pooled or freed it
			}
		}
		if (group.rules.response == BulletClash2D::CLASH_DESTROY) {
			if (group.volley->clash_hit(bullet, group.rules.durability)) {
				++clash_stats.destroyed;
			}
			if (!sweep_may_continue(alive)) {
				return false; // a disable callback freed this factory
			}
			note_gone(k.self, k.t);
		}
		// Fresh contact survived: the other side's gives_statuses apply.
		if (lives(k.self)) {
			const std::vector<Ref<BulletStatus2D>> *give = nullptr;
			uint64_t give_source_id = 0;
			if (k.beam >= 0) {
				const ClashBeam2D &beam = clash_solver.get_beams()[(size_t)k.beam];
				if (!beam.gives_statuses.empty()) {
					give = &beam.gives_statuses;
					give_source_id = beam.owner_id != 0 ? beam.owner_id : beam.laser_id;
				}
			} else if (k.other >= 0) {
				const ClashGroup2D &other_group = clash_solver.group_of(k.other);
				if (!other_group.gives_statuses.empty()) {
					give = &other_group.gives_statuses;
					give_source_id = other_group.owner_id;
				}
			}
			if (give != nullptr) {
				{
					std::vector<Ref<BulletStatus2D>> to_give = *give;
					GuardedStatusDrop2D drop_guard{ this, life_token(), &to_give, nullptr };
					for (const Ref<BulletStatus2D> &status : to_give) {
						if (!lives(k.self)) {
							note_gone(k.self, k.t);
							break;
						}
						group.volley->status_give_bullet(bullet, status, -1.0, 1.0, give_source_id);
						if (!sweep_may_continue(alive)) {
							return false;
						}
					}
				}
				if (!sweep_may_continue(alive)) {
					return false;
				}
				if (!lives(k.self)) {
					note_gone(k.self, k.t);
				}
			}
		}
	}
	clash_stats.pass_usec = Time::get_singleton()->get_ticks_usec() - started;
	return true;
}

// ---- Clash-aware bombs and shields: one clash of every armed bullet in an
// area against `clash` (a clash body at the area). A bullet reacts when its
// mask holds clash.clash_layer, by its OWN response: Destroy (durability),
// Bounce (pushed out of the area and reflected off its edge), Report.
int BulletFactory2D::clash_bullets_in_circle(const Vector2 &center, real_t radius, const Ref<BulletClash2D> &clash) {
	return clash_bullets_in_area("clash_bullets_in_circle", true, center, radius, Rect2(), clash);
}

int BulletFactory2D::clash_bullets_in_rect(const Rect2 &rect, const Ref<BulletClash2D> &clash) {
	return clash_bullets_in_area("clash_bullets_in_rect", false, Vector2(), 0.0, rect, clash);
}

int BulletFactory2D::clash_bullets_in_area(const char *function_name, bool circle, const Vector2 &center, real_t radius, const Rect2 &rect, const Ref<BulletClash2D> &clash) {
	Rect2 normalized;
	if (!area_args_valid(function_name, circle, center, radius, rect, normalized)) {
		return 0;
	}
	if (clash.is_null()) {
		UtilityFunctions::push_error(String(function_name) + ": clash must be a BulletClash2D (its clash_layer is what the bullets react to), nothing changed.");
		return 0;
	}
	if (is_factory_busy) {
		UtilityFunctions::push_error(String(function_name) + ": BulletFactory2D is busy (a sweep is running). Clash after it, e.g. from the next frame.");
		return 0;
	}
	if (!is_ready || is_tearing_down) {
		UtilityFunctions::push_error(String(function_name) + ": BulletFactory2D is not ready or is being freed. Ignoring the request.");
		return 0;
	}
	struct Hit {
		BulletVolley2D *volley;
		uint64_t volley_id;
		uint32_t life;
		int bullet;
		uint64_t owner_id;
		BulletClash2D::ClashResponse response;
		int durability;
		real_t bounce_strength;
		Vector2 normal;
		real_t push;
		Vector2 at;
		Vector2 from;
	};
	const uint32_t layer = clash->clash_layer;
	std::vector<Hit> hits;
	// ---- Gather (no user code).
	for (const VolleyIterationEntry &entry : snapshot_living_volleys()) {
		BulletVolley2D *volley = entry.volley;
		if (ObjectDB::get_instance(ObjectID(entry.id)) != volley || !volley->is_active || volley->is_queued_for_deletion()) {
			continue;
		}
		const BulletClash2D *rules = volley->clash_rules();
		if (rules == nullptr || !rules->reacts_to(layer)) {
			continue;
		}
		for (int bullet : volley->all_bullets_enabled_set.get_active_indexes()) {
			if (bullet < 0 || bullet >= volley->amount_bullets || bullet >= (int)volley->all_cached_instance_origin.size()) {
				continue;
			}
			const Vector2 pos = volley->all_cached_instance_origin[bullet];
			const real_t r = volley->clash_bullet_radius(bullet) * rules->radius_scale;
			if (!pos.is_finite() || !Math::is_finite(r)) {
				continue;
			}
			Vector2 normal(1, 0);
			real_t push = 0.0;
			Vector2 at;
			if (circle) {
				const Vector2 d = pos - center;
				const real_t dist = d.length();
				if (!Math::is_finite(dist) || dist > radius + r) {
					continue;
				}
				if (dist > (real_t)0.0001) {
					normal = d / dist;
				}
				push = radius + r - dist; // out to the edge, the bullet just touching it
				at = center + normal * radius;
			} else {
				const Vector2 lo = normalized.position;
				const Vector2 hi = normalized.position + normalized.size;
				const Vector2 nearest(Math::clamp(pos.x, lo.x, hi.x), Math::clamp(pos.y, lo.y, hi.y));
				const Vector2 d = pos - nearest;
				const real_t dist = d.length();
				if (!Math::is_finite(dist) || dist > r) {
					continue;
				}
				if (dist > (real_t)0.0001) {
					normal = d / dist; // outside: away from the closest edge point
					push = r - dist;
					at = nearest;
				} else {
					// Inside: out through the nearest edge.
					const real_t left = pos.x - lo.x, right = hi.x - pos.x, top = pos.y - lo.y, bottom = hi.y - pos.y;
					real_t depth = left;
					normal = Vector2(-1, 0);
					if (right < depth) {
						depth = right;
						normal = Vector2(1, 0);
					}
					if (top < depth) {
						depth = top;
						normal = Vector2(0, -1);
					}
					if (bottom < depth) {
						depth = bottom;
						normal = Vector2(0, 1);
					}
					push = depth + r;
					at = pos + normal * depth;
				}
			}
			hits.push_back(Hit{ volley, entry.id, (uint32_t)volley->get_life_id(), bullet, volley->owner_spawner_id, rules->response, rules->durability, rules->bounce_strength, normal, push, at, pos });
		}
	}
	// ---- Bounces (no user code).
	for (const Hit &h : hits) {
		if (h.response == BulletClash2D::CLASH_BOUNCE) {
			h.volley->clash_bounce(h.bullet, h.normal, h.bounce_strength, h.from + h.normal * (h.push + (real_t)0.5));
		}
	}
	// ---- Signals, then Destroy (user code: re-check everything by id).
	const LifeWatch watch = watch_life();
	std::vector<Ref<BulletStatus2D>> to_give;
	GuardedStatusDrop2D drop_guard{ this, life_token(), &to_give, nullptr };
	for (int64_t k = 0; k < clash->gives_statuses.size(); ++k) {
		const Ref<BulletStatus2D> s = clash->gives_statuses[k];
		if (s.is_valid()) {
			to_give.push_back(s);
		}
	}
	const StringName &clash_signal = CachedStringNames2D::get().bullet_clashed;
	auto live = [&](const Hit &h) -> bool {
		BulletVolley2D *v = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(h.volley_id)));
		return v == h.volley && v->is_active && !v->is_queued_for_deletion() && (uint32_t)v->get_life_id() == h.life && v->all_bullets_enabled_set.contains(h.bullet);
	};
	int reacted = 0;
	for (const Hit &h : hits) {
		if (!live(h)) {
			continue;
		}
		++reacted;
		if (debugger_hears_bullets) {
			h.volley->clash_mark(h.bullet, h.from, "clashed");
		}
		Object *emitter = this;
		if (h.owner_id != 0) {
			Object *owner = ObjectDB::get_instance(ObjectID(h.owner_id));
			emitter = owner != nullptr ? route_owned_signal2d(owner, this, clash_signal) : this;
		}
		if (emitter != nullptr && emitter->has_connections(clash_signal)) {
			note_user_code();
			emit_on2d(emitter, clash_signal, h.volley, h.bullet, clash, -1, h.at);
			if (watch.died()) {
				return reacted;
			}
			if (!live(h)) {
				continue;
			}
		}
		if (h.response == BulletClash2D::CLASH_DESTROY) {
			h.volley->clash_hit(h.bullet, h.durability);
			if (watch.died()) {
				return reacted;
			}
		}
		if (!to_give.empty() && live(h)) {
			for (const Ref<BulletStatus2D> &status : to_give) {
				if (!live(h)) {
					break;
				}
				h.volley->status_give_bullet(h.bullet, status, -1.0, 1.0, 0);
				if (watch.died()) {
					return reacted;
				}
			}
		}
	}
	return reacted;
}

Dictionary BulletFactory2D::debug_get_clash_stats() const {
	Dictionary d;
	d["armed_volleys"] = clash_stats.armed_volleys;
	d["bullets"] = clash_stats.bullets;
	d["pairs_tested"] = (int64_t)clash_stats.pairs_tested;
	d["contacts"] = clash_stats.contacts;
	d["full"] = clash_stats.full;
	d["bounces"] = clash_stats.bounces;
	d["destroyed"] = clash_stats.destroyed;
	d["reports"] = clash_stats.reports;
	d["pass_usec"] = (int64_t)clash_stats.pass_usec;
	return d;
}

} // namespace BlastBullets2D
