// What a laser passes between two ticks. A tick shows a laser at its new
// place; a bolt that flew farther than it is long, or a beam whose end moved
// farther than it is wide, went over places neither tick shows. A flying head
// keeps its flight (Beam::way), a beam gets the lines in between
// (Beam::passes), a beam width apart. Hits, graze, clashes, zones and the
// debugger overlay read them; the drawn body never does.

#include "laser/laser_geometry2d.hpp"
#include "laser/laser_volley2d.hpp"

#include "core/live_object2d.hpp"
#include "core/node_scan2d.hpp"
#include "core/transform_math2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/area2d.hpp>
#include <godot_cpp/classes/collision_object2d.hpp>
#include <godot_cpp/classes/physics_server2d.hpp>

#include <algorithm>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

namespace {

// A muzzle that moved farther in one tick was placed there (a respawn, a
// blink), a beam that turned more was too: 12000 px/s and a quarter turn per
// tick at 60 ticks per second.
constexpr real_t MAX_CARRY = 200.0;
constexpr real_t MAX_TURN = Math::PI * 0.5;
// Lines per beam and tick. Past it (a beam 8 px wide whose end moves 4096 px
// in a tick) they lie farther apart than the beam is wide.
constexpr int MAX_PASSES = 512;

} // namespace

void LaserVolley2D::fold_sweep(real_t &sweep, real_t &dir, real_t half) {
	for (int k = 0; k < 4 && Math::abs(sweep) > half; ++k) {
		const real_t edge = sweep > 0 ? half : -half;
		sweep = edge - (sweep - edge);
		dir = -dir;
	}
	sweep = Math::clamp(sweep, -half, half);
}

void LaserVolley2D::lay_out_passes(Beam &b, const BeamPose2D &was, double delta) {
	const LaserData2D *d = data.ptr();
	const Vector2 carry = b.muzzle - was.muzzle;
	const real_t carried = segment_length2d(was.muzzle, b.muzzle);
	const real_t turn = wrap_angle_pi2d(b.aim - was.aim);
	if (!(carried <= MAX_CARRY) || !(Math::abs(turn) <= MAX_TURN)) {
		return;
	}
	const bool swings = d->sweep_arc_degrees > 0.0;
	const real_t half_arc = (real_t)Math::deg_to_rad(d->sweep_arc_degrees * 0.5);
	// Once around (or once to and fro) passes everything there is.
	const real_t round = swings ? half_arc * (real_t)4.0 : (real_t)Math::TAU;
	const real_t swing = Math::clamp((real_t)Math::deg_to_rad(d->sweep_speed_degrees * delta) * was.sweep_dir, -round, round);
	const real_t width = laser_query_half_width2d(get_current_width()) * (real_t)2.0;
	const real_t travel = carried + (Math::abs(turn) + Math::abs(swing)) * Math::max(was.reach, b.reach);
	if (!(travel > width) || !Math::is_finite(travel)) {
		return;
	}
	const int steps = (int)Math::clamp((double)Math::ceil(travel / width), 2.0, (double)MAX_PASSES);
	b.pass_gap = travel / (real_t)steps;
	b.pass_width = width;
	const real_t from = swings ? was.sweep : b.sweep - swing;
	for (int i = 1; i < steps; ++i) {
		const real_t t = (real_t)i / (real_t)steps;
		real_t sweep = from + swing * t;
		if (swings) {
			real_t dir = was.sweep_dir;
			fold_sweep(sweep, dir, half_arc);
		}
		trace_walls(pass_scratch, was.muzzle + carry * t, was.aim + turn * t + sweep, Math::lerp(was.reach, b.reach, t));
		if ((int)b.passes.size() == b.pass_count) {
			b.passes.emplace_back();
		}
		b.passes[(size_t)b.pass_count++].swap(pass_scratch.points);
	}
}

void LaserVolley2D::keep_way(Beam &b, real_t length, const Rect2 *bounds) const {
	real_t flown = 0.0;
	for (size_t k = 1; k < b.way.size(); ++k) {
		flown += segment_length2d(b.way[k - 1], b.way[k]);
	}
	if (b.leaving) {
		// Its last tick: what it flew over inside the bounds still counts, as
		// far past them as its body would have reached.
		const Rect2 inside = bounds->grow(length);
		size_t kept = 0;
		for (size_t k = 1; k < b.way.size(); ++k) {
			Vector2 a = b.way[k - 1];
			Vector2 c = b.way[k];
			if (clip_segment_to_rect2d(a, c, inside)) {
				if (kept == 0) {
					b.way[kept++] = a;
				}
				b.way[kept++] = c;
			}
		}
		b.way.resize(kept);
	} else if (!(flown > length)) {
		b.way.clear(); // the body covers it
	}
}

