// Bullets that would leave a target before a physics step saw them on it.
//
// Godot tests bullets where they stand once per physics step. Two ways to step
// over a target follow, and one pass after the move closes both:
//   - a place no step has tested yet (a bullet just spawned, woken or put
//     there) that touches a target: a bullet that leaves it faster than its
//     own size stays for this tick (every volley);
//   - a target the path crosses (BulletVolleyData2D.continuous_collision): the
//     bullet is placed at the first point of its path that touches it.
// The next physics step then reports the overlap through the normal pipeline
// (hits, bounces, dedup, signals). No user code runs in the pass (physics queries only).
//
// "Already hit" is what Godot reported (TargetStops2D), never a guess from
// the poses: an enemy that walks onto a bullet between two steps touches it at
// its old place without a report. And a report that does not come (the target
// dashed on before the step, the step tested a body where it stood before its
// move, a layer changed while the two touched) changes nothing: the bullet did
// touch it, so the volley records the hit itself a tick later (settle_stops),
// once.
//
// Cost: groups of neighbouring bullets ask with one box first. What it meets is
// then tested per bullet without a query (RoundBox2D): only the place a bullet
// stops at, and what is too close to tell, asks Godot again.

#include "bullet_volley/bullet_volley2d.hpp"
#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/node_scan2d.hpp"

#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {
constexpr int CCD_GROUP = 8; // bullets asked one by one once their common box met something
constexpr int CCD_NEAR = 64; // target shapes a group may meet and still be tested without queries
constexpr int CCD_MAX_NARROW_STEPS = 64; // halvings of a path on the way to its first contact
constexpr int CCD_MAX_ROUNDS = 64; // pieces whose box touches where the shape itself does not
constexpr int CCD_REFINE_STEPS = 6;
constexpr real_t CCD_SAFE_STEP = 0.25; // of the hitbox's half size, per tick

// Half of what a shape with this pose covers along the unit vector `u`.
real_t half_extent_along(PhysicsServer2D::ShapeType type, const Transform2D &pose, const Vector2 &u, real_t circle_radius, const Vector2 &rect_size, real_t capsule_radius, real_t capsule_height) {
	const real_t x = Math::abs(u.x * pose.columns[0].x + u.y * pose.columns[0].y);
	const real_t y = Math::abs(u.x * pose.columns[1].x + u.y * pose.columns[1].y);
	switch (type) {
		case PhysicsServer2D::SHAPE_RECTANGLE:
			return (x * rect_size.x + y * rect_size.y) * (real_t)0.5;
		case PhysicsServer2D::SHAPE_CAPSULE:
			return y * MAX(capsule_height * (real_t)0.5 - capsule_radius, (real_t)0.0) + capsule_radius * Math::sqrt(x * x + y * y);
		default:
			return circle_radius * Math::sqrt(x * x + y * y);
	}
}
} // namespace

real_t BulletVolley2D::shape_inner_radius(const Transform2D &pose) const {
	const real_t sx = pose.columns[0].x * pose.columns[0].x + pose.columns[0].y * pose.columns[0].y;
	const real_t sy = pose.columns[1].x * pose.columns[1].x + pose.columns[1].y * pose.columns[1].y;
	real_t r = cached_circle_radius;
	if (cached_effective_shape_type == PhysicsServer2D::SHAPE_RECTANGLE) {
		r = MIN(cached_rect_size.x, cached_rect_size.y) * (real_t)0.5;
	} else if (cached_effective_shape_type == PhysicsServer2D::SHAPE_CAPSULE) {
		r = cached_capsule_radius;
	}
	r *= Math::sqrt(MIN(sx, sy));
	return Math::is_finite(r) && r > (real_t)0.0 ? r : (real_t)0.0;
}

void BulletVolley2D::note_new_place(int bullet_index) {
	target_stops.forget_bullet(bullet_index);
	target_stops.note_new(bullet_index, amount_bullets);
}

