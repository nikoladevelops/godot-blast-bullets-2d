// BulletFactory2D clashes: the per-sweep clash pass. Every armed bullet
// (BulletVolley2D::clash_rules) is put into a uniform grid; bullets that
// touch (circle against circle) and armed laser beams that touch a bullet
// (circle against the beam's segments) are contacts. Each side reacts by its
// own BulletClash2D (what it reacts to: its clash_mask against the other's
// clash_layer): bounce off, count toward its durability (destroyed at it),
// or only report. A pair reacts once when it starts touching (Destroy,
// Report and the signal); a Bounce pair keeps pushing apart while it
// overlaps. Free while nothing is armed (one int check per sweep).

#include "factory/bullet_factory2d_internal.hpp"

#include "core/cached_string_names2d.hpp"
#include "core/emit_on2d.hpp"
#include "core/signal_route2d.hpp"
#include "laser/laser_volley2d.hpp"

#include <godot_cpp/classes/time.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {

// A grid cell's key: both coordinates packed (no hash collisions).
inline int64_t clash_cell_key(int64_t ix, int64_t iy) {
	// Shifted as unsigned: a negative cell index is legal (left of / above the origin).
	return (int64_t)(((uint64_t)ix << 32) ^ ((uint64_t)iy & 0xFFFFFFFFULL));
}

inline int64_t clash_cell_coord(real_t v, real_t inv_cell) {
	const double c = std::floor((double)v * (double)inv_cell);
	// Finite positions only reach here; clamp the int cast (UB outside int range).
	return (int64_t)Math::clamp(c, -2147483000.0, 2147483000.0);
}

// The closest point of segment a-b to p.
inline Vector2 clash_closest_on_segment(const Vector2 &p, const Vector2 &a, const Vector2 &b) {
	const Vector2 ab = b - a;
	const real_t len_sq = ab.x * ab.x + ab.y * ab.y;
	if (!(len_sq > (real_t)0.0)) {
		return a;
	}
	real_t t = ((p.x - a.x) * ab.x + (p.y - a.y) * ab.y) / len_sq;
	t = Math::clamp(t, (real_t)0.0, (real_t)1.0);
	return a + ab * t;
}

// A pair's identity across sweeps (both sides' lives included, so a reused
// volley or laser never inherits a contact).
inline uint64_t clash_mix(uint64_t h, uint64_t v) {
	h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
	return h;
}

} // namespace

