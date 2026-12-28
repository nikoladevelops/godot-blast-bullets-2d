// Where a beam ends because of what it hits. With LaserData2D.pierce_limit it
// stops at the last target it may pierce. With chain_jumps it stops at the
// first one and jumps on, from target to target, to the nearest one within
// chain_range nobody of the chain is yet. The jumps are part of the beam: they
// are drawn, hit, graze and clash like the rest of it. While the laser does
// not hit (it fades), the end stays where the last hits put it.

#include "laser/laser_geometry2d.hpp"
#include "laser/laser_volley2d.hpp"

#include "factory/bullet_factory2d.hpp"

#include <godot_cpp/classes/physics_server2d.hpp>

#include <algorithm>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

int LaserVolley2D::targets_per_line(const LaserData2D &d) const {
	return tuning.chain_jumps(d) > 0 ? 1 : tuning.pierce_limit(d);
}

void LaserVolley2D::strike_at(const Vector2 &at, uint64_t target_id) {
	strikes = true;
	Beam &b = beams.front();
	b.has_target = true;
	b.target_is_point = target_id == 0;
	b.target_id = target_id;
	b.target_point = at;
	update_beam_geometry(b, 0.0); // drawn there from the first frame on
	snap_beam_history(b);
}

bool LaserVolley2D::locks_on() const {
	return strikes || (data.is_valid() && data->aim == LaserData2D::LASER_AIM_LOCK_ON);
}

void LaserVolley2D::end_at_targets(const LaserData2D &d, PhysicsDirectSpaceState2D *space, Beam &b, bool was_hitting, std::vector<LaserTarget2D> &r_found) {
	const int limit = targets_per_line(d);
	b.cut_at = -1.0;
	if (limit <= 0) {
		b.chain.clear();
		return;
	}
	if (tuning.chain_jumps(d) > 0 && b.has_target && !b.target_is_point && locks_on()) {
		// It strikes the target it locked on to, whoever stands before it.
		const auto locked = std::find_if(r_found.begin(), r_found.end(), [&b](const LaserTarget2D &f) { return f.id == b.target_id; });
		if (locked != r_found.end()) {
			std::swap(*locked, r_found.front());
		}
	}
	if ((int)r_found.size() > limit) {
		r_found.resize((size_t)limit);
	}
	if ((int)r_found.size() == limit && r_found.back().dist < b.length_now) {
		b.cut_at = r_found.back().dist;
		cut_beam(b, b.cut_at);
	}
	if (tuning.chain_jumps(d) > 0) {
		jump_on(d, space, b, r_found);
	} else {
		b.chain.clear();
	}
	if ((!was_hitting || b.jumped) && (b.cut_at >= (real_t)0.0 || !b.chain.empty())) {
		snap_beam_history(b); // it never reached farther: no way back to draw
	}
}

void LaserVolley2D::jump_on(const LaserData2D &d, PhysicsDirectSpaceState2D *space, Beam &b, std::vector<LaserTarget2D> &r_found) {
	std::vector<ChainLink2D> before;
	before.swap(b.chain);
	if (r_found.empty()) {
		b.chain_reach = 0.0;
		return;
	}
	b.chain.push_back({ r_found.front().id, r_found.front().pos });
	chain_ids.clear();
	chain_ids.insert(r_found.front().id);
	real_t look = (real_t)d.chain_range;
	const size_t first = b.points.size() - 1;
	const int jumps = d.pierce_limit > 0 ? Math::min(tuning.chain_jumps(d), tuning.pierce_limit(d) - 1) : tuning.chain_jumps(d);
	real_t left = d.extend_speed > 0.0 ? b.chain_reach : std::numeric_limits<real_t>::max();
	while ((int)b.chain.size() <= jumps && left > (real_t)0.0) {
		uint64_t followed_by = 0; // who came after this one last tick
		for (size_t k = 0; k + 1 < before.size(); ++k) {
			if (before[k].id == b.chain.back().id) {
				followed_by = before[k + 1].id;
				break;
			}
		}
		ChainLink2D next;
		if (!find_next_link(d, space, b, followed_by, look, next)) {
			break;
		}
		const Vector2 from = b.points.back();
		const real_t way = segment_length2d(from, next.at);
		if (way > left) {
			b.points.push_back(from.lerp(next.at, left / way)); // still on its way there
			b.length_now += left;
			break;
		}
		left -= way;
		add_link(b, next);
		chain_ids.insert(next.id);
		r_found.push_back({ next.id, next.at, b.length_now });
	}
	// Another target in one's place: the jump is there at once, it never slid
	// over from the old one.
	for (size_t k = 1; k < b.chain.size() && k < before.size(); ++k) {
		if (b.chain[k].id != before[k].id) {
			for (size_t i = first + 1; i < b.points.size() && i < b.prev_points.size(); ++i) {
				b.prev_points[i] = b.points[i];
			}
			break;
		}
	}
}

void LaserVolley2D::add_link(Beam &b, const ChainLink2D &link) {
	const real_t way = segment_length2d(b.points.back(), link.at);
	if (way > (real_t)0.0 && Math::is_finite(way)) {
		b.points.push_back(link.at);
		b.length_now += way;
	}
	b.chain.push_back(link);
	b.blocked = false; // it went on from there
}

bool LaserVolley2D::jump_is_free(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Vector2 &from, const Vector2 &to) {
	if (tuning.wall_mask(d) == 0 || from == to) {
		return true;
	}
	if (ray_query.is_null()) {
		ray_query.instantiate();
	}
	ray_query->set_collision_mask(tuning.wall_mask(d));
	ray_query->set_collide_with_bodies(true);
	ray_query->set_collide_with_areas(false);
	ray_query->set_hit_from_inside(false);
	return factory->bullet_crowd().intersect_ray(space, ray_query, from, to).is_empty();
}

