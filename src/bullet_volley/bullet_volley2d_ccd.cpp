// Continuous collision (BulletVolleyData2D.continuous_collision): a bullet
// that moved farther than its own radius in one tick may have stepped over a
// thin target between two physics steps. The pass sweeps a box along its path;
// a target the box touches that the bullet did not already touch at its old
// pose was crossed, and the bullet is placed at the first point of its path
// that touches one. The next physics step then reports the overlap through the
// normal pipeline (hits, bounces, dedup, signals): nothing is synthesized.
// No user code runs here (physics queries only). Off by default: it costs one
// shape query per fast bullet per tick (more in a crowd: BulletCrowd2D).

#include "bullet_volley/bullet_volley2d.hpp"
#include "bullet_volley/bullet_volley2d_internal.hpp"
#include "core/node_scan2d.hpp"

#include <godot_cpp/classes/physics_server2d.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {
constexpr int CCD_FIRST_RESULTS = 32; // a query full of them is asked again for all
constexpr int CCD_MAX_SAMPLES = 64;
constexpr int CCD_REFINE_STEPS = 6;
constexpr int CCD_MAX_NARROW_STEPS = 32; // halvings of a very long path before sampling it
} // namespace

// Adds the targets (instance ids, never 0: other bullet volleys' areas carry
// no instance) the query shape touches. A target queued for deletion (or
// inside one) is gone (the drain drops its hits too), so it never stops a
// bullet.
static void ccd_collect2d(BulletFactory2D &factory, PhysicsDirectSpaceState2D *space, const Ref<PhysicsShapeQueryParameters2D> &query, std::vector<uint64_t> &r_ids) {
	BulletCrowd2D &crowd = factory.bullet_crowd();
	TypedArray<Dictionary> hits = crowd.intersect_shape(factory, space, query, CCD_FIRST_RESULTS);
	if (hits.size() >= CCD_FIRST_RESULTS) {
		hits = crowd.intersect_shape(factory, space, query, BulletCrowd2D::QUERY_LIMIT);
	}
	for (int64_t k = 0; k < hits.size(); ++k) {
		const Dictionary hit = hits[k];
		const uint64_t id = (uint64_t)(int64_t)hit.get("collider_id", 0);
		if (id == 0 || hit_target_gone2d(ObjectDB::get_instance(ObjectID(id)))) {
			continue;
		}
		if (std::find(r_ids.begin(), r_ids.end(), id) == r_ids.end()) {
			r_ids.push_back(id);
		}
	}
}

bool BulletVolley2D::ccd_overlaps(PhysicsDirectSpaceState2D *space, const Vector2 &at, real_t radius, const std::vector<uint64_t> &among, std::vector<uint64_t> *r_found) {
	ccd_circle->set_radius(radius);
	ccd_query->set_shape(ccd_circle);
	ccd_query->set_transform(Transform2D(0.0, at));
	std::vector<uint64_t> ids;
	ccd_collect2d(*bullet_factory, space, ccd_query, ids);
	if (r_found != nullptr) {
		*r_found = ids;
	}
	if (among.empty()) {
		return !ids.empty();
	}
	for (uint64_t id : ids) {
		if (std::find(among.begin(), among.end(), id) != among.end()) {
			return true;
		}
	}
	return false;
}