// A tick begins. What a bullet stopped at and no step has reported since is a
// hit all the same: queued here, handled by the drain that follows (a target's
// getters may run: the caller checks its liveness).
void BulletVolley2D::settle_stops() {
	std::vector<TargetStops2D::Contact> due;
	target_stops.end_waits(due);
	const uint64_t self_id = get_instance_id();
	for (const TargetStops2D::Contact &c : due) {
		if (!c.is_news || c.bullet >= amount_bullets || !all_bullets_enabled_set.contains(c.bullet)) {
			continue;
		}
		Object *target = ObjectDB::get_instance(ObjectID(c.touch.target));
		const CollisionObject2D *body = Object::cast_to<CollisionObject2D>(target);
		if (target == nullptr || hit_target_gone2d(target) || !is_reported_target(target, c.touch.rid) || (body != nullptr && (body->get_collision_layer() & shape_mask) == 0)) {
			continue;
		}
		target_stops.note_own(c);
		note_user_code();
		note_overlap(c.touch.is_area ? CollisionType::AREA : CollisionType::BODY, PhysicsServer2D::AREA_BODY_ADDED, (int64_t)c.touch.target, c.touch.shape, c.bullet);
		if (!survived_user_code(self_id)) {
			return;
		}
	}
}

bool BulletVolley2D::prepare_target_stops() {
	if (!(continuous_collision || target_stops.has_new() || !target_stops.own.empty())) {
		return false;
	}
	if (!area_space.is_valid() || shape_mask == 0 || bullet_factory == nullptr || physics_server == nullptr) {
		target_stops.forget_new();
		target_stops.forget_fresh_reports();
		return false;
	}
	target_stops.from.assign(all_cached_instance_origin.begin(), all_cached_instance_origin.end());
	return true;
}

// Adds what the query shape touches (never other bullets: their areas carry no
// instance). What Godot reports no hit with, and a target queued for deletion
// (or inside one: the drain drops its hits too), never stops a bullet.
// Returns how many shapes Godot found; asks again when `first` were. With
// first == most it lists nothing when there are that many.
int BulletVolley2D::ccd_collect(PhysicsDirectSpaceState2D *space, std::vector<TargetStops2D::Touch> &r_touches, int first, int most) {
	const Ref<PhysicsShapeQueryParameters2D> &query = bullet_factory->sweep_query.query();
	BulletCrowd2D &crowd = bullet_factory->bullet_crowd();
	TypedArray<Dictionary> hits = crowd.intersect_shape(*bullet_factory, space, query, first);
	if (hits.size() >= first && most > first) {
		hits = crowd.intersect_shape(*bullet_factory, space, query, most);
	}
	if (first == most && hits.size() >= most) {
		return (int)hits.size(); // not all of them: of no use
	}
	for (int64_t k = 0; k < hits.size(); ++k) {
		const Dictionary hit = hits[k];
		TargetStops2D::Touch touch;
		touch.target = (uint64_t)(int64_t)hit.get("collider_id", 0);
		touch.shape = (int)(int64_t)hit.get("shape", 0);
		if (std::any_of(r_touches.begin(), r_touches.end(), [&](const TargetStops2D::Touch &t) { return t.target == touch.target && t.shape == touch.shape; })) {
			continue;
		}
		touch.rid = hit.get("rid", RID());
		Object *target = touch.target != 0 ? ObjectDB::get_instance(ObjectID(touch.target)) : nullptr;
		if (target == nullptr || hit_target_gone2d(target) || !is_reported_target(target, touch.rid)) {
			continue;
		}
		touch.is_area = Object::cast_to<Area2D>(target) != nullptr;
		r_touches.push_back(touch);
	}
	return (int)hits.size();
}

// Does the bullet's own shape, its center at `at`, touch one of the targets in
// `among`? r_touches: every shape of them it touches there.
bool BulletVolley2D::ccd_touches(PhysicsDirectSpaceState2D *space, const Transform2D &shape, const Vector2 &at, const std::vector<uint64_t> &among, std::vector<TargetStops2D::Touch> &r_touches) {
	const Ref<PhysicsShapeQueryParameters2D> &query = bullet_factory->sweep_query.query();
	query->set_shape_rid(volley_shape);
	query->set_transform(Transform2D(shape.columns[0], shape.columns[1], at));
	r_touches.clear();
	ccd_collect(space, r_touches);
	r_touches.erase(std::remove_if(r_touches.begin(), r_touches.end(), [&](const TargetStops2D::Touch &t) { return std::find(among.begin(), among.end(), t.target) == among.end(); }), r_touches.end());
	return !r_touches.empty();
}