// Kept out of the sweep loop on purpose (§15.3).
_NO_INLINE_ bool BulletFactory2D::run_clash_pass(const bool &alive) {
	clash_stats = ClashStats2D();
	clash_stats.armed_volleys = clash_armed_volleys;
	if (clash_armed_volleys <= 0) {
		if (!clash_previous_pairs.empty()) {
			clash_previous_pairs.clear(); // the last armed volley left: forget old contacts once
		}
		return true;
	}
	if (!(time_scale > 0.0)) {
		return true; // a frozen bullet world touches nothing new (contacts are kept)
	}
	const uint64_t started = Time::get_singleton()->get_ticks_usec();

	// ---- Gather (no user code).
	clash_entries.clear();
	real_t max_radius = 0.0;
	real_t min_radius = Math::INF;
	for (int index : volley_set.get_active_indexes()) {
		if (index < 0 || index >= (int)all_volleys.size()) {
			continue;
		}
		BulletVolley2D *volley = all_volleys[index];
		if (volley == nullptr || !volley->is_active || volley->is_queued_for_deletion()) {
			continue;
		}
		const BulletClash2D *rules = volley->clash_rules();
		if (rules == nullptr) {
			continue;
		}
		const uint64_t volley_id = volley->get_cached_instance_id();
		const uint32_t life = (uint32_t)volley->get_life_id();
		for (int bullet : volley->all_bullets_enabled_set.get_active_indexes()) {
			if (bullet < 0 || bullet >= volley->amount_bullets || bullet >= (int)volley->all_cached_instance_origin.size()) {
				continue;
			}
			const Vector2 pos = volley->all_cached_instance_origin[bullet];
			if (!pos.is_finite()) {
				continue;
			}
			const real_t r = volley->clash_bullet_radius(bullet) * rules->radius_scale;
			if (!Math::is_finite(r)) {
				continue;
			}
			ClashEntry2D e;
			e.volley = volley;
			e.volley_id = volley_id;
			e.owner_id = volley->owner_spawner_id;
			e.life = life;
			e.bullet = bullet;
			e.position = pos;
			e.radius = r;
			e.rules.clash_layer = rules->clash_layer;
			e.rules.clash_mask = rules->clash_mask;
			e.rules.response = (int)rules->response;
			e.rules.durability = rules->durability;
			e.rules.bounce_strength = rules->bounce_strength;
			e.rules.with_same_volley = rules->with_same_volley;
			e.rules.with_same_spawner = rules->with_same_spawner;
			clash_entries.push_back(e);
			max_radius = MAX(max_radius, r);
			min_radius = MIN(min_radius, r);
		}
	}
	clash_stats.bullets = (int)clash_entries.size();
	if (clash_entries.empty()) {
		clash_previous_pairs.clear();
		clash_stats.pass_usec = Time::get_singleton()->get_ticks_usec() - started;
		return true;
	}

	// ---- Grid: cells twice the largest radius, sorted by key (one sort, then
	// binary searches per neighbour cell).
	const real_t cell = MAX(max_radius * (real_t)2.0, (real_t)1.0);
	const real_t inv_cell = (real_t)1.0 / cell;
	clash_order.resize(clash_entries.size());
	for (size_t i = 0; i < clash_entries.size(); ++i) {
		ClashEntry2D &e = clash_entries[i];
		e.cx = clash_cell_coord(e.position.x, inv_cell);
		e.cy = clash_cell_coord(e.position.y, inv_cell);
		clash_order[i] = ClashCell2D{ clash_cell_key(e.cx, e.cy), (int)i };
	}
	std::sort(clash_order.begin(), clash_order.end(), [](const ClashCell2D &a, const ClashCell2D &b) {
		return a.key != b.key ? a.key < b.key : a.entry < b.entry;
	});
	// One lookup per cell: key -> [begin, end) of its run in clash_order.
	clash_cells.clear();
	for (size_t k = 0; k < clash_order.size();) {
		size_t e = k + 1;
		while (e < clash_order.size() && clash_order[e].key == clash_order[k].key) {
			++e;
		}
		clash_cells[clash_order[k].key] = std::pair<int, int>((int)k, (int)e);
		k = e;
	}
	auto cell_range = [&](int64_t key, size_t &r_begin, size_t &r_end) {
		const auto it = clash_cells.find(key);
		if (it == clash_cells.end()) {
			r_begin = r_end = 0;
			return;
		}
		r_begin = (size_t)it->second.first;
		r_end = (size_t)it->second.second;
	};

	// Does side `a` react to side `b`? Its mask against b's layer, and its
	// own-volley / own-spawner switches.
	auto reacts = [](const ClashEntry2D &a, uint32_t b_layer, uint64_t b_volley_id, uint64_t b_owner) -> bool {
		if (!a.rules.reacts_to(b_layer)) {
			return false;
		}
		if (a.volley_id == b_volley_id) {
			return a.rules.with_same_volley;
		}
		if (a.owner_id != 0 && a.owner_id == b_owner && !a.rules.with_same_spawner) {
			return false;
		}
		return true;
	};

	clash_contacts.clear();
	clash_current_pairs.clear();
	clash_bounce_best.assign(clash_entries.size(), ClashContact2D{ -1 });
	int contacts_found = 0;
	// Every contact of the pass, in order: fresh ones are kept for the
	// signals and Destroy; a Bounce bullet keeps its deepest (the first of
	// equal depths), what a pick over the full list chose.
	auto add_contact = [&](const ClashContact2D &c) {
		++contacts_found;
		if (clash_entries[c.self].rules.response == BulletClash2D::CLASH_BOUNCE) {
			ClashContact2D &best = clash_bounce_best[c.self];
			if (best.self < 0 || best.push < c.push) {
				best = c;
			}
		}
		if (c.fresh) {
			clash_contacts.push_back(c);
		}
	};
	// ---- Bullet against bullet: every occupied cell against itself and its
	// four forward neighbours (every pair once, no per-pair dedup needed).
	auto test_pair = [&](int i, int j) {
		const ClashEntry2D &a = clash_entries[i];
		const ClashEntry2D &b = clash_entries[j];
		++clash_stats.pairs_tested;
		const Vector2 d = a.position - b.position;
		const real_t reach = a.radius + b.radius;
		const real_t dist_sq = d.x * d.x + d.y * d.y;
		if (!(dist_sq < reach * reach)) {
			return;
		}
		const bool a_reacts = reacts(a, b.rules.clash_layer, b.volley_id, b.owner_id);
		const bool b_reacts = reacts(b, a.rules.clash_layer, a.volley_id, a.owner_id);
		if (!a_reacts && !b_reacts) {
			return;
		}
		const real_t dist = Math::sqrt(dist_sq);
		// Coincident centers: split them along a stable direction.
		const Vector2 n = dist > (real_t)0.0001 ? d / dist : Vector2(1, 0);
		// The pair's identity, the same whichever side came first.
		const bool a_first = a.volley_id < b.volley_id || (a.volley_id == b.volley_id && a.bullet < b.bullet);
		const ClashEntry2D &lo = a_first ? a : b;
		const ClashEntry2D &hi = a_first ? b : a;
		uint64_t pair = clash_mix(clash_mix(clash_mix(clash_mix(0, lo.volley_id), (uint64_t)lo.life), (uint64_t)lo.bullet), hi.volley_id);
		pair = clash_mix(clash_mix(pair, (uint64_t)hi.life), (uint64_t)hi.bullet);
		clash_current_pairs.insert(pair);
		const bool fresh = !clash_previous_pairs.contains(pair);
		const real_t overlap = reach - dist;
		if (a_reacts) {
			add_contact(ClashContact2D{ i, j, nullptr, 0, -1, n, overlap * (real_t)0.5, b.position + n * b.radius, fresh });
		}
		if (b_reacts) {
			add_contact(ClashContact2D{ j, i, nullptr, 0, -1, -n, overlap * (real_t)0.5, a.position - n * a.radius, fresh });
		}
	};
	// Inside a cell the entries of one volley are contiguous (gathered volley
	// by volley, sorted by entry): groups. Two groups are distance-tested
	// only when one side can react to the other (layers, masks, the same
	// volley / spawner switches are one per volley): a dense volley that
	// ignores itself costs nothing (20000 bullets at radius_scale 100 once
	// tested 2e8 pairs per tick for no possible contact).
	auto group_end = [&](size_t from, size_t end) -> size_t {
		const uint64_t vid = clash_entries[clash_order[from].entry].volley_id;
		size_t g = from + 1;
		while (g < end && clash_entries[clash_order[g].entry].volley_id == vid) {
			++g;
		}
		return g;
	};
	auto groups_react = [&](size_t ga, size_t gb) -> bool {
		const ClashEntry2D &a = clash_entries[clash_order[ga].entry];
		const ClashEntry2D &b = clash_entries[clash_order[gb].entry];
		return reacts(a, b.rules.clash_layer, b.volley_id, b.owner_id) || reacts(b, a.rules.clash_layer, a.volley_id, a.owner_id);
	};
	static const int64_t forward[4][2] = { { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
	for (size_t k = 0; k < clash_order.size();) {
		size_t end = k + 1;
		while (end < clash_order.size() && clash_order[end].key == clash_order[k].key) {
			++end;
		}
		const ClashEntry2D &first = clash_entries[clash_order[k].entry];
		// The cell against itself: every group with itself and the later groups.
		for (size_t ga = k; ga < end;) {
			const size_t ga_end = group_end(ga, end);
			for (size_t gb = ga; gb < end;) {
				const size_t gb_end = group_end(gb, end);
				if (groups_react(ga, gb)) {
					for (size_t x = ga; x < ga_end; ++x) {
						for (size_t y = (gb == ga ? x + 1 : gb); y < gb_end; ++y) {
							test_pair(clash_order[x].entry, clash_order[y].entry);
						}
					}
				}
				gb = gb_end;
			}
			ga = ga_end;
		}
		// Against the four forward neighbours (every pair once).
		for (const int64_t *f : forward) {
			size_t nb = 0;
			size_t ne = 0;
			cell_range(clash_cell_key(first.cx + f[0], first.cy + f[1]), nb, ne);
			if (nb == ne) {
				continue;
			}
			for (size_t ga = k; ga < end;) {
				const size_t ga_end = group_end(ga, end);
				for (size_t gb = nb; gb < ne;) {
					const size_t gb_end = group_end(gb, ne);
					if (groups_react(ga, gb)) {
						for (size_t x = ga; x < ga_end; ++x) {
							for (size_t y = gb; y < gb_end; ++y) {
								test_pair(clash_order[x].entry, clash_order[y].entry);
							}
						}
					}
					gb = gb_end;
				}
				ga = ga_end;
			}
		}
		k = end;
	}

	// ---- Laser beams against bullets (beams never react).
	for (LaserVolley2D *laser : all_lasers) {
		if (laser == nullptr || laser->is_queued_for_deletion()) {
			continue;
		}
		const BulletClash2D *laser_rules = laser->clash_rules();
		if (laser_rules == nullptr) {
			continue;
		}
		const uint64_t laser_id = laser->get_instance_id();
		const uint64_t laser_owner = laser->owner_spawner_id;
		const uint32_t laser_life = (uint32_t)laser->get_life_id();
		for (int beam = 0; beam < laser->get_beam_count(); ++beam) {
			real_t half = 0.0;
			const LaserVolley2D::Beam *shown = laser->clash_beam(beam, half);
			if (shown == nullptr) {
				continue;
			}
			const auto cut = [&](const Vector2 &p0, const Vector2 &p1) {
				if (!p0.is_finite() || !p1.is_finite()) {
					return;
				}
				const real_t grow = half + max_radius;
				const int64_t x0 = clash_cell_coord(MIN(p0.x, p1.x) - grow, inv_cell);
				const int64_t x1 = clash_cell_coord(MAX(p0.x, p1.x) + grow, inv_cell);
				const int64_t y0 = clash_cell_coord(MIN(p0.y, p1.y) - grow, inv_cell);
				const int64_t y1 = clash_cell_coord(MAX(p0.y, p1.y) + grow, inv_cell);
				const double cells = (double)(x1 - x0 + 1) * (double)(y1 - y0 + 1);
				auto test = [&](int j) {
					const ClashEntry2D &b = clash_entries[j];
					++clash_stats.pairs_tested;
					if (!reacts(b, laser_rules->clash_layer, laser_id, laser_owner)) {
						return;
					}
					const Vector2 c = clash_closest_on_segment(b.position, p0, p1);
					const Vector2 d = b.position - c;
					const real_t reach = half + b.radius;
					const real_t dist_sq = d.x * d.x + d.y * d.y;
					if (!(dist_sq < reach * reach)) {
						return;
					}
					const real_t dist = Math::sqrt(dist_sq);
					Vector2 n;
					if (dist > (real_t)0.0001) {
						n = d / dist;
					} else {
						const Vector2 along = p1 - p0;
						n = along.length_squared() > 0.0 ? Vector2(-along.y, along.x).normalized() : Vector2(1, 0);
					}
					uint64_t pair = clash_mix(clash_mix(clash_mix(clash_mix(0, b.volley_id), (uint64_t)b.life), (uint64_t)b.bullet), laser_id);
					pair = clash_mix(clash_mix(pair, (uint64_t)laser_life), (uint64_t)beam + 0x51ED270B27ULL);
					if (!clash_current_pairs.insert(pair)) {
						return; // already touching another segment of this beam
					}
					const bool fresh = !clash_previous_pairs.contains(pair);
					add_contact(ClashContact2D{ j, -1, laser, laser_id, beam, n, reach - dist, c, fresh });
				};
				if (cells > (double)clash_entries.size()) {
					for (int j = 0; j < (int)clash_entries.size(); ++j) {
						test(j); // a long beam over a sparse field: every bullet is cheaper than every cell
					}
				} else {
					for (int64_t cy = y0; cy <= y1; ++cy) {
						for (int64_t cx = x0; cx <= x1; ++cx) {
							size_t begin = 0;
							size_t end = 0;
							cell_range(clash_cell_key(cx, cy), begin, end);
							for (size_t k = begin; k < end; ++k) {
								test(clash_order[k].entry);
							}
						}
					}
				}
			};
			// Where it is and what it passed since the last sweep.
			const auto cut_line = [&](const std::vector<Vector2> &line) {
				for (size_t s = 1; s < line.size(); ++s) {
					cut(line[s - 1], line[s]);
				}
			};
			shown->each_line(cut_line, min_radius * (real_t)2.0);
		}
	}
	clash_previous_pairs.swap(clash_current_pairs);
	clash_stats.contacts = contacts_found;

	// ---- Bounces first (no user code): one per bullet per pass, the deepest
	// contact; a pair that keeps overlapping keeps being pushed apart.
	for (int i = 0; i < (int)clash_entries.size(); ++i) {
		const ClashContact2D &k = clash_bounce_best[i];
		if (k.self < 0) {
			continue;
		}
		const ClashEntry2D &e = clash_entries[i];
		// A beam is solid: the bullet takes the whole overlap (and a margin).
		const real_t push = k.laser != nullptr ? k.push + (real_t)1.0 : k.push + (real_t)0.5;
		if (e.volley->clash_bounce(e.bullet, k.normal, e.rules.bounce_strength, push)) {
			++clash_stats.bounces;
		}
	}

	// ---- Destroy, then the signals (user code: re-check everything by id).
	auto entry_live = [&](const ClashEntry2D &e) -> bool {
		BulletVolley2D *v = Object::cast_to<BulletVolley2D>(ObjectDB::get_instance(ObjectID(e.volley_id)));
		return v == e.volley && v->is_active && !v->is_queued_for_deletion() && (uint32_t)v->get_life_id() == e.life && v->all_bullets_enabled_set.contains(e.bullet);
	};
	const StringName &clash_signal = CachedStringNames2D::get().bullet_clashed;
	for (const ClashContact2D &k : clash_contacts) {
		if (!k.fresh) {
			continue;
		}
		const ClashEntry2D &e = clash_entries[k.self];
		if (!entry_live(e)) {
			continue; // destroyed by an earlier contact, or a handler took it
		}
		// Snapshot the signal's arguments before a destroy pools the volley.
		Object *other = nullptr;
		int other_index = -1;
		if (k.laser != nullptr) {
			other = ObjectDB::get_instance(ObjectID(k.laser_id)) == (Object *)k.laser ? (Object *)k.laser : nullptr;
			other_index = k.beam;
		} else {
			const ClashEntry2D &o = clash_entries[k.other];
			other = ObjectDB::get_instance(ObjectID(o.volley_id)) == (Object *)o.volley ? (Object *)o.volley : nullptr;
			other_index = o.bullet;
		}
		const BulletClash2D::ClashResponse response = (BulletClash2D::ClashResponse)e.rules.response;
		const int durability = e.rules.durability;
		const Vector2 at = k.point;
		// The signal first, while the bullet is alive in the handler (like hits).
		Object *emitter = this;
		if (e.owner_id != 0) {
			Object *owner = ObjectDB::get_instance(ObjectID(e.owner_id));
			emitter = owner != nullptr ? route_owned_signal2d(owner, this, clash_signal) : this;
		}
		if (emitter != nullptr && emitter->has_connections(clash_signal)) {
			note_user_code();
			emit_on2d(emitter, clash_signal, e.volley, e.bullet, other, other_index, at);
			if (!sweep_may_continue(alive)) {
				return false;
			}
			++clash_stats.reports;
			if (!entry_live(e)) {
				continue; // the handler cleared, pooled or freed it
			}
		}
		if (response == BulletClash2D::CLASH_DESTROY) {
			if (e.volley->clash_hit(e.bullet, durability)) {
				++clash_stats.destroyed;
			}
			if (!sweep_may_continue(alive)) {
				return false; // a disable callback freed this factory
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
	};
	const uint32_t layer = clash->clash_layer;
	std::vector<Hit> hits;
	// ---- Gather (no user code).
	for (const VolleyIterationEntry &entry : snapshot_volley_entries()) {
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
			hits.push_back(Hit{ volley, entry.id, (uint32_t)volley->get_life_id(), bullet, volley->owner_spawner_id, rules->response, rules->durability, rules->bounce_strength, normal, push, at });
		}
	}
	// ---- Bounces (no user code).
	for (const Hit &h : hits) {
		if (h.response == BulletClash2D::CLASH_BOUNCE) {
			h.volley->clash_bounce(h.bullet, h.normal, h.bounce_strength, h.push + (real_t)0.5);
		}
	}
	// ---- Signals, then Destroy (user code: re-check everything by id).
	const LifeWatch watch = watch_life();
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
	}
	return reacted;
}

Dictionary BulletFactory2D::debug_get_clash_stats() const {
	Dictionary d;
	d["armed_volleys"] = clash_stats.armed_volleys;
	d["bullets"] = clash_stats.bullets;
	d["pairs_tested"] = (int64_t)clash_stats.pairs_tested;
	d["contacts"] = clash_stats.contacts;
	d["bounces"] = clash_stats.bounces;
	d["destroyed"] = clash_stats.destroyed;
	d["reports"] = clash_stats.reports;
	d["pass_usec"] = (int64_t)clash_stats.pass_usec;
	return d;
}

} // namespace BlastBullets2D
