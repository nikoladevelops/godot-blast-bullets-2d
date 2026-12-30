#include "factory/bullet_crowd2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"
#include "factory/bullet_factory2d.hpp"

#include <cmath>
#include <cstdint>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {
constexpr size_t CROWD_TABLE_SIZE = 8192; // a power of two
constexpr size_t CROWD_MAX_CELLS = CROWD_TABLE_SIZE / 2;
constexpr double CROWD_MAX_COORD = 1073741823.0;

inline int32_t crowd_coord(real_t v, double inv_cell) {
	// Clamped in floating point first (NaN lands on the low end): an int cast
	// out of range is undefined.
	const double c = std::floor((double)v * inv_cell);
	return c > -CROWD_MAX_COORD ? (int32_t)Math::min(c, CROWD_MAX_COORD) : (int32_t)-CROWD_MAX_COORD;
}

inline size_t crowd_hash(int32_t x, int32_t y) {
	const uint64_t h = ((uint64_t)(uint32_t)x * 0x9E3779B97F4A7C15ULL) ^ ((uint64_t)(uint32_t)y * 0xC2B2AE3D27D4EB4FULL);
	return (size_t)(h ^ (h >> 29));
}

inline bool has_bullet_area(const TypedArray<Dictionary> &hits) {
	for (int64_t k = 0; k < hits.size(); ++k) {
		if ((int64_t)((Dictionary)hits[k]).get("collider_id", 0) == 0) {
			return true;
		}
	}
	return false;
}
} // namespace

uint64_t BulletCrowd2D::new_shapes = 0;

template <typename Visit>
void BulletCrowd2D::each_volley(const BulletFactory2D &factory, const Visit &visit) {
	for (const BulletFactory2D *other : BulletFactory2D::factories_in_tree) {
		if (other == nullptr || other->physics_space != factory.physics_space) {
			continue;
		}
		for (const BulletVolley2D *volley : other->living_volleys.in_order()) {
			if (volley->is_active) {
				visit(*volley);
			}
		}
	}
}

void BulletCrowd2D::refresh(const BulletFactory2D &factory) {
	// Again within a sweep when handlers spawned many since: Godot shows a new
	// area's shapes to queries at once, and queued ones as soon as any body
	// moves (move_and_slide).
	if (counted_sweep == factory.sweep_counter && new_shapes - counted_new_shapes <= NEW_SHAPES) {
		return;
	}
	counted_sweep = factory.sweep_counter;
	counted_new_shapes = new_shapes;
	counted_factory = &factory;
	areas_listed = false;
	cells_counted = false;
	volley_boxes.clear();
	total = 0;
	// A sleeping bullet (CollisionCull2D) has no shape a query could meet.
	each_volley(factory, [this](const BulletVolley2D &volley) {
		total += volley.all_bullets_enabled_set.size() - volley.shapes_asleep;
	});
	if (total <= SAFE_SHAPES) {
		return; // bullets alone never cut a query off: nothing to count
	}
	each_volley(factory, [this](const BulletVolley2D &volley) {
		VolleyBox box;
		box.count = volley.all_bullets_enabled_set.size() - volley.shapes_asleep;
		if (box.count <= 0) {
			return;
		}
		box.lo = Vector2(Math::INF, Math::INF);
		box.hi = -box.lo;
		const std::vector<Vector2> &positions = volley.all_cached_instance_origin;
		for (int i : volley.all_bullets_enabled_set.get_active_indexes()) {
			if (i >= 0 && i < (int)positions.size()) {
				const Vector2 &p = positions[(size_t)i];
				box.lo.x = p.x < box.lo.x ? p.x : box.lo.x;
				box.lo.y = p.y < box.lo.y ? p.y : box.lo.y;
				box.hi.x = p.x > box.hi.x ? p.x : box.hi.x;
				box.hi.y = p.y > box.hi.y ? p.y : box.hi.y;
			}
		}
		const real_t grow = volley.get_crowd_reach() + MOVED;
		box.lo -= Vector2(grow, grow);
		box.hi += Vector2(grow, grow);
		volley_boxes.push_back(box);
	});
}

int BulletCrowd2D::count_volleys(const Rect2 &box) const {
	const Vector2 end = box.position + box.size;
	int count = 0;
	for (const VolleyBox &v : volley_boxes) {
		const bool apart = v.lo.x > end.x || v.hi.x < box.position.x || v.lo.y > end.y || v.hi.y < box.position.y;
		count += apart ? 0 : v.count;
	}
	return count;
}