void BulletVolley2D::stop_at_targets() {
	PhysicsDirectSpaceState2D *space = physics_server->space_get_direct_state(area_space);
	if (space == nullptr || target_stops.from.size() < (size_t)amount_bullets || !volley_shape.is_valid()) {
		target_stops.forget_new();
		target_stops.forget_fresh_reports();
		return;
	}
	// Who might leave or cross something: farther than its own size in this tick.
	ccd_paths.clear();
	auto add = [&](int i, bool sweeps) {
		if (i < 0 || i >= amount_bullets || i >= (int)all_cached_shape_transforms.size() || !all_bullets_enabled_set.contains(i)) {
			return;
		}
		const Transform2D &shape = all_cached_shape_transforms[(size_t)i];
		CcdPath2D path;
		path.bullet = i;
		path.sweeps = sweeps;
		path.is_news = continuous_collision || target_stops.is_new_life();
		// The hitbox flies where the shape sits: the instance origin plus the
		// rotated collision_shape_offset the move just applied.
		path.offset = shape.columns[2] - all_cached_instance_origin[(size_t)i];
		path.from = target_stops.from[(size_t)i] + path.offset;
		path.to = shape.columns[2];
		const real_t len = (path.to - path.from).length();
		path.step = shape_inner_radius(shape);
		// How far it can go without skipping a target: leaving one, its own
		// size; passing one, a quarter of it (else the hitbox's edge clips
		// targets between two poses).
		const real_t safe = sweeps ? path.step * CCD_SAFE_STEP : path.step;
		if (!path.from.is_finite() || !path.to.is_finite() || !Math::is_finite(len) || !(path.step > (real_t)0.0) || len <= safe) {
			return;
		}
		path.reach = shape_corner_radius() * Math::sqrt(shape_stretch_squared(shape));
		ccd_paths.push_back(path);
	};
	const std::vector<int> &live = all_bullets_enabled_set.get_active_indexes();
	if (continuous_collision) {
		for (const int i : live) {
			add(i, true);
		}
	} else {
		for (const int i : target_stops.all_are_new() ? live : target_stops.listed_new()) {
			if (!is_bullet_held(i)) { // (it stands in its place, wherever that is)
				add(i, false);
			}
		}
	}
	target_stops.forget_new();
	if (!ccd_paths.empty() || !target_stops.own.empty()) {
		const Ref<PhysicsShapeQueryParameters2D> &query = bullet_factory->sweep_query.query();
		query->set_collision_mask(shape_mask);
		query->set_collide_with_areas(true);
		query->set_collide_with_bodies(true);
		TypedArray<RID> exclude;
		exclude.push_back(area);
		query->set_exclude(exclude);
		if (!ccd_paths.empty()) {
			stop_group(space, 0, ccd_paths.size());
		}
		end_own_reports(space);
	}
	target_stops.forget_fresh_reports();
}

void BulletVolley2D::note_near(const std::vector<TargetStops2D::Touch> &touches) {
	ccd_near.clear();
	TargetShapes2D &shapes = bullet_factory->target_shapes();
	for (const TargetStops2D::Touch &t : touches) {
		ccd_near.push_back({ t, shapes.find(physics_server, t.rid, t.is_area, t.shape), false });
	}
}

Touching2D BulletVolley2D::near_touches(const RoundBox2D &box, const std::vector<uint64_t> &among) const {
	Touching2D answer = Touching2D::NO;
	Touching2D one = Touching2D::NO;
	for (const CcdNear2D &n : ccd_near) {
		if (std::find(among.begin(), among.end(), n.touch.target) == among.end()) {
			continue;
		}
		one = box.touches(n.box);
		if (one == Touching2D::YES) {
			return one;
		}
		answer = one == Touching2D::NO ? answer : one;
	}
	return answer;
}