bool LaserVolley2D::is_target(const LaserData2D &d, uint64_t id) const {
	// A bullet volley's area carries no instance (collider null): bullets
	// are never laser targets (pinned in test_laser_pierce).
	Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(id)));
	if (node == nullptr || hit_target_gone2d(node)) {
		return false;
	}
	const Area2D *area = Object::cast_to<Area2D>(node);
	if (area != nullptr) {
		// Godot's shape queries find an area whether it is monitorable or not.
		// A hurtbox a game switched off (a dead enemy, one that is not there
		// yet) is no more there for a beam than for a bullet.
		return area->is_monitorable();
	}
	if (tuning.wall_mask(d) != 0) {
		const CollisionObject2D *co = Object::cast_to<CollisionObject2D>(node);
		if (co != nullptr && (co->get_collision_layer() & tuning.wall_mask(d)) != 0) {
			return false; // a wall (a body on wall_mask) stops the beam, it is never a target
		}
	}
	return true;
}

void LaserVolley2D::find_targets_on(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const std::vector<Vector2> &line, real_t half_width, std::vector<LaserTarget2D> &r_found) {
	PhysicsServer2D *ps = PhysicsServer2D::get_singleton();
	std::vector<uint64_t> segment_ids;
	std::vector<std::pair<Vector2, Vector2>> pieces;
	BulletCrowd2D &crowd = factory->bullet_crowd();
	const bool nearest_only = d.type == LaserData2D::LASER_BEAM && targets_per_line(d) > 0;
	real_t offset = 0.0;
	// A polyline (reflections, a bolt or curvy body) tests its segments in
	// groups of 8 with one box first (the group's point bounds + the half
	// width: it holds every segment's box) and queries the segments of a group
	// only when that box touches something. Exact, and 8x fewer queries
	// wherever the beam crosses empty space.
	constexpr size_t group_segments = 8;
	const size_t point_count = line.size();
	const bool grouped = point_count > 3;
	size_t group_end = 0; // the segments before it passed their group box
	for (size_t k = 1; k < point_count; ++k) {
		if (grouped && k >= group_end) {
			const size_t last = Math::min(k + group_segments - 1, point_count - 1);
			Vector2 lo = line[k - 1];
			Vector2 hi = lo;
			for (size_t q = k; q <= last; ++q) {
				const Vector2 &p = line[q];
				lo = Vector2(Math::min(lo.x, p.x), Math::min(lo.y, p.y));
				hi = Vector2(Math::max(hi.x, p.x), Math::max(hi.y, p.y));
			}
			group_end = last + 1;
			if (Math::is_finite(lo.x) && Math::is_finite(lo.y) && Math::is_finite(hi.x) && Math::is_finite(hi.y)) {
				const real_t pad = half_width + (real_t)1.0; // 1 px more: a touch at the edge is never lost
				ps->shape_set_data(query_shape, (hi - lo) * (real_t)0.5 + Vector2(pad, pad));
				shape_query->set_transform(Transform2D(0.0, (lo + hi) * (real_t)0.5));
				// (A group box in a crowd may miss a target: its segments are asked.)
				if (crowd.fits(Rect2(lo - Vector2(pad, pad), hi - lo + Vector2(pad, pad) * (real_t)2.0)) && space->intersect_shape(shape_query, 1).is_empty()) {
					for (size_t q = k; q <= last; ++q) {
						const real_t seg = segment_length2d(line[q - 1], line[q]);
						if (seg > (real_t)0.0) {
							offset += seg;
						}
					}
					k = last;
					continue;
				}
			}
		}
		const Vector2 a = line[k - 1];
		const Vector2 c = line[k];
		const real_t seg = segment_length2d(a, c);
		if (!(seg > (real_t)0.0)) {
			continue;
		}
		const Vector2 axis = (c - a) / seg;
		Transform2D box_pose;
		Vector2 box_extents;
		if (!laser_query_box2d(a, c, seg, half_width, box_pose, box_extents)) {
			// A huge but finite segment: no box the server could test (see
			// laser_query_box2d). Its length does not advance the walk either:
			// it is INF and the rest of the beam keeps finite distances.
			continue;
		}
		// One query for the whole segment; in a crowd of bullets, pieces of it
		// (BulletCrowd2D). A target two pieces touch is found once, and
		// max_hits_per_beam stays the segment's limit.
		segment_ids.clear();
		const auto ask = [&](const Vector2 &from, const Vector2 &to) {
			if ((int)segment_ids.size() >= d.max_hits_per_beam) {
				return true;
			}
			if (from != a || to != c) {
				if (!laser_query_box2d(from, to, segment_length2d(from, to), half_width, box_pose, box_extents)) {
					return true;
				}
			}
			ps->shape_set_data(query_shape, box_extents);
			shape_query->set_transform(box_pose);
			const TypedArray<Dictionary> hits = crowd.intersect_shape(*factory, space, shape_query, d.max_hits_per_beam);
			if (nearest_only && hits.size() >= d.max_hits_per_beam && segment_length2d(from, to) > (real_t)1.0) {
				return false;
			}
			for (int h = 0; h < hits.size(); ++h) {
				const Dictionary hit = hits[h];
				const uint64_t id = (uint64_t)(int64_t)hit["collider_id"];
				if (!is_target(d, id)) {
					continue;
				}
				if (std::find(segment_ids.begin(), segment_ids.end(), id) != segment_ids.end()) {
					continue; // another shape of it, or another piece found it
				}
				if ((int)segment_ids.size() >= d.max_hits_per_beam) {
					break;
				}
				segment_ids.push_back(id);
				const Vector2 at = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(id)))->get_global_position();
				const real_t along = Math::clamp((at - a).x * axis.x + (at - a).y * axis.y, (real_t)0.0, seg);
				const real_t dist = offset + along;
				bool known = false;
				for (LaserTarget2D &f : r_found) {
					if (f.id == id) {
						known = true;
						if (dist < f.dist) {
							f.dist = dist;
							f.pos = a + axis * along;
						}
						break;
					}
				}
				if (!known) {
					r_found.push_back({ id, a + axis * along, dist });
				}
			}
			return true;
		};
		crowd.for_pieces(a, c, half_width, [&](const Vector2 &from, const Vector2 &to) {
			// A full answer names any so many targets, not the nearest: a beam
			// that ends at one asks its nearer half first, then the other.
			pieces.assign(1, { from, to });
			while (!pieces.empty()) {
				const std::pair<Vector2, Vector2> piece = pieces.back();
				pieces.pop_back();
				if (!ask(piece.first, piece.second)) {
					const Vector2 mid = piece.first.lerp(piece.second, 0.5);
					pieces.push_back({ mid, piece.second });
					pieces.push_back({ piece.first, mid });
				}
			}
		});
		offset += seg;
	}
	std::sort(r_found.begin(), r_found.end(), nearer_target);
}