void BulletCrowd2D::ensure_cells() {
	if (cells_counted) {
		return;
	}
	cells_counted = true;
	const BulletFactory2D &factory = *counted_factory;
	cell_center_x.clear();
	cell_center_y.clear();
	cell_bullets.clear();
	single_x.clear();
	single_y.clear();
	single_reach.clear();
	reach = 0.0;
	each_volley(factory, [this](const BulletVolley2D &volley) {
		if (volley.get_crowd_reach() <= MAX_CELL_REACH) {
			reach = Math::max(reach, volley.get_crowd_reach());
		} else {
			count_singly(volley);
		}
	});
	cell_size = 32.0;
	while (!count_cells(factory)) {
		cell_size *= (real_t)2.0; // bullets all over a large world: coarser cells
		if (cell_size > MAX_CELL) {
			table.assign(CROWD_TABLE_SIZE, Cell());
			each_volley(factory, [this](const BulletVolley2D &volley) {
				if (volley.get_crowd_reach() <= MAX_CELL_REACH) {
					count_singly(volley);
				}
			});
			break;
		}
	}
	reach += MOVED;
	for (const Cell &cell : table) {
		if (cell.count > 0) {
			cell_center_x.push_back((float)(((double)cell.x + 0.5) * (double)cell_size));
			cell_center_y.push_back((float)(((double)cell.y + 0.5) * (double)cell_size));
			cell_bullets.push_back(cell.count);
		}
	}
}

void BulletCrowd2D::count_singly(const BulletVolley2D &volley) {
	const std::vector<Vector2> &positions = volley.all_cached_instance_origin;
	for (int i : volley.all_bullets_enabled_set.get_active_indexes()) {
		if (i >= 0 && i < (int)positions.size() && !volley.shape_sleeps(i)) {
			single_x.push_back((float)positions[i].x);
			single_y.push_back((float)positions[i].y);
			single_reach.push_back((float)(volley.get_crowd_reach() + MOVED));
		}
	}
}

size_t BulletCrowd2D::find_slot(int32_t x, int32_t y) const {
	size_t slot = crowd_hash(x, y) & (CROWD_TABLE_SIZE - 1);
	while (table[slot].count > 0 && (table[slot].x != x || table[slot].y != y)) {
		slot = (slot + 1) & (CROWD_TABLE_SIZE - 1);
	}
	return slot;
}

bool BulletCrowd2D::count_cells(const BulletFactory2D &factory) {
	table.assign(CROWD_TABLE_SIZE, Cell());
	const double inv_cell = 1.0 / (double)cell_size;
	size_t occupied = 0;
	each_volley(factory, [&](const BulletVolley2D &volley) {
		if (volley.get_crowd_reach() > MAX_CELL_REACH) {
			return; // (one by one)
		}
		const std::vector<Vector2> &positions = volley.all_cached_instance_origin;
		Cell *last = nullptr; // neighbours in a volley usually share a cell
		for (int i : volley.all_bullets_enabled_set.get_active_indexes()) {
			if (occupied > CROWD_MAX_CELLS) {
				return;
			}
			if (i < 0 || i >= (int)positions.size() || volley.shape_sleeps(i) || !Math::is_finite(positions[i].x) || !Math::is_finite(positions[i].y)) {
				continue;
			}
			const int32_t x = crowd_coord(positions[i].x, inv_cell);
			const int32_t y = crowd_coord(positions[i].y, inv_cell);
			if (last == nullptr || last->x != x || last->y != y) {
				last = &table[find_slot(x, y)];
				if (last->count == 0) {
					last->x = x;
					last->y = y;
					++occupied;
				}
			}
			++last->count;
		}
	});
	return occupied <= CROWD_MAX_CELLS;
}

void BulletCrowd2D::list_areas(const BulletFactory2D &factory) {
	areas_listed = true;
	areas.clear();
	each_volley(factory, [this](const BulletVolley2D &volley) {
		if (volley.area.is_valid()) {
			areas.push_back(volley.area);
		}
	});
}

TypedArray<RID> BulletCrowd2D::list_awake_areas(const BulletFactory2D &factory) const {
	TypedArray<RID> awake;
	each_volley(factory, [&awake](const BulletVolley2D &volley) {
		if (volley.area.is_valid() && volley.all_bullets_enabled_set.size() > volley.shapes_asleep) {
			awake.push_back(volley.area);
		}
	});
	return awake;
}

Rect2 BulletCrowd2D::piece_box(const Vector2 &a, const Vector2 &b, real_t half_width) {
	const Vector2 lo(Math::min(a.x, b.x) - half_width, Math::min(a.y, b.y) - half_width);
	const Vector2 hi(Math::max(a.x, b.x) + half_width, Math::max(a.y, b.y) + half_width);
	return Rect2(lo, hi - lo);
}