bool LaserVolley2D::find_next_link(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Beam &b, uint64_t followed_by, real_t &r_look, ChainLink2D &r_next) {
	const Vector2 from = b.points.back();
	const real_t reach = (real_t)d.chain_range;
	const int many = 64 + (int)b.chain.size();
	std::vector<LaserTarget2D> &near = chain_near;
	// Who came after this one last tick stays the next one while it can: a
	// chain that always took the nearest would flicker between two.
	const Node2D *followed = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(followed_by)));
	if (followed != nullptr && !chain_ids.has(followed_by) && followed->is_inside_tree()) {
		const real_t way = segment_length2d(from, followed->get_global_position());
		if (Math::is_finite(way)) {
			find_targets_around(d, space, from, Math::min(reach, way + (real_t)1.0), 4096, near);
			for (const LaserTarget2D &t : near) {
				if (t.id == followed_by && jump_is_free(d, space, from, t.pos)) {
					r_next = { t.id, t.pos };
					return true;
				}
			}
		}
	}
	// The nearest one. The physics server names any so many shapes, not the
	// nearest: the circle shrinks after a full answer and grows after an empty
	// one, from the size that was right for the last jump (r_look).
	real_t searched = -1.0; // nobody who is free stands this near
	real_t too_many = std::numeric_limits<real_t>::max();
	real_t range = Math::min(reach, r_look);
	for (int k = 0; k < 48; ++k) {
		const bool all = find_targets_around(d, space, from, range, many, near);
		if (!all && k < 40 && range > (real_t)0.01) {
			too_many = range;
			range = (Math::max(searched, (real_t)0.0) + range) * (real_t)0.5;
			continue;
		}
		r_look = range;
		std::sort(near.begin(), near.end(), nearer_target);
		for (const LaserTarget2D &t : near) {
			if (t.dist > range && range < reach) {
				break; // it only reaches into the circle: another may be nearer
			}
			if (t.dist > searched && jump_is_free(d, space, from, t.pos)) {
				r_next = { t.id, t.pos };
				return true;
			}
		}
		if (range >= reach) {
			return false;
		}
		searched = range;
		range = too_many < std::numeric_limits<real_t>::max() ? (range + too_many) * (real_t)0.5 : Math::min(reach, range * (real_t)2.0);
	}
	return false;
}

bool LaserVolley2D::find_targets_around(const LaserData2D &d, PhysicsDirectSpaceState2D *space, const Vector2 &from, real_t range, int most, std::vector<LaserTarget2D> &r_near) {
	r_near.clear();
	if (!(range > (real_t)0.0)) {
		return true;
	}
	PhysicsServer2D *ps = PhysicsServer2D::get_singleton();
	BulletCrowd2D &crowd = factory->bullet_crowd();
	const Rect2 all(from - Vector2(range, range), Vector2(range, range) * (real_t)2.0);
	if (!all.is_finite()) {
		return true;
	}
	bool seen_all = true;
	const auto take = [&]() {
		const TypedArray<Dictionary> hits = crowd.intersect_shape(*factory, space, shape_query, most);
		seen_all = seen_all && hits.size() < most;
		for (int h = 0; h < hits.size(); ++h) {
			const uint64_t id = (uint64_t)(int64_t)((Dictionary)hits[h])["collider_id"];
			const auto same_target = [id](const LaserTarget2D &t) { return t.id == id; };
			if (chain_ids.has(id) || std::find_if(r_near.begin(), r_near.end(), same_target) != r_near.end() || !is_target(d, id)) {
				continue;
			}
			const Vector2 at = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(id)))->get_global_position();
			const real_t dist = segment_length2d(from, at);
			if (at.is_finite() && Math::is_finite(dist)) {
				r_near.push_back({ id, at, dist });
			}
		}
	};
	if (crowd.fits(all)) {
		if (!chain_shape.is_valid()) {
			chain_shape = ps->circle_shape_create();
		}
		ps->shape_set_data(chain_shape, range);
		shape_query->set_shape_rid(chain_shape);
		shape_query->set_transform(Transform2D(0.0, from));
		take();
		shape_query->set_shape_rid(query_shape);
		return seen_all;
	}
	// So many bullets that they may hide a target (BulletCrowd2D): the tiles
	// the circle reaches, one by one.
	crowd.for_tiles(all, [&](const Rect2 &tile) {
		const Vector2 nearest = from.clamp(tile.position, tile.position + tile.size);
		if (from.distance_to(nearest) <= range) {
			ps->shape_set_data(query_shape, tile.size * (real_t)0.5);
			shape_query->set_transform(Transform2D(0.0, tile.position + tile.size * (real_t)0.5));
			take();
		}
	});
	return seen_all;
}

void LaserVolley2D::keep_end(Beam &b) {
	if (b.cut_at >= (real_t)0.0) {
		cut_beam(b, b.cut_at);
	}
	std::vector<ChainLink2D> links;
	links.swap(b.chain);
	for (size_t k = 0; k < links.size(); ++k) {
		const Node2D *node = Object::cast_to<Node2D>(ObjectDB::get_instance(ObjectID(links[k].id)));
		if (k > 0 && node != nullptr && node->is_inside_tree() && node->get_global_position().is_finite()) {
			links[k].at = node->get_global_position(); // it stays on them, and where they died
		}
		if (k == 0) {
			b.chain.push_back(links[k]);
		} else {
			add_link(b, links[k]);
		}
	}
}

} // namespace BlastBullets2D