bool LaserVolley2D::passes_meet_nothing_new(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Beam &b, int first, int last, real_t half_width, const std::vector<LaserTarget2D> &found) {
	// One box around all these lines, turned along the middle one.
	const std::vector<Vector2> &middle = b.passes[(size_t)((first + last) / 2)];
	const real_t angle = (real_t)(middle.back() - middle.front()).angle();
	const Vector2 x(Math::cos(angle), Math::sin(angle));
	const Vector2 y(-x.y, x.x);
	const Vector2 origin = middle.front();
	Vector2 lo;
	Vector2 hi;
	for (int i = first; i <= last; ++i) {
		for (const Vector2 &p : b.passes[(size_t)i]) {
			const Vector2 off = p - origin;
			const Vector2 q(off.x * x.x + off.y * x.y, off.x * y.x + off.y * y.y);
			lo = Vector2(Math::min(lo.x, q.x), Math::min(lo.y, q.y));
			hi = Vector2(Math::max(hi.x, q.x), Math::max(hi.y, q.y));
		}
	}
	const real_t pad = half_width + (real_t)1.0; // 1 px more: a touch at the edge is never lost
	const Vector2 half = (hi - lo) * (real_t)0.5 + Vector2(pad, pad);
	const Vector2 mid = (lo + hi) * (real_t)0.5;
	const Transform2D pose(x, y, origin + x * mid.x + y * mid.y);
	if (!half.is_finite() || !pose.is_finite()) {
		return false;
	}
	const Vector2 reach(Math::abs(x.x) * half.x + Math::abs(y.x) * half.y, Math::abs(x.y) * half.x + Math::abs(y.y) * half.y);
	BulletCrowd2D &crowd = factory->bullet_crowd();
	if (!crowd.fits(Rect2(pose.columns[2] - reach, reach * (real_t)2.0))) {
		return false; // a crowd may hide a target: the lines are asked
	}
	PhysicsServer2D::get_singleton()->shape_set_data(query_shape, half);
	shape_query->set_transform(pose);
	const TypedArray<Dictionary> hits = crowd.intersect_shape(*factory, space, shape_query, d.max_hits_per_beam);
	if (hits.size() >= d.max_hits_per_beam) {
		return false; // there may be more
	}
	for (int h = 0; h < hits.size(); ++h) {
		const uint64_t id = (uint64_t)(int64_t)((Dictionary)hits[h])["collider_id"];
		const auto same = [id](const LaserTarget2D &f) { return f.id == id; };
		if (is_target(d, id) && std::find_if(found.begin(), found.end(), same) == found.end()) {
			return false;
		}
	}
	return true;
}

void LaserVolley2D::find_targets_between(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Beam &b, int first, int last, real_t half_width, std::vector<LaserTarget2D> &r_found) {
	if (first > last) {
		return;
	}
	if ((first < last || b.passes[(size_t)first].size() > 2) && passes_meet_nothing_new(d, space, b, first, last, half_width, r_found)) {
		return;
	}
	if (first < last) {
		const int mid = (first + last) / 2;
		find_targets_between(d, space, b, first, mid, half_width, r_found);
		find_targets_between(d, space, b, mid + 1, last, half_width, r_found);
		return;
	}
	std::vector<LaserTarget2D> here;
	find_targets_on(d, space, b.passes[(size_t)first], half_width, here);
	const int limit = targets_per_line(d);
	if (limit > 0 && (int)here.size() > limit) {
		here.resize((size_t)limit);
	}
	for (const LaserTarget2D &t : here) {
		const auto same = [&t](const LaserTarget2D &f) { return f.id == t.id; };
		if (std::find_if(r_found.begin(), r_found.end(), same) == r_found.end()) {
			r_found.push_back(t);
		}
	}
}

} // namespace BlastBullets2D