int BulletCrowd2D::count_in_box(const Rect2 &box) {
	ensure_cells();
	int count = 0;
	const Vector2 middle = box.position + box.size * (real_t)0.5;
	const float mx = (float)middle.x, my = (float)middle.y, bx = (float)(box.size.x * (real_t)0.5), by = (float)(box.size.y * (real_t)0.5);
	for (size_t k = 0; k < single_x.size(); ++k) {
		const bool in = (std::fabs(single_x[k] - mx) <= bx + single_reach[k]) & (std::fabs(single_y[k] - my) <= by + single_reach[k]);
		count += in ? 1 : 0;
	}
	const Vector2 lo = box.position - Vector2(reach, reach);
	const Vector2 hi = box.position + box.size + Vector2(reach, reach);
	const double inv_cell = 1.0 / (double)cell_size;
	const int32_t x0 = crowd_coord(lo.x, inv_cell);
	const int32_t x1 = crowd_coord(hi.x, inv_cell);
	const int32_t y0 = crowd_coord(lo.y, inv_cell);
	const int32_t y1 = crowd_coord(hi.y, inv_cell);
	if (((int64_t)x1 - x0 + 1) * ((int64_t)y1 - y0 + 1) <= 64) { // a small box: look its cells up
		for (int32_t y = y0; y <= y1; ++y) {
			for (int32_t x = x0; x <= x1; ++x) {
				count += table[find_slot(x, y)].count;
			}
		}
		return count;
	}
	// Every cell whose square, grown by the reach, meets the box (no branches:
	// the compiler tests several at once).
	const Vector2 center = (lo + hi) * (real_t)0.5;
	const Vector2 half = (hi - lo) * (real_t)0.5 + Vector2(cell_size, cell_size) * (real_t)0.5;
	const float cx = (float)center.x, cy = (float)center.y, hx = (float)half.x, hy = (float)half.y;
	const size_t n = cell_bullets.size();
	for (size_t k = 0; k < n; ++k) {
		const bool in = (std::fabs(cell_center_x[k] - cx) <= hx) & (std::fabs(cell_center_y[k] - cy) <= hy);
		count += in ? cell_bullets[k] : 0;
	}
	return count;
}

int BulletCrowd2D::count_on_line(const Vector2 &from, const Vector2 &to) {
	ensure_cells();
	const float length = (float)segment_length2d(from, to);
	if (!(length > 0.0f)) {
		return 0;
	}
	// Every cell whose circle, grown by the reach, meets the line.
	const float ax = (float)from.x, ay = (float)from.y;
	const float ux = (float)(to.x - from.x) / length, uy = (float)(to.y - from.y) / length;
	const float r = (float)(cell_size * (real_t)0.70711 + reach);
	const float end = length + r;
	int count = 0;
	const size_t n = cell_bullets.size();
	for (size_t k = 0; k < n; ++k) {
		const float dx = cell_center_x[k] - ax;
		const float dy = cell_center_y[k] - ay;
		const float along = dx * ux + dy * uy;
		const float aside = dx * uy - dy * ux;
		const bool on = (along >= -r) & (along <= end) & (std::fabs(aside) <= r);
		count += on ? cell_bullets[k] : 0;
	}
	for (size_t k = 0; k < single_x.size(); ++k) {
		const float dx = single_x[k] - ax;
		const float dy = single_y[k] - ay;
		const float along = dx * ux + dy * uy;
		const float aside = dx * uy - dy * ux;
		const bool on = (along >= -single_reach[k]) & (along <= length + single_reach[k]) & (std::fabs(aside) <= single_reach[k]);
		count += on ? 1 : 0;
	}
	return count;
}

Dictionary BulletCrowd2D::ray_in_pieces(PhysicsDirectSpaceState2D *space, const Ref<PhysicsRayQueryParameters2D> &query, const Vector2 &from, const Vector2 &to, int &r_cuts) {
	if (!fits_line(from, to) && segment_length2d(from, to) > MIN_PIECE && r_cuts-- > 0) {
		const Vector2 mid = from + (to - from) * (real_t)0.5;
		if (mid.is_finite() && mid != from && mid != to) {
			const Dictionary near_hit = ray_in_pieces(space, query, from, mid, r_cuts);
			if (!near_hit.is_empty()) {
				return near_hit;
			}
			// One pixel back: a wall exactly at the cut is inside this half.
			return ray_in_pieces(space, query, mid.move_toward(from, 1.0), to, r_cuts);
		}
	}
	query->set_from(from);
	query->set_to(to);
	return space->intersect_ray(query);
}

TypedArray<Dictionary> BulletCrowd2D::intersect_shape(const BulletFactory2D &factory, PhysicsDirectSpaceState2D *space, const Ref<PhysicsShapeQueryParameters2D> &query, int max_results) {
	TypedArray<Dictionary> hits = space->intersect_shape(query, max_results);
	// Twice at most: the second time with the volleys a handler spawned since
	// this sweep listed them.
	for (int attempt = 0; attempt < 2 && hits.size() >= max_results && has_bullet_area(hits); ++attempt) {
		if (!areas_listed || attempt > 0) {
			list_areas(factory);
		}
		const TypedArray<RID> existing = query->get_exclude();
		if (existing.is_empty()) {
			query->set_exclude(areas);
		} else {
			TypedArray<RID> merged = existing.duplicate();
			for (int64_t k = 0; k < areas.size(); ++k) {
				const RID area = areas[k];
				if (!merged.has(area)) {
					merged.push_back(area);
				}
			}
			query->set_exclude(merged);
		}
		hits = space->intersect_shape(query, max_results);
	}
	return hits;
}

} // namespace BlastBullets2D
