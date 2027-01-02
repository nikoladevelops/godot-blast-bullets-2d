// The factory's flock pass (boids): gather, exact spatial hash grid, one
// steering vector per bullet. See flock_solver2d.hpp for the contract; the
// volley applies the result in step_flock (bullet_volley2d_tick.cpp).

#include "factory/flock_solver2d.hpp"

#include "bullet_volley/bullet_volley2d.hpp"

#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>

using namespace godot;

namespace BlastBullets2D {

namespace {

// Cells farther than this from the origin stay out of the grid: a bullet
// there neither steers nor counts (saturated coordinates would otherwise
// pile into one cell and make the pass quadratic).
constexpr double CELL_LIMIT = 1073741824.0; // 2^30
// Below this squared distance two flockmates are stacked: no direction to
// part along, so each pair parts along a fixed direction of its own.
constexpr double COINCIDENT_SQ = 1e-12;
// |V| cap: keeps extreme weights finite (the turn is complete long before).
constexpr double MAX_STEER = 1e6;

// Scan order of the neighbor cells around a member's own cell: the 8-ring,
// then the 16-ring.
constexpr int RING_DX[24] = { 1, 1, 0, -1, -1, -1, 0, 1, 2, 2, 2, 1, 0, -1, -2, -2, -2, -2, -2, -1, 0, 1, 2, 2 };
constexpr int RING_DY[24] = { 0, 1, 1, 1, 0, -1, -1, -1, 0, 1, 2, 2, 2, 2, 2, 1, 0, -1, -2, -2, -2, -2, -2, -1 };
// A flock whose occupied cells fill a box of at most this many cells per
// occupied cell (plus a small floor) looks neighbors up in a dense array.
constexpr int DENSE_FACTOR = 8;

// Several cores (ParallelWork2D): bullets to steer per piece of work, and per
// helper worth waking.
constexpr uint32_t PIECE_MEMBERS = 64;
constexpr uint32_t HELPER_MEMBERS = 256;

// 64 unit directions for stacked pairs (no trig per pair).
struct CoincidentDirections {
	float x[64];
	float y[64];
	CoincidentDirections() {
		for (int k = 0; k < 64; ++k) {
			const double angle = ((double)k + 0.5) * Math::TAU / 64.0;
			x[k] = (float)std::cos(angle);
			y[k] = (float)std::sin(angle);
		}
	}
};
const CoincidentDirections &coincident_directions() {
	static const CoincidentDirections directions;
	return directions;
}

inline uint32_t mix32(uint32_t h) {
	h ^= h >> 16;
	h *= 0x7feb352du;
	h ^= h >> 15;
	h *= 0x846ca68bu;
	h ^= h >> 16;
	return h;
}

inline uint64_t mix64(uint64_t h) {
	h ^= h >> 33;
	h *= 0xff51afd7ed558ccdull;
	h ^= h >> 33;
	h *= 0xc4ceb9fe1a85ec53ull;
	h ^= h >> 33;
	return h;
}

inline size_t next_pow2(size_t value) {
	size_t out = 16;
	while (out < value) {
		out <<= 1;
	}
	return out;
}

// 1 / sqrt(x) for x > 0, without a division or sqrt instruction: the
// classic bit-level estimate refined by two Newton steps (relative error
// below 5e-6). Plain integer and float operations, so every CPU computes the
// same bits (hardware rsqrt estimates differ between vendors).
template <class T>
inline T refine_inverse(T x, T y) {
	const T half = 0.5f * x;
	y = y * (1.5f - half * y * y);
	return y * (1.5f - half * y * y);
}

inline float inv_sqrt2d(float x) {
	uint32_t bits;
	std::memcpy(&bits, &x, sizeof(bits));
	bits = 0x5f375a86u - (bits >> 1);
	float y;
	std::memcpy(&y, &bits, sizeof(y));
	return refine_inverse(x, y);
}

// Whether a flockmate at offset (dx, dy) (squared distance d2) lies within
// half_cos of the unit heading (hx, hy): the field of view, without a sqrt.
// Only use native four-wide arithmetic. Other targets (including scalar
// WebAssembly) take the same visits one at a time.
#if (defined(__GNUC__) || defined(__clang__)) && (defined(__SSE2__) || defined(__ARM_NEON) || defined(__wasm_simd128__))
#define FLOCK_SIMD
using Float4 = float __attribute__((vector_size(16)));
using Uint4 = uint32_t __attribute__((vector_size(16)));
template <class T>
inline T load_four(const void *src) {
	T values;
	std::memcpy(&values, src, sizeof(values));
	return values;
}

// Same estimate and both Newton steps as inv_sqrt2d. Hardware estimates
// would make the direction depend on the CPU.
inline Float4 inv_sqrt_four(Float4 q2) {
	Uint4 bits;
	std::memcpy(&bits, &q2, 16);
	bits = 0x5f375a86u - (bits >> 1);
	Float4 inv;
	std::memcpy(&inv, &bits, 16);
	return refine_inverse(q2, inv);
}

#endif

inline bool in_view2d(float dx, float dy, float d2, float hx, float hy, float half_cos, float half_cos2) {
	const float along = dx * hx + dy * hy;
	if (half_cos >= 0.0f) {
		return along > 0.0f && along * along >= half_cos2 * d2;
	}
	return along >= 0.0f || along * along <= half_cos2 * d2;
}

inline bool finite_float(float value) {
	return std::isfinite(value);
}

} // namespace

void FlockSolver2D::begin(uint64_t new_sweep, double now, double previous) {
	sweep = new_sweep;
	clock_now = now;
	clock_previous = previous;
	++stamp;
	if (stamp == 0) {
		// Wrapped: no slot may look occupied by accident.
		for (GroupSlot &slot : group_table) {
			slot.stamp = 0;
		}
		for (CellSlot &slot : cell_table) {
			slot.stamp = 0;
		}
		stamp = 1;
	}
	groups.clear();
	steer.clear();
	crowding.clear();
	neighbors.clear();
	gathered.clear();
	cached_volleys.clear();
	m_slot.clear();
	m_group.clear();
	m_cell.clear();
	m_query.clear();
	m_mate.clear();
	cell_group.clear();
	cell_cx.clear();
	cell_cy.clear();
	cell_total = 0;
	stats = Stats();
}

void FlockSolver2D::clear() {
	*this = FlockSolver2D();
}

void FlockSolver2D::grow_group_table() {
	std::vector<GroupSlot> old;
	old.swap(group_table);
	group_table.assign(next_pow2(old.size() * 2), GroupSlot());
	const size_t mask = group_table.size() - 1;
	for (const GroupSlot &slot : old) {
		if (slot.stamp != stamp) {
			continue;
		}
		size_t at = mix64(slot.key.flock_id ^ mix64(slot.key.value + slot.key.kind)) & mask;
		while (group_table[at].stamp == stamp) {
			at = (at + 1) & mask;
		}
		group_table[at] = slot;
	}
}

uint32_t FlockSolver2D::group_for(const GroupKey &key, const BulletFlock2D &flock) {
	if (group_table.empty() || (groups.size() + 1) * 2 > group_table.size()) {
		grow_group_table();
	}
	const size_t mask = group_table.size() - 1;
	size_t at = mix64(key.flock_id ^ mix64(key.value + key.kind)) & mask;
	while (group_table[at].stamp == stamp) {
		const GroupKey &k = group_table[at].key;
		if (k.flock_id == key.flock_id && k.value == key.value && k.kind == key.kind) {
			return group_table[at].group;
		}
		at = (at + 1) & mask;
	}
	// New flock this pass: its rules, read once.
	Group g;
	const double neighbor_range = (double)flock.neighbor_range;
	const double separation_range = (double)flock.separation_range;
	const double reach = MAX(neighbor_range, separation_range);
	g.separation = (double)flock.separation;
	g.alignment = (double)flock.alignment;
	g.cohesion = (double)flock.cohesion;
	g.neighbor_range_sq = neighbor_range * neighbor_range;
	g.separation_range_sq = separation_range * separation_range;
	g.inv_neighbor_range = neighbor_range > 0.0 ? 1.0 / neighbor_range : 0.0;
	g.inv_separation_range = separation_range > 0.0 ? 1.0 / separation_range : 0.0;
	g.reach_sq = reach * reach;
	g.inv_cell = reach > 0.0 ? 2.0 / reach : 0.0;
	g.sized = flock.count_bullet_size;
	g.neighbor_range = (float)neighbor_range;
	g.separation_range = (float)separation_range;
	g.lookahead = (float)flock.separation_lookahead_sec;
	g.max_neighbors = flock.max_neighbors > 0 ? (uint32_t)flock.max_neighbors : std::numeric_limits<uint32_t>::max();
	g.update_interval = (double)flock.update_interval;
	g.view_limited = flock.view_angle_degrees < 360.0;
	g.view_cos = (float)std::cos(Math::deg_to_rad((double)flock.view_angle_degrees) * 0.5);
	g.view_cos2 = g.view_cos * g.view_cos;
	const uint32_t index = (uint32_t)groups.size();
	groups.push_back(g);
	GroupSlot &slot = group_table[at];
	slot.stamp = stamp;
	slot.group = index;
	slot.key = key;
	return index;
}

uint32_t FlockSolver2D::hash_cell(uint32_t group, int32_t cx, int32_t cy) {
	return mix32((uint32_t)cx * 0x8da6b343u ^ (uint32_t)cy * 0xd8163841u ^ group * 0xcb1ab31fu);
}

void FlockSolver2D::grow_cell_table(size_t want) {
	cell_table.assign(next_pow2(want * 2), CellSlot());
	const size_t mask = cell_table.size() - 1;
	for (uint32_t c = 0; c < cell_total; ++c) {
		size_t at = hash_cell(cell_group[c], cell_cx[c], cell_cy[c]) & mask;
		while (cell_table[at].stamp == stamp) {
			at = (at + 1) & mask;
		}
		CellSlot &slot = cell_table[at];
		slot.stamp = stamp;
		slot.group = cell_group[c];
		slot.cx = cell_cx[c];
		slot.cy = cell_cy[c];
		slot.cell = c;
	}
}

uint32_t FlockSolver2D::cell_for(uint32_t group, int32_t cx, int32_t cy) {
	if (cell_table.empty() || ((size_t)cell_total + 1) * 2 > cell_table.size()) {
		grow_cell_table((size_t)cell_total + 1);
	}
	const size_t mask = cell_table.size() - 1;
	size_t at = hash_cell(group, cx, cy) & mask;
	while (cell_table[at].stamp == stamp) {
		const CellSlot &slot = cell_table[at];
		if (slot.group == group && slot.cx == cx && slot.cy == cy) {
			return slot.cell;
		}
		at = (at + 1) & mask;
	}
	CellSlot &slot = cell_table[at];
	slot.stamp = stamp;
	slot.group = group;
	slot.cx = cx;
	slot.cy = cy;
	slot.cell = cell_total;
	cell_group.push_back(group);
	cell_cx.push_back(cx);
	cell_cy.push_back(cy);
	return cell_total++;
}

int64_t FlockSolver2D::find_cell(uint32_t group, int32_t cx, int32_t cy) const {
	const size_t mask = cell_table.size() - 1;
	size_t at = hash_cell(group, cx, cy) & mask;
	while (cell_table[at].stamp == stamp) {
		const CellSlot &slot = cell_table[at];
		if (slot.group == group && slot.cx == cx && slot.cy == cy) {
			return slot.cell;
		}
		at = (at + 1) & mask;
	}
	return -1;
}

void FlockSolver2D::add_volley(BulletVolley2D &volley, const FlockConfig2D &config, uint64_t volley_id) {
	const BulletFlock2D *flock = config.flock.ptr();
	if (flock == nullptr) {
		return;
	}
	GroupKey key;
	key.flock_id = flock->get_instance_id();
	if (config.scope == BulletFlock2D::SCOPE_SHARED) {
		key.kind = 1;
	} else if (config.scope == BulletFlock2D::SCOPE_PER_VOLLEY) {
		key.kind = 2;
		key.value = volley_id;
	} else {
		key.value = config.owner_id;
	}
	const uint32_t group = group_for(key, *flock);
	const double interval = groups[group].update_interval;
	// Bullet size (count_bullet_size): half the drawn quad's mean side,
	// times each bullet's own scale below.
	const bool sized = groups[group].sized;
	const Vector2 quad = volley.texture_size;
	const double quad_radius = flock_quad_radius2d(quad);
	const Transform2D *poses = volley.all_cached_instance_transforms.data();
	const int pose_count = (int)volley.all_cached_instance_transforms.size();

	const int amount = MAX(volley.amount_bullets, 0);
	const uint32_t base = (uint32_t)steer.size();
	steer.resize((size_t)base + (size_t)amount);
	crowding.resize((size_t)base + (size_t)amount);
	neighbors.resize((size_t)base + (size_t)amount);
	gathered.resize((size_t)base + (size_t)amount);
	stats.members += amount;
	// On an interval the volley keeps each bullet's last steering: a bullet
	// not due this pass reuses it (and still counts as a flockmate).
	FlockSteerCache2D *cache = nullptr;
	if (interval <= 0.0) {
		// Every tick: a cache from an earlier interval setting would be
		// stale by the time an interval comes back.
		if (!volley.flock_cache.empty()) {
			volley.flock_cache.clear();
		}
	} else {
		// A rules edit (rules_serial) reaches every bullet on the next tick,
		// even between its refreshes.
		if ((int)volley.flock_cache.size() != amount || volley.flock_cache_serial != config.serial || volley.flock_cache_rules != flock->rules_serial) {
			volley.flock_cache.assign((size_t)amount, FlockSteerCache2D());
			volley.flock_cache_serial = config.serial;
			volley.flock_cache_rules = flock->rules_serial;
		}
		cache = volley.flock_cache.data();
		CachedVolley cached;
		cached.volley = &volley;
		cached.base = base;
		cached.amount = (uint32_t)amount;
		cached_volleys.push_back(cached);
	}

	const int limit = MIN(MIN(amount, (int)volley.all_cached_instance_origin.size()), MIN((int)volley.all_cached_direction.size(), (int)volley.all_cached_speed.size()));
	const Vector2 *origins = volley.all_cached_instance_origin.data();
	const Vector2 *directions = volley.all_cached_direction.data();
	const real_t *speeds = volley.all_cached_speed.data();
	for (int i = 0; i < limit; ++i) {
		if (!volley.all_bullets_enabled_set.contains(i)) {
			continue;
		}
		const float x = (float)origins[i].x;
		const float y = (float)origins[i].y;
		if (!finite_float(x) || !finite_float(y)) {
			continue;
		}
		float radius = 0.0f;
		if (sized && i < pose_count) {
			const double r = flock_bullet_radius2d(quad_radius, poses[i]);
			if (r > 0.0) {
				radius = (float)r;
				groups[group].max_radius = MAX(groups[group].max_radius, r);
			}
		}
		// Flight heading: a negative speed flies against the direction. A
		// zero or broken heading still counts as a position.
		const double sign = speeds[i] < 0.0 ? -1.0 : 1.0;
		double hx = (double)directions[i].x * sign;
		double hy = (double)directions[i].y * sign;
		const double h2 = hx * hx + hy * hy;
		if (std::isfinite(h2) && h2 > 1e-8) {
			const double inv = 1.0 / std::sqrt(h2);
			hx *= inv;
			hy *= inv;
		} else {
			hx = 0.0;
			hy = 0.0;
		}
		const uint32_t ordinal = groups[group].next_ordinal++;
		uint8_t query = 1;
		if (cache != nullptr && cache[i].valid) {
			steer[base + (uint32_t)i] = cache[i].steer;
			crowding[base + (uint32_t)i] = cache[i].crowd;
			neighbors[base + (uint32_t)i] = cache[i].neighbors;
			// Due when the clock crossed this bullet's next refresh: phases
			// spread by the golden ratio, so the refreshes of a flock spread
			// evenly over the interval.
			const double phase = (ordinal * 0.6180339887498949 - std::floor(ordinal * 0.6180339887498949)) * interval;
			query = std::floor((clock_now + phase) / interval) != std::floor((clock_previous + phase) / interval) ? 1 : 0;
		}
		gathered[base + (uint32_t)i] = 1;
		m_slot.push_back(base + (uint32_t)i);
		m_group.push_back(group);
		m_query.push_back(query);
		Mate mate;
		mate.x = x;
		mate.y = y;
		mate.hx = (float)hx;
		mate.hy = (float)hy;
		mate.ordinal = (ordinal & MATE_ORDINAL_MASK) | ((hx != 0.0 || hy != 0.0) ? MATE_HEADING_BIT : 0u);
		mate.r = radius;
		// Ahead along its own flight (0 lookahead: exactly here).
		const float ahead = (float)(std::fabs((double)speeds[i]) * groups[group].lookahead);
		mate.ax = x;
		mate.ay = y;
		if (ahead > 0.0f && finite_float(ahead)) {
			const float ax = x + (float)hx * ahead;
			const float ay = y + (float)hy * ahead;
			if (finite_float(ax) && finite_float(ay)) {
				mate.ax = ax;
				mate.ay = ay;
			}
		}
		m_mate.push_back(mate);
	}

	FlockView2D &view = volley.flock_view;
	view.base = base;
	view.sweep = sweep;
	view.life = volley.volley_generation;
	view.serial = config.serial;
	view.max_turn_rad = (real_t)Math::deg_to_rad((double)flock->max_turn_rate_degrees);
	view.blend_in_sec = flock->blend_in_sec;
	view.turn_smoothing_sec = flock->turn_smoothing_sec;
	view.face_heading = flock->face_heading;
}

void FlockSolver2D::build_dense_grids() {
	// Per flock: when its occupied cells fill a small enough box, a dense
	// array maps every cell of the box to its id (neighbor lookups become
	// one indexed read); sparse flocks (far outliers) keep the hash.
	for (Group &g : groups) {
		g.cells = 0;
	}
	for (uint32_t c = 0; c < cell_total; ++c) {
		Group &g = groups[cell_group[c]];
		if (g.cells == 0) {
			g.min_cx = g.max_cx = cell_cx[c];
			g.min_cy = g.max_cy = cell_cy[c];
		} else {
			g.min_cx = MIN(g.min_cx, cell_cx[c]);
			g.max_cx = MAX(g.max_cx, cell_cx[c]);
			g.min_cy = MIN(g.min_cy, cell_cy[c]);
			g.max_cy = MAX(g.max_cy, cell_cy[c]);
		}
		++g.cells;
	}
	size_t total = 0;
	for (Group &g : groups) {
		g.dense_base = -1;
		if (g.cells == 0) {
			continue;
		}
		const int64_t width = (int64_t)g.max_cx - (int64_t)g.min_cx + 1;
		const int64_t height = (int64_t)g.max_cy - (int64_t)g.min_cy + 1;
		if (width * height > (int64_t)DENSE_FACTOR * (int64_t)g.cells + 256) {
			continue;
		}
		// Pad the box by the two rings so every neighbor lookup is in bounds.
		g.min_cx -= 2;
		g.min_cy -= 2;
		g.dense_width = (uint32_t)width + 4;

		g.dense_base = (int64_t)total;
		total += (size_t)((width + 4) * (height + 4));
	}
	// Empty dense cells refer to the same zero-length run.
	cell_start.push_back(0);
	cell_count.push_back(0);
	dense_cells.assign(total, (int32_t)cell_total);
	for (uint32_t c = 0; c < cell_total; ++c) {
		const Group &g = groups[cell_group[c]];
		if (g.dense_base >= 0) {
			dense_cells[(size_t)g.dense_base + (size_t)(cell_cy[c] - g.min_cy) * g.dense_width + (size_t)(cell_cx[c] - g.min_cx)] = (int32_t)c;
		}
	}
}

void FlockSolver2D::solve_cells(uint32_t first, uint32_t last, Tally &r_tally) {
	int64_t checks = 0;
	int capped = 0;
	int queried = 0;
	const CoincidentDirections &dirs = coincident_directions();

	// The 24 neighbor cells of the cell being queried, in ring order (8-ring
	// then 16-ring): [start, start + count) runs of the sorted members.
	uint32_t ring_start[24];
	uint32_t ring_count[24];
	for (uint32_t c = first; c < last; ++c) {
		const uint32_t group = cell_group[c];
		const Group &g = groups[group];
		if (g.dense_base >= 0) {
			const int32_t *center = dense_cells.data() + (size_t)g.dense_base + (size_t)(cell_cy[c] - g.min_cy) * g.dense_width + (cell_cx[c] - g.min_cx);
			for (int k = 0; k < 24; ++k) {
				const int32_t id = center[(int64_t)RING_DY[k] * g.dense_width + RING_DX[k]];
				ring_start[k] = cell_start[id];
				ring_count[k] = cell_count[id];
			}
		} else {
			for (int k = 0; k < 24; ++k) {
				const int64_t id = find_cell(group, cell_cx[c] + RING_DX[k], cell_cy[c] + RING_DY[k]);
				ring_start[k] = id >= 0 ? cell_start[id] : 0;
				ring_count[k] = id >= 0 ? cell_count[id] : 0;
			}
		}
		// The candidate test runs in float (positions are float already);
		// the sums feed the steering in double below. Plain locals: the
		// compiler keeps them in registers across every candidate.
		const float reach_sq = (float)g.reach_sq;
		const float near_sq = (float)g.neighbor_range_sq;
		const float sep_sq = (float)g.separation_range_sq;
		const float inv_sep = (float)g.inv_separation_range;
		const bool sized = g.sized;
		const float near_range = g.neighbor_range;
		const float sep_range = g.separation_range;
		const float reach_range = MAX(near_range, sep_range);
		const uint32_t cap = g.max_neighbors;
		const float view_cos = g.view_cos;
		const float view_cos2 = g.view_cos2;
		const uint32_t own_start = cell_start[c];
		const uint32_t own_end = own_start + cell_count[c];
		for (uint32_t self = own_start; self < own_end; ++self) {
			if (s_query[self] == 0) {
				continue; // not due: keeps its cached steering (already in its slot)
			}
			++queried;
			const float px = s_x[self];
			const float py = s_y[self];
			const uint32_t ordinal = s_ordinal[self] & MATE_ORDINAL_MASK;
			// Field of view: around the flight heading (a bullet without one
			// sees all around); stacked flockmates are always seen.
			const float self_r = s_r[self];
			const float self_ax = s_ax[self];
			const float self_ay = s_ay[self];
			const float view_hx = s_hx[self];
			const float view_hy = s_hy[self];
			const bool cone = g.view_limited && (s_ordinal[self] & MATE_HEADING_BIT) != 0;
			const bool self_heading = (s_ordinal[self] & MATE_HEADING_BIT) != 0;
			// A stacked bullet's lateral push, spread over -1..1 by the golden
			// ratio of its ordinal: a stack fans out evenly.
			// (signed square: the separation strength takes a square root of
			// the mean push, which turns this back into an evenly spread fan)
			const float fan_unit = 2.0f * (float)((double)ordinal * 0.6180339887498949 - std::floor((double)ordinal * 0.6180339887498949)) - 1.0f;
			const float fan_side = fan_unit * Math::abs(fan_unit);
			uint32_t taken = 0;
			uint32_t near_count = 0;
			uint32_t sep_count = 0;
			int64_t visited = 0;
			uint32_t heading_count = 0;
			float ox = 0.0f, oy = 0.0f, hx = 0.0f, hy = 0.0f, sx = 0.0f, sy = 0.0f, lat = 0.0f, crowd = 0.0f;
			bool full = true;
			// The vector path visits full groups of four only while every
			// lane fits under the cap. Here the neighbor range also decides
			// acceptance, and separation implies acceptance.
#ifdef FLOCK_SIMD
			const bool batchable = self_heading && !cone && sized && near_range >= sep_range && sep_range > 0.0f;
			auto visit_four = [&](uint32_t j, uint32_t end) __attribute__((always_inline)) {
				if (!batchable) {
					return j;
				}
				for (; end - j >= 4 && cap - taken >= 4; j += 4) {
					const Float4 x = load_four<Float4>(&s_x[j]);
					const Float4 y = load_four<Float4>(&s_y[j]);
					const Float4 r = load_four<Float4>(&s_r[j]);
					const Float4 ax = load_four<Float4>(&s_ax[j]);
					const Float4 ay = load_four<Float4>(&s_ay[j]);
					const Float4 heading_x = load_four<Float4>(&s_hx[j]);
					const Float4 heading_y = load_four<Float4>(&s_hy[j]);
					const Uint4 ord = load_four<Uint4>(&s_ordinal[j]);
					const Float4 dx = x - px, dy = y - py, rr = r + self_r;
					const Float4 d2 = dx * dx + dy * dy;
					const Float4 near_p = near_range + rr;
					const auto near_mask = d2 < near_p * near_p;
					const Float4 sep_p = sep_range + rr;
					const auto sep = d2 < sep_p * sep_p;
					const Float4 qx = ax - self_ax, qy = ay - self_ay;
					const Float4 q2 = qx * qx + qy * qy;
					const Float4 inv = inv_sqrt_four(q2);
					const Float4 d = q2 * inv;
					const Float4 raw = 1.0f + (rr - d) * inv_sep;
					const Float4 limited = raw < 2.0f ? raw : 2.0f;
					const Float4 push = limited > 0.0f ? limited : 0.0f;
					const Float4 bearing = (qx * view_hy - qy * view_hx) * inv;
					const Float4 twice = 2.0f * bearing;
					const Float4 top = twice < 1.0f ? twice : 1.0f;
					const Float4 turn = top > -1.0f ? top : -1.0f;
					const auto stacked = sep & ~(q2 > (float)COINCIDENT_SQ);
					const auto off_axis = (bearing > 1e-4f) | (bearing < -1e-4f);
					const Float4 lateral = push * (off_axis ? turn : fan_side);
					const Float4 side = sep ? (stacked ? fan_side : lateral) : 0.0f;
					const Float4 pressure = sep ? push : 0.0f;
					const Float4 mx = near_mask ? dx : 0.0f, my = near_mask ? dy : 0.0f, mhx = near_mask ? heading_x : 0.0f, mhy = near_mask ? heading_y : 0.0f;
					const auto heads = (ord >> 31) & Uint4(near_mask);
					// Reduce in visit order. A coincident pair resets crowd to one,
					// even after an overlap with a stronger push.
					for (unsigned k = 0; k < 4; ++k) {
						ox += mx[k];
						oy += my[k];
						hx += mhx[k];
						hy += mhy[k];
						lat += side[k];
						heading_count += heads[k];
						crowd = stacked[k] ? 1.0f : MAX(crowd, pressure[k]);
						// A true vector comparison lane is all ones (-1).
						taken -= near_mask[k];
						sep_count -= sep[k];
						near_count -= near_mask[k];
					}
					visited += 4;
				}
				return j;
			};
#else
			auto visit_four = [](uint32_t j, uint32_t) { return j; };
#endif
			// The scalar loop handles short runs, tails and other rules.
#define FLOCK_VISIT_RUN(BEGIN, END)                                                                                                                                          \
	do {                                                                                                                                                                     \
		uint32_t j = visit_four((BEGIN), (END));                                                                                                                             \
		if (taken >= cap) {                                                                                                                                                  \
			goto filled;                                                                                                                                                     \
		}                                                                                                                                                                    \
		for (; j < (END); ++j) {                                                                                                                                             \
			++visited;                                                                                                                                                       \
			const float dx = s_x[j] - px;                                                                                                                                    \
			const float dy = s_y[j] - py;                                                                                                                                    \
			const float d2 = dx * dx + dy * dy;                                                                                                                              \
			/* sized: every range grows by the pair's radii (edge gaps) */                                                                                                   \
			const float rr = sized ? self_r + s_r[j] : 0.0f;                                                                                                                 \
			const float reach_p = reach_range + rr;                                                                                                                          \
			const float near_p = near_range + rr;                                                                                                                            \
			const float sep_p = sep_range + rr;                                                                                                                              \
			if ((sized ? d2 < reach_p * reach_p : d2 < reach_sq) && (!cone || d2 <= (float)COINCIDENT_SQ || in_view2d(dx, dy, d2, view_hx, view_hy, view_cos, view_cos2))) { \
				++taken;                                                                                                                                                     \
				if (sized ? d2 < near_p * near_p : d2 < near_sq) {                                                                                                           \
					++near_count;                                                                                                                                            \
					ox += dx;                                                                                                                                                \
					oy += dy;                                                                                                                                                \
					heading_count += s_ordinal[j] >> 31;                                                                                                                     \
					hx += s_hx[j];                                                                                                                                           \
					hy += s_hy[j];                                                                                                                                           \
				}                                                                                                                                                            \
				if (sized ? (sep_range > 0.0f && d2 < sep_p * sep_p) : d2 < sep_sq) {                                                                                        \
					++sep_count;                                                                                                                                             \
					/* lookahead: the offset where both will be (0 = exactly now) */                                                                                         \
					const float qx = s_ax[j] - self_ax;                                                                                                                      \
					const float qy = s_ay[j] - self_ay;                                                                                                                      \
					const float q2 = qx * qx + qy * qy;                                                                                                                      \
					if (q2 > (float)COINCIDENT_SQ) {                                                                                                                         \
						/* the push: 1 - gap / range, gap = d - rr (an overlap pushes                                                                                        \
						   at most twice as hard as touching); parting beyond the range                                                                                      \
						   ahead pushes nothing */                                                                                                                           \
						const float inv_d = inv_sqrt2d(q2);                                                                                                                  \
						const float d = q2 * inv_d;                                                                                                                          \
						/* branch-free: a pair parting beyond the range pushes 0 */                                                                                          \
						const float push = MAX(sized ? MIN(1.0f + (rr - d) * inv_sep, 2.0f) : 1.0f - d * inv_sep, 0.0f);                                                     \
						crowd = MAX(crowd, push); /* crowding: the strongest single push */                                                                                  \
						if (self_heading) {                                                                                                                                  \
							/* a bullet keeps its speed: it steers SIDEWAYS (summed as a                                                                                     \
							   scalar along its own perpendicular), away from the side                                                                                       \
							   the flockmate is on, by the bearing (scale-free,                                                                                              \
							   continuous, mirror-symmetric): the full push once the                                                                                         \
							   flockmate is 30 degrees or more off the heading's line,                                                                                       \
							   proportional closer to it; exactly on the line (a convoy)                                                                                     \
							   the bullet's own fan side breaks the tie */                                                                                                   \
							const float bearing = (qx * view_hy - qy * view_hx) * inv_d;                                                                                     \
							lat += push * (Math::abs(bearing) > 1e-4f ? MAX(-1.0f, MIN(1.0f, 2.0f * bearing)) : fan_side);                                                   \
						} else {                                                                                                                                             \
							sx -= qx * inv_d * push;                                                                                                                         \
							sy -= qy * inv_d * push;                                                                                                                         \
						}                                                                                                                                                    \
					} else if (self_heading) {                                                                                                                               \
						crowd = 1.0f; /* stacked: as crowded as it gets */                                                                                                   \
						/* stacked: the bullet's own fan side (a stack fans out evenly                                                                                       \
						   however its flockmates are sampled) */                                                                                                            \
						lat += fan_side;                                                                                                                                     \
					} else {                                                                                                                                                 \
						crowd = 1.0f;                                                                                                                                        \
						/* stacked without a heading: along the pair's own direction,                                                                                        \
						   opposite for the two */                                                                                                                           \
						const uint32_t other = s_ordinal[j] & MATE_ORDINAL_MASK;                                                                                             \
						const uint32_t pick = mix32(MIN(ordinal, other) * 0x9e3779b1u ^ mix32(MAX(ordinal, other))) & 63u;                                                   \
						const float side = ordinal < other ? 1.0f : -1.0f;                                                                                                   \
						sx += side * dirs.x[pick];                                                                                                                           \
						sy += side * dirs.y[pick];                                                                                                                           \
					}                                                                                                                                                        \
				}                                                                                                                                                            \
				if (taken >= cap) {                                                                                                                                          \
					goto filled;                                                                                                                                             \
				}                                                                                                                                                            \
			}                                                                                                                                                                \
		}                                                                                                                                                                    \
	} while (false)
			// Own cell first, from the next member on, wrapping (skips
			// itself): stacked bullets read different flockmates.
			FLOCK_VISIT_RUN(self + 1, own_end);
			FLOCK_VISIT_RUN(own_start, self);
			{
				// Then the 8-ring and the 16-ring: the starting cell and each
				// cell's starting flockmate rotate with the bullet (the offset
				// is a multiply-shift of a per-bullet hash, no division), so a
				// capped scan has no drift bias.
				const uint64_t spin = mix32(ordinal * 0x9e3779b1u + 0x632be5abu);
				for (int t = 0; t < 24; ++t) {
					const int k = t < 8 ? (int)((ordinal + (uint32_t)t) & 7u) : 8 + (int)((ordinal + (uint32_t)t) & 15u);
					const uint32_t count = ring_count[k];
					if (count == 0) {
						continue;
					}
					const uint32_t start = ring_start[k];
					const uint32_t offset = start + (uint32_t)((spin * (uint64_t)count) >> 32);
					const uint32_t end = start + count;
					FLOCK_VISIT_RUN(offset, end);
					FLOCK_VISIT_RUN(start, offset);
				}
			}
#undef FLOCK_VISIT_RUN
			full = false;
		filled:
			checks += visited;
			// The sideways separation of a bullet with a heading, along its
			// perpendicular (-hy, hx).
			sx -= lat * view_hy;
			sy += lat * view_hx;
			if (full) {
				++capped;
			}

			// Separation strength: the geometric mean of the strongest single
			// push (crowd) and the mean push, along the mean push. A crowd is
			// never diluted to nothing by its count (the mean alone was), a
			// bullet buried in a stack still pushes less than one at its edge
			// (the max alone made a whole stack turn in lockstep), balanced
			// pushes still cancel, and the turn stays continuous.
			const double sum = std::sqrt((double)sx * sx + (double)sy * sy);
			const double sep_scale = (sep_count > 0 && sum > 0.0) ? g.separation * std::sqrt((double)crowd / ((double)sep_count * sum)) : 0.0;
			double vx = sep_scale * (double)sx;
			double vy = sep_scale * (double)sy;
			if (heading_count > 0) {
				const double inv = 1.0 / (double)heading_count;
				vx += g.alignment * (double)hx * inv;
				vy += g.alignment * (double)hy * inv;
			}
			if (near_count > 0) {
				const double inv = g.inv_neighbor_range / (double)near_count;
				vx += g.cohesion * (double)ox * inv;
				vy += g.cohesion * (double)oy * inv;
			}
			const double v2 = vx * vx + vy * vy;
			if (!std::isfinite(v2)) {
				vx = 0.0;
				vy = 0.0;
			} else if (v2 > MAX_STEER * MAX_STEER) {
				const double scale = MAX_STEER / std::sqrt(v2);
				vx *= scale;
				vy *= scale;
			}
			const uint32_t slot = s_slot[self];
			steer[slot] = Vector2((real_t)vx, (real_t)vy);
			// Separation off: no priority over homing.
			crowding[slot] = g.separation > 0.0 ? MIN(crowd, 1.0f) : 0.0f;
			neighbors[slot] = taken;
		}
	}
	r_tally.checks += checks;
	r_tally.capped += capped;
	r_tally.queried += queried;
}

void FlockSolver2D::solve() {
	stats.flocks = (int)groups.size();
	// The cell of a sized flock also covers its largest bullet pair (known
	// only now that every volley is gathered): a 5x5 block still holds
	// every flockmate in range.
	for (Group &g : groups) {
		if (g.sized && g.max_radius > 0.0) {
			const double reach = (double)MAX(g.neighbor_range, g.separation_range) + 2.0 * g.max_radius;
			g.reach_sq = reach * reach;
			g.inv_cell = reach > 0.0 ? 2.0 / reach : 0.0;
		}
	}
	// Cells, and the members beyond 2^30 cells leave (no steering, never a
	// flockmate: saturated coordinates must not pile into one cell).
	uint32_t kept = 0;
	for (uint32_t m = 0; m < (uint32_t)m_slot.size(); ++m) {
		const Group &g = groups[m_group[m]];
		const double fx = (double)m_mate[m].x * g.inv_cell;
		const double fy = (double)m_mate[m].y * g.inv_cell;
		if (!(std::fabs(fx) < CELL_LIMIT && std::fabs(fy) < CELL_LIMIT)) {
			const uint32_t slot = m_slot[m];
			gathered[slot] = 0;
			steer[slot] = Vector2();
			crowding[slot] = 0.0f;
			neighbors[slot] = 0;
			continue;
		}
		if (kept != m) {
			m_slot[kept] = m_slot[m];
			m_group[kept] = m_group[m];
			m_query[kept] = m_query[m];
			m_mate[kept] = m_mate[m];
		}
		m_cell.push_back(cell_for(m_group[m], (int32_t)std::floor(fx), (int32_t)std::floor(fy)));
		++kept;
	}
	m_slot.resize(kept);
	m_group.resize(kept);
	m_query.resize(kept);
	m_mate.resize(kept);
	const uint32_t total = kept;
	stats.grid_members = (int)total;
	if (total == 0) {
		return;
	}

	// Stable counting sort by cell: exact runs, gather order inside a run.
	cell_count.assign(cell_total, 0);
	for (uint32_t m = 0; m < total; ++m) {
		++cell_count[m_cell[m]];
	}
	cell_start.resize(cell_total);
	uint32_t run = 0;
	for (uint32_t c = 0; c < cell_total; ++c) {
		cell_start[c] = run;
		run += cell_count[c];
	}
	s_slot.resize(total);
	s_query.resize(total);
	s_x.resize(total);
	s_y.resize(total);
	s_ax.resize(total);
	s_ay.resize(total);
	s_r.resize(total);
	s_hx.resize(total);
	s_hy.resize(total);
	s_ordinal.resize(total);
	sort_cursor.assign(cell_start.begin(), cell_start.end());
	for (uint32_t m = 0; m < total; ++m) {
		const uint32_t at = sort_cursor[m_cell[m]]++;
		s_slot[at] = m_slot[m];
		s_query[at] = m_query[m];
		s_x[at] = m_mate[m].x;
		s_y[at] = m_mate[m].y;
		s_ax[at] = m_mate[m].ax;
		s_ay[at] = m_mate[m].ay;
		s_r[at] = m_mate[m].r;
		s_hx[at] = m_mate[m].hx;
		s_hy[at] = m_mate[m].hy;
		s_ordinal[at] = m_mate[m].ordinal;
	}
	build_dense_grids();

	std::atomic<int64_t> checks{ 0 };
	std::atomic<int> capped{ 0 };
	std::atomic<int> queried{ 0 };
	// A cell costs its bullets times their flockmates; cells of one piece lie
	// side by side in memory.
	const uint32_t due = (uint32_t)std::count_if(s_query.begin(), s_query.end(), [](uint8_t q) { return q != 0; });
	const uint32_t piece = MAX(1u, (uint32_t)((uint64_t)cell_total * PIECE_MEMBERS / MAX(1u, due)));
	if (parallel == nullptr) {
		parallel = std::make_unique<ParallelWork2D>();
	}
	parallel->run(cell_total, piece, (int)(due / HELPER_MEMBERS), [&](uint32_t first, uint32_t last) {
		Tally tally;
		solve_cells(first, last, tally);
		checks += tally.checks;
		capped += tally.capped;
		queried += tally.queried;
	});
	stats.neighbor_checks = checks.load();
	stats.capped_members = capped.load();
	stats.queried_members = queried.load();
	// Interval flocks: every bullet's steering back into its volley's cache
	// (a bullet outside the grid this pass computes again when it returns).
	for (const CachedVolley &cached : cached_volleys) {
		FlockSteerCache2D *cache = cached.volley->flock_cache.data();
		for (uint32_t i = 0; i < cached.amount; ++i) {
			const uint32_t slot = cached.base + i;
			cache[i].valid = gathered[slot] != 0;
			cache[i].steer = steer[slot];
			cache[i].crowd = crowding[slot];
			cache[i].neighbors = neighbors[slot];
		}
	}
}

#ifdef FLOCK_SIMD
#undef FLOCK_SIMD
#endif
} //namespace BlastBullets2D