BulletVolley2D::CcdNear2D *BulletVolley2D::only_near_touch(const RoundBox2D &box, const std::vector<uint64_t> &among) {
	CcdNear2D *only = nullptr;
	for (CcdNear2D &n : ccd_near) {
		if (std::find(among.begin(), among.end(), n.touch.target) == among.end()) {
			continue;
		}
		const Touching2D one = box.touches(n.box);
		if (one == Touching2D::MAYBE || (one == Touching2D::YES && only != nullptr)) {
			return nullptr;
		}
		only = one == Touching2D::YES ? &n : only;
	}
	return only;
}

RoundBox2D BulletVolley2D::ccd_box(const Transform2D &shape, const Vector2 &at) const {
	Vector2 size = Vector2(cached_circle_radius, 0.0);
	if (cached_effective_shape_type == PhysicsServer2D::SHAPE_RECTANGLE) {
		size = cached_rect_size * (real_t)0.5;
	} else if (cached_effective_shape_type == PhysicsServer2D::SHAPE_CAPSULE) {
		size = Vector2(cached_capsule_radius, cached_capsule_height);
	}
	return RoundBox2D::from_shape(cached_effective_shape_type, size, Transform2D(shape.columns[0], shape.columns[1], at));
}

// The bullets [begin, end) of ccd_paths: nothing where any of them goes, or a
// few shapes each bullet is tested against, or smaller groups.
void BulletVolley2D::stop_group(PhysicsDirectSpaceState2D *space, size_t begin, size_t end) {
	Vector2 lo = Vector2(Math::INF, Math::INF);
	Vector2 hi = -lo;
	for (size_t k = begin; k < end; ++k) {
		const CcdPath2D &p = ccd_paths[k];
		const Vector2 &to = p.sweeps ? p.to : p.from;
		// The corners of the box a bullet sweeps, and 1 px more: a touch at the
		// edge is never lost.
		const real_t pad = p.reach * (real_t)1.4143 + (real_t)1.0;
		lo = Vector2(MIN(lo.x, MIN(p.from.x, to.x) - pad), MIN(lo.y, MIN(p.from.y, to.y) - pad));
		hi = Vector2(MAX(hi.x, MAX(p.from.x, to.x) + pad), MAX(hi.y, MAX(p.from.y, to.y) + pad));
	}
	const Vector2 size = hi - lo;
	bool knows_near = false;
	if (lo.is_finite() && size.is_finite()) {
		// In tiles where bullets crowd: a query sees only so many shapes.
		knows_near = true;
		ccd_touched.clear();
		bullet_factory->bullet_crowd().for_tiles(Rect2(lo, size), [&](const Rect2 &tile) {
			if (!knows_near || !bullet_factory->bullet_crowd().fits(tile)) {
				knows_near = false;
				return;
			}
			const Vector2 half = tile.size * (real_t)0.5;
			bullet_factory->sweep_query.set_box(half, Transform2D(0.0, tile.position + half));
			knows_near = ccd_collect(space, ccd_touched, CCD_NEAR + 1, CCD_NEAR + 1) <= CCD_NEAR;
		});
		if (knows_near && ccd_touched.empty()) {
			return;
		}
	}
	if (knows_near) {
		note_near(ccd_touched);
	}
	if (knows_near || end - begin <= (size_t)CCD_GROUP) {
		for (size_t k = begin; k < end; ++k) {
			stop_bullet(space, ccd_paths[k], knows_near);
		}
		return;
	}
	const size_t quarter = (end - begin + 3) / 4;
	for (size_t k = begin; k < end; k += quarter) {
		stop_group(space, k, MIN(k + quarter, end));
	}
}