void BulletVolley2D::continuous_collision_pass() {
	if (physics_server == nullptr || bullet_factory == nullptr || !area_space.is_valid() || ccd_prev_origin.size() < (size_t)amount_bullets) {
		return;
	}
	PhysicsDirectSpaceState2D *space = physics_server->space_get_direct_state(area_space);
	if (space == nullptr) {
		return;
	}
	if (ccd_query.is_null()) {
		ccd_query.instantiate();
		ccd_circle.instantiate();
		ccd_box.instantiate();
	}
	ccd_query->set_collision_mask((uint32_t)get_collision_mask());
	ccd_query->set_collide_with_areas(true);
	ccd_query->set_collide_with_bodies(monitorable); // a volley only reports bodies while monitorable
	TypedArray<RID> exclude;
	exclude.push_back(area);
	ccd_query->set_exclude(exclude);
	std::vector<uint64_t> crossed;
	std::vector<uint64_t> at_start;
	// Everything a box `r` wide on each side of a -> b touches (in a crowd of
	// bullets asked in pieces, so none is cut off).
	auto sweep_box = [&](const Vector2 &a, const Vector2 &b, real_t angle, real_t r, std::vector<uint64_t> &r_ids) {
		r_ids.clear();
		bullet_factory->bullet_crowd().for_pieces(a, b, r, [&](const Vector2 &from, const Vector2 &to) {
			ccd_box->set_size(Vector2((to - from).length(), r * (real_t)2.0));
			ccd_query->set_shape(ccd_box);
			ccd_query->set_transform(Transform2D(angle, (from + to) * (real_t)0.5));
			ccd_collect2d(*bullet_factory, space, ccd_query, r_ids);
		});
	};
	for (int i : all_bullets_enabled_set.get_active_indexes()) {
		if (i < 0 || i >= amount_bullets || i >= (int)all_cached_instance_origin.size()) {
			continue;
		}
		// The hitbox flies where the shape sits: the instance origin plus the
		// rotated collision_shape_offset the move just applied (a shifted
		// hitbox crosses targets its sprite center never touches).
		const Vector2 hitbox_offset = i < (int)all_cached_shape_transforms.size() ? all_cached_shape_transforms[i].get_origin() - all_cached_instance_origin[i] : Vector2();
		const Vector2 from = ccd_prev_origin[i] + hitbox_offset;
		const Vector2 to = all_cached_instance_origin[i] + hitbox_offset;
		const Vector2 motion = to - from;
		const real_t r = clash_bullet_radius(i);
		const real_t len = motion.length();
		if (!from.is_finite() || !to.is_finite() || !Math::is_finite(len) || !(r > (real_t)0.0) || len <= r) {
			continue; // a slow step cannot skip anything its own size would not touch
		}
		// The swept box (the path, as wide as the bullet).
		sweep_box(from, to, motion.angle(), r, crossed);
		if (crossed.empty()) {
			continue;
		}
		// Targets already touched at the old pose were reported already.
		ccd_overlaps(space, from, r, std::vector<uint64_t>(), &at_start);
		crossed.erase(std::remove_if(crossed.begin(), crossed.end(), [&](uint64_t id) { return std::find(at_start.begin(), at_start.end(), id) != at_start.end(); }), crossed.end());
		if (crossed.empty()) {
			continue;
		}
		// A path longer than CCD_MAX_SAMPLES radii is first narrowed by
		// bisection with prefix boxes (a clear prefix touches none of them),
		// so the samples below stay a radius apart however fast it flies.
		real_t span_lo = 0.0;
		real_t span_hi = 1.0;
		for (int k = 0; k < CCD_MAX_NARROW_STEPS && (span_hi - span_lo) * len > r * (real_t)CCD_MAX_SAMPLES; ++k) {
			const real_t mid = (span_lo + span_hi) * (real_t)0.5;
			const Vector2 a = from + motion * span_lo;
			const Vector2 b = from + motion * mid;
			sweep_box(a, b, motion.angle(), r, at_start); // scratch: at_start is not read again
			const bool hit = std::any_of(at_start.begin(), at_start.end(), [&](uint64_t id) { return std::find(crossed.begin(), crossed.end(), id) != crossed.end(); });
			if (hit) {
				span_hi = mid;
			} else {
				span_lo = mid;
			}
		}
		// The first point of the span that touches one: samples a radius
		// apart (a target the box touches lies within reach of one), then
		// refined between the last clear sample and the first touching one.
		const int samples = (int)Math::clamp(Math::ceil((double)((span_hi - span_lo) * len / r)), 1.0, (double)CCD_MAX_SAMPLES);
		real_t clear = span_lo;
		real_t touching = -1.0;
		for (int s = 1; s <= samples; ++s) {
			const real_t t = span_lo + (span_hi - span_lo) * ((real_t)s / (real_t)samples);
			if (ccd_overlaps(space, from + motion * t, r, crossed, nullptr)) {
				touching = t;
				break;
			}
			clear = t;
		}
		if (touching < 0.0) {
			continue; // grazed the box's corner only
		}
		for (int k = 0; k < CCD_REFINE_STEPS; ++k) {
			const real_t mid = (clear + touching) * (real_t)0.5;
			if (ccd_overlaps(space, from + motion * mid, r, crossed, nullptr)) {
				touching = mid;
			} else {
				clear = mid;
			}
		}
		if (touching >= (real_t)1.0) {
			continue; // it touches at its new pose: the physics step reports it anyway
		}
		const Vector2 stop = from + motion * touching - hitbox_offset;
		const Vector2 shift = stop - all_cached_instance_origin[i];
		all_cached_instance_origin[i] = stop;
		all_cached_instance_transforms[i].set_origin(stop);
		sync_shape_transform_from_instance(i, all_cached_instance_transforms[i]);
		// Drawn there too; the interpolation history is kept (it glides in).
		multi->set_instance_transform_2d(i, to_local_for_multimesh(all_cached_instance_transforms[i]));
		write_trail_instances(i);
		carry_attachment_with_transform(i, all_cached_instance_transforms[i], shift);
	}
}

} // namespace BlastBullets2D