void BulletVolley2D::stop_bullet(PhysicsDirectSpaceState2D *space, const CcdPath2D &path, bool knows_near) {
	const int i = path.bullet;
	const Transform2D shape = all_cached_shape_transforms[(size_t)i];
	const Vector2 motion = path.to - path.from;
	const real_t len = motion.length();
	const Vector2 along = motion / len;
	// The box around the shape as it flies: exactly as wide as the shape, and
	// its length ahead of and behind the piece of path it stands for.
	auto extent = [&](const Vector2 &u) {
		return half_extent_along(cached_effective_shape_type, shape, u, cached_circle_radius, cached_rect_size, cached_capsule_radius, cached_capsule_height);
	};
	const real_t ahead = extent(along);
	const real_t wide = MAX(extent(Vector2(-along.y, along.x)), (real_t)0.01);
	const auto piece_box = [&](real_t t0, real_t t1) {
		return RoundBox2D::from_box(path.from + motion * ((t0 + t1) * (real_t)0.5), along, (t1 - t0) * len * (real_t)0.5 + ahead, wide);
	};
	const real_t way = path.sweeps ? (real_t)1.0 : (real_t)0.0;
	const real_t angle = along.angle();
	std::vector<TargetStops2D::Touch> &touches = ccd_touched;
	auto sweep = [&](real_t t0, real_t t1) {
		touches.clear();
		const Vector2 a = path.from + motion * t0 - along * ahead;
		const Vector2 b = path.from + motion * t1 + along * ahead;
		bullet_factory->bullet_crowd().for_pieces(a, b, wide, [&](const Vector2 &from, const Vector2 &to) {
			bullet_factory->sweep_query.set_box(Vector2((to - from).length() * (real_t)0.5, wide), Transform2D(angle, (from + to) * (real_t)0.5));
			ccd_collect(space, touches);
		});
	};
	// What it could hit on its way: everything not reported as touching it.
	std::vector<uint64_t> &crossed = ccd_crossed;
	crossed.clear();
	bool is_sure = knows_near;
	if (knows_near) {
		const RoundBox2D box = piece_box(0.0, way);
		touches.clear();
		for (const CcdNear2D &n : ccd_near) {
			const Touching2D one = box.touches(n.box);
			is_sure = is_sure && one != Touching2D::MAYBE;
			if (one == Touching2D::YES) {
				touches.push_back(n.touch);
			}
		}
	}
	if (!is_sure) {
		sweep(0.0, way);
	}
	for (const TargetStops2D::Touch &t : touches) {
		if (std::find(crossed.begin(), crossed.end(), t.target) == crossed.end() && !target_stops.is_reported(i, t.target) && !bullet_factory->collision_cull.has_reported(*this, i, t.target)) {
			crossed.push_back(t.target);
		}
	}
	if (crossed.empty()) {
		return;
	}
	auto stop_here = [&](const std::vector<TargetStops2D::Touch> &at_stop) {
		target_stops.stop(i, amount_bullets, at_stop, path.is_news);
	};
	const auto surely_clear = [&](const Vector2 &at) { return knows_near && near_touches(ccd_box(shape, at), crossed) == Touching2D::NO; };
	// Where it already stands.
	if (!surely_clear(path.from) && ccd_touches(space, shape, path.from, crossed, touches)) {
		stop_here(touches);
		place_at_stop(i, target_stops.from[(size_t)i]);
		return;
	}
	if (!path.sweeps) {
		return;
	}
	// A step within its own size that ends on all of them needs no stop: the
	// physics step sees them there.
	if (len <= path.step && !surely_clear(path.to) && ccd_touches(space, shape, path.to, crossed, touches)) {
		const auto touched = [&](uint64_t id) { return std::any_of(touches.begin(), touches.end(), [&](const TargetStops2D::Touch &t) { return t.target == id; }); };
		if (std::all_of(crossed.begin(), crossed.end(), touched)) {
			stop_here(touches);
			return;
		}
	}
	// The first point of the path whose shape touches one of them: halve the
	// path to the first piece whose box does (half a shape long), try the
	// shape there, go on behind it when only the box's corner touched.
	auto met = [&](real_t t0, real_t t1) {
		const Touching2D told = knows_near ? near_touches(piece_box(t0, t1), crossed) : Touching2D::MAYBE;
		if (told != Touching2D::MAYBE) {
			return told == Touching2D::YES;
		}
		sweep(t0, t1);
		return std::any_of(touches.begin(), touches.end(), [&](const TargetStops2D::Touch &t) { return std::find(crossed.begin(), crossed.end(), t.target) != crossed.end(); });
	};
	std::vector<TargetStops2D::Touch> &at_stop = ccd_at_stop;
	// Told without a query, what it touches there is not listed yet.
	bool is_listed = false;
	auto touches_at = [&](real_t t, std::vector<TargetStops2D::Touch> &r_list, bool &r_listed) {
		const Touching2D told = knows_near ? near_touches(ccd_box(shape, path.from + motion * t), crossed) : Touching2D::MAYBE;
		r_listed = told == Touching2D::MAYBE;
		return r_listed ? ccd_touches(space, shape, path.from + motion * t, crossed, r_list) : told == Touching2D::YES;
	};
	real_t clear = 0.0;
	real_t touching = -1.0;
	for (int round = 0; round < CCD_MAX_ROUNDS && touching < (real_t)0.0 && clear < (real_t)1.0; ++round) {
		real_t lo = clear;
		real_t hi = 1.0;
		if (round > 0 && !met(lo, hi)) {
			return; // nothing else ahead
		}
		for (int k = 0; k < CCD_MAX_NARROW_STEPS && (hi - lo) * len > path.step; ++k) {
			const real_t mid = (lo + hi) * (real_t)0.5;
			if (mid <= lo || mid >= hi) {
				break; // as close as float32 gets
			}
			(met(lo, mid) ? hi : lo) = mid;
		}
		clear = lo;
		const int samples = (int)Math::clamp(Math::ceil((double)((hi - lo) * len / (path.step * CCD_SAFE_STEP))), 1.0, 1.0 / (double)CCD_SAFE_STEP + 1.0);
		for (int s = 1; s <= samples; ++s) {
			const real_t t = lo + (hi - lo) * ((real_t)s / (real_t)samples);
			if (touches_at(t, at_stop, is_listed)) {
				touching = t;
				break;
			}
			clear = t;
		}
	}
	if (touching < (real_t)0.0) {
		return; // it only passes by
	}
	for (int k = 0; k < CCD_REFINE_STEPS; ++k) {
		const real_t mid = (clear + touching) * (real_t)0.5;
		bool listed = false;
		if (touches_at(mid, touches, listed)) {
			touching = mid;
			is_listed = listed;
			at_stop.swap(touches);
		} else {
			clear = mid;
		}
	}
	if (!is_listed) {
		CcdNear2D *only = only_near_touch(ccd_box(shape, path.from + motion * touching), crossed);
		if (only != nullptr && only->is_confirmed) {
			at_stop.assign(1, only->touch);
		} else if (ccd_touches(space, shape, path.from + motion * touching, crossed, at_stop)) {
			if (only != nullptr) {
				only->is_confirmed = at_stop.size() == 1 && at_stop[0].target == only->touch.target && at_stop[0].shape == only->touch.shape;
			}
		} else {
			// Godot does not see it there (a shape changed in this very tick, a
			// physics server of another kind): only its own answers count then.
			stop_bullet(space, path, false);
			return;
		}
	}
	stop_here(at_stop);
	if (touching < (real_t)1.0) {
		place_at_stop(i, path.from + motion * touching - path.offset);
	}
}

// Hits the volley reported itself are over once the two have parted for two
// ticks (a body is tested one step late): a new touch is a new hit then.
void BulletVolley2D::end_own_reports(PhysicsDirectSpaceState2D *space) {
	std::vector<TargetStops2D::OwnReport> &own = target_stops.own;
	own.erase(std::remove_if(own.begin(), own.end(), [&](TargetStops2D::OwnReport &o) {
		if (o.bullet >= amount_bullets || !all_bullets_enabled_set.contains(o.bullet)) {
			return true;
		}
		ccd_crossed.assign(1, o.target);
		const Transform2D &shape = all_cached_shape_transforms[(size_t)o.bullet];
		o.apart = ccd_touches(space, shape, shape.columns[2], ccd_crossed, ccd_touched) ? 0 : o.apart + 1;
		return o.apart >= 2;
	}),
			own.end());
}

void BulletVolley2D::place_at_stop(int bullet_index, const Vector2 &stop) {
	Transform2D &pose = all_cached_instance_transforms[(size_t)bullet_index];
	Vector2 &origin = all_cached_instance_origin[(size_t)bullet_index];
	const Vector2 shift = stop - origin;
	origin = stop;
	pose.set_origin(stop);
	sync_shape_transform_from_instance(bullet_index, pose);
	// (The volley's upload comes after this pass; the interpolation history is
	// kept: the bullet glides in.)
	write_trail_instances(bullet_index);
	carry_attachment_with_transform(bullet_index, pose, shift);
}

} // namespace BlastBullets2D
