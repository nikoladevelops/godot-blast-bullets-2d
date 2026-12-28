#include "factory/clash_solver2d.hpp"

#include <godot_cpp/core/defs.hpp>
#include <godot_cpp/core/math.hpp>

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

using namespace godot;

namespace BlastBullets2D {

namespace {

// A path of more pieces is tested against everyone instead.
constexpr double MAX_PARTS = 128.0;
constexpr double SHORTEST_PIECE = 16.0; // px
constexpr double NEVER = std::numeric_limits<double>::infinity();

inline uint64_t mix(uint64_t h, uint64_t v) {
	h ^= v + 0x9E3779B97F4A7C15ULL + (h << 6) + (h >> 2);
	return h;
}

inline size_t cell_hash(int64_t x, int64_t y) {
	uint64_t h = (uint64_t)x * 0x9E3779B97F4A7C15ULL ^ (uint64_t)y * 0xC2B2AE3D27D4EB4FULL;
	h ^= h >> 32;
	return (size_t)h;
}

struct Point {
	double x = 0.0;
	double y = 0.0;
	Point() = default;
	Point(double p_x, double p_y) :
			x(p_x), y(p_y) {}
	explicit Point(const Vector2 &v) :
			x(v.x), y(v.y) {}
	Point operator-(const Point &o) const { return Point(x - o.x, y - o.y); }
	Point operator+(const Point &o) const { return Point(x + o.x, y + o.y); }
	Point operator*(double s) const { return Point(x * s, y * s); }
	double dot(const Point &o) const { return x * o.x + y * o.y; }
	double length() const { return std::sqrt(x * x + y * y); }
	Vector2 to_vector() const { return Vector2((real_t)x, (real_t)y); }
};

// When (0..1) a point that starts at `from` and moves by `way` comes within
// `reach` of the origin. NEVER when it does not; it must start outside.
double first_touch(const Point &from, const Point &way, double reach) {
	const double toward = from.dot(way);
	if (toward >= 0.0) {
		return NEVER;
	}
	const double a = way.dot(way);
	const double c = from.dot(from) - reach * reach;
	const double disc = toward * toward - a * c;
	if (!(disc > 0.0)) {
		return NEVER;
	}
	const double t = MAX((-toward - std::sqrt(disc)) / a, 0.0);
	return t <= 1.0 ? t : NEVER;
}

// The same against a segment p0-p1.
double first_touch_segment(const Point &from, const Point &way, const Point &p0, const Point &p1, double reach) {
	double t = MIN(first_touch(from - p0, way, reach), first_touch(from - p1, way, reach));
	const Point along = p1 - p0;
	const double length = along.length();
	if (length > 0.0) {
		// Its two long sides, in the segment's own frame.
		const Point axis = along * (1.0 / length);
		const Point rel = from - p0;
		const double across = rel.x * -axis.y + rel.y * axis.x;
		const double speed = way.x * -axis.y + way.y * axis.x;
		const double side = across >= 0.0 ? reach : -reach;
		if (std::abs(across) >= reach && speed * side < 0.0) {
			const double at = (side - across) / speed;
			const double u = rel.dot(axis) + way.dot(axis) * at;
			if (at <= 1.0 && u >= 0.0 && u <= length) {
				t = MIN(t, MAX(at, 0.0));
			}
		}
	}
	return t;
}

Point closest_on_segment(const Point &p, const Point &p0, const Point &p1) {
	const Point along = p1 - p0;
	const double length_sq = along.dot(along);
	return length_sq > 0.0 ? p0 + along * CLAMP((p - p0).dot(along) / length_sq, 0.0, 1.0) : p0;
}

} // namespace

void ClashSolver2D::begin(int bounce_response, int destroy_response, int max_contacts) {
	bounce_id = bounce_response;
	destroy_id = destroy_response;
	limit = max_contacts;
	full = false;
	groups.clear();
	bodies.clear();
	beams.clear();
	contacts.clear();
	bounces.clear();
	ends.clear();
	touching.clear();
	max_radius = 0.0;
	min_radius = (real_t)Math::INF;
	any_passed = false;
	pairs_tested = 0;
	found = 0;
}

int ClashSolver2D::add_group(const ClashGroup2D &group) {
	groups.push_back(group);
	return (int)groups.size() - 1;
}

void ClashSolver2D::add_body(const ClashBody2D &body) {
	bodies.push_back(body);
	ClashBody2D &b = bodies.back();
	const Vector2 flown = b.at - b.from;
	b.way = flown.x == (real_t)0.0 && flown.y == (real_t)0.0 ? (real_t)0.0 : (real_t)Point(flown).length();
	if (!Math::is_finite(b.way)) {
		b.from = b.at;
		b.way = 0.0;
	}
	max_radius = MAX(max_radius, b.radius);
	min_radius = MIN(min_radius, b.radius);
}

int64_t ClashSolver2D::cell_coord(double v) const {
	// Finite positions only reach here; clamped before the int cast.
	return (int64_t)CLAMP(std::floor(v * inv_cell), -2147483000.0, 2147483000.0);
}

int ClashSolver2D::find_cell(int64_t x, int64_t y) const {
	const size_t mask = table.size() - 1;
	for (size_t i = cell_hash(x, y) & mask; table[i] != 0; i = (i + 1) & mask) {
		const Cell &cell = cells[(size_t)table[i] - 1];
		if (cell.x == x && cell.y == y) {
			return table[i] - 1;
		}
	}
	return -1;
}

int ClashSolver2D::cell_at(int64_t x, int64_t y) {
	const int there = find_cell(x, y);
	if (there >= 0) {
		return there;
	}
	Cell cell;
	cell.x = x;
	cell.y = y;
	cells.push_back(cell);
	const size_t mask = table.size() - 1;
	size_t i = cell_hash(x, y) & mask;
	while (table[i] != 0) {
		i = (i + 1) & mask;
	}
	table[i] = (int)cells.size();
	return (int)cells.size() - 1;
}

int ClashSolver2D::parts_of(const ClashBody2D &body) const {
	return body.way <= piece_length ? 1 : (int)MIN(std::ceil(body.way / piece_length), MAX_PARTS);
}

void ClashSolver2D::lay_out() {
	// Pieces about as long as the largest bullet is wide; longer ones when that
	// made far more pieces than bullets.
	const double wide = (double)max_radius * 2.0;
	const double shortest = MAX(wide, SHORTEST_PIECE);
	double flown = 0.0;
	for (const ClashBody2D &b : bodies) {
		flown += MIN((double)b.way, shortest * MAX_PARTS);
	}
	piece_length = MAX(shortest, flown / ((double)bodies.size() * 3.0 + 4096.0));
	double longest = 0.0;
	pieces.clear();
	distant.clear();
	for (size_t i = 0; i < bodies.size(); ++i) {
		if (bodies[i].way > piece_length * MAX_PARTS) {
			distant.push_back((int)i);
			continue;
		}
		longest = MAX(longest, (double)bodies[i].way);
		const int parts = parts_of(bodies[i]);
		for (int part = 0; part < parts; ++part) {
			pieces.push_back(Piece{ (int)i, part });
		}
	}
	piece_reach = MIN(longest, piece_length) * 0.5;
	inv_cell = 1.0 / MAX(wide + piece_reach * 2.0, 1.0);

	size_t size = 16;
	while (size < pieces.size() * 2) {
		size *= 2;
	}
	table.assign(size, 0);
	cells.clear();
	piece_cells.resize(pieces.size());
	for (size_t i = 0; i < pieces.size(); ++i) {
		const ClashBody2D &b = bodies[(size_t)pieces[i].body];
		Vector2 middle = b.at;
		if (b.way > (real_t)0.0) {
			middle = b.place(((double)pieces[i].part + 0.5) / parts_of(b));
		}
		const int cell = cell_at(cell_coord(middle.x), cell_coord(middle.y));
		++cells[(size_t)cell].count;
		piece_cells[i] = cell;
	}
	int begin = 0;
	for (Cell &cell : cells) {
		cell.begin = begin;
		begin += cell.count;
		cell.count = 0;
	}
	// In the order they were added: the pieces of one group stay together.
	members.resize(pieces.size());
	for (size_t i = 0; i < pieces.size(); ++i) {
		Cell &cell = cells[(size_t)piece_cells[i]];
		members[(size_t)(cell.begin + cell.count++)] = pieces[i];
	}
}

ClashSolver2D::Reactions ClashSolver2D::reactions(int group_a, int group_b) const {
	const ClashGroup2D &a = groups[(size_t)group_a];
	const ClashGroup2D &b = groups[(size_t)group_b];
	Reactions who;
	who.a = a.reacts_to(b.rules.clash_layer, b.volley_id, b.owner_id);
	who.b = b.reacts_to(a.rules.clash_layer, a.volley_id, a.owner_id);
	return who;
}

size_t ClashSolver2D::group_end(size_t from, size_t end) const {
	const int group = bodies[(size_t)members[from].body].group;
	size_t i = from + 1;
	while (i < end && bodies[(size_t)members[i].body].group == group) {
		++i;
	}
	return i;
}

// Two groups are looked at only when one side can react to the other: a dense
// volley that ignores itself costs nothing (20000 bullets at radius_scale 100
// once tested 2e8 pairs per tick for no possible contact).
void ClashSolver2D::meet_groups(size_t a, size_t a_end, size_t b, size_t b_end) {
	const Reactions who = reactions(bodies[(size_t)members[a].body].group, bodies[(size_t)members[b].body].group);
	if (!who.a && !who.b) {
		return;
	}
	for (size_t i = a; i < a_end && !full; ++i) {
		for (size_t j = a == b ? i + 1 : b; j < b_end; ++j) {
			meet(members[i], members[j], who);
		}
	}
}

void ClashSolver2D::meet_bodies() {
	deepest.assign(bodies.size(), ClashContact2D());
	looked_at.assign(bodies.size(), 0);
	beam_best.assign(bodies.size(), ClashContact2D());
	segment = 0;
	lay_out();
	static const int64_t forward[4][2] = { { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 } };
	for (const Cell &cell : cells) {
		if (full) {
			return;
		}
		const size_t end = (size_t)(cell.begin + cell.count);
		for (size_t a = (size_t)cell.begin; a < end;) {
			const size_t a_end = group_end(a, end);
			meet_groups(a, a_end, a, a_end);
			for (size_t b = a_end; b < end;) {
				const size_t b_end = group_end(b, end);
				meet_groups(a, a_end, b, b_end);
				b = b_end;
			}
			a = a_end;
		}
		// The four neighbours ahead: every pair of cells once.
		for (const int64_t *step : forward) {
			const int index = find_cell(cell.x + step[0], cell.y + step[1]);
			if (index < 0) {
				continue;
			}
			const Cell &next = cells[(size_t)index];
			const size_t next_end = (size_t)(next.begin + next.count);
			for (size_t a = (size_t)cell.begin; a < end;) {
				const size_t a_end = group_end(a, end);
				for (size_t b = (size_t)next.begin; b < next_end;) {
					const size_t b_end = group_end(b, next_end);
					meet_groups(a, a_end, b, b_end);
					b = b_end;
				}
				a = a_end;
			}
		}
	}
	// Those that flew too far, one by one. Part -1 stands for the whole path.
	for (size_t k = 0; k < distant.size() && !full; ++k) {
		const Piece whole{ distant[k], -1 };
		const auto against = [&](int other) {
			const Reactions who = reactions(bodies[(size_t)whole.body].group, bodies[(size_t)other].group);
			if (who.a || who.b) {
				meet(whole, Piece{ other, -1 }, who);
			}
		};
		for (int i = 0; i < (int)bodies.size(); ++i) {
			if (!(bodies[(size_t)i].way > piece_length * MAX_PARTS)) {
				against(i);
			}
		}
		for (size_t m = k + 1; m < distant.size(); ++m) {
			against(distant[m]);
		}
	}
}

_ALWAYS_INLINE_ void ClashSolver2D::meet(const Piece &pa, const Piece &pb, Reactions who) {
	const ClashBody2D &a = bodies[(size_t)pa.body];
	const ClashBody2D &b = bodies[(size_t)pb.body];
	++pairs_tested;
	const real_t x = a.at.x - b.at.x;
	const real_t y = a.at.y - b.at.y;
	const real_t reach = a.radius + b.radius;
	const real_t far = reach + a.way + b.way;
	const real_t dist_sq = x * x + y * y;
	if (!(dist_sq < far * far)) {
		return;
	}
	meet_close(pa, pb, who, dist_sq < reach * reach);
}

_NO_INLINE_ void ClashSolver2D::meet_close(const Piece &pa, const Piece &pb, Reactions who, bool overlap_now) {
	if (pa.body == pb.body) {
		return; // two pieces of one path
	}
	const ClashBody2D &a = bodies[(size_t)pa.body];
	const ClashBody2D &b = bodies[(size_t)pb.body];
	// Is this the pair of pieces the two are in at `t`?
	const auto in_piece = [this](const Piece &p, const ClashBody2D &body, double t) {
		const int parts = parts_of(body);
		return p.part < 0 || p.part == MIN((int)(t * parts), parts - 1);
	};
	const Point start = Point(a.from) - Point(b.from);
	const Point end = Point(a.at) - Point(b.at);
	const Point way = end - start;
	const double reach = (double)a.radius + (double)b.radius;
	const bool overlapped = start.dot(start) < reach * reach;
	double t = 1.0;
	if (!overlap_now) {
		if (overlapped) {
			// On each other when the tick began. What one spawner fired together
			// starts that way: no clash.
			const ClashGroup2D &ga = groups[(size_t)a.group];
			const ClashGroup2D &gb = groups[(size_t)b.group];
			if (a.group == b.group || (ga.owner_id != 0 && ga.owner_id == gb.owner_id)) {
				return;
			}
			t = 0.0;
		} else {
			t = first_touch(start, way, reach);
		}
	}
	if (t == NEVER || !in_piece(pa, a, t) || !in_piece(pb, b, t)) {
		return;
	}
	// Both sides of a pair or none.
	if (full || (limit > 0 && found > limit - 2)) {
		full = true;
		return;
	}
	const uint64_t pair = pair_key(a, b);
	const bool fresh = !known.contains(pair);
	if (!overlap_now && overlapped && !fresh) {
		return; // it was told then, and they have parted
	}
	if (overlap_now && fresh && !overlapped && end.dot(way) > 0.0) {
		// Past each other already: they met on the way in.
		t = first_touch(start, way, reach);
		t = t == NEVER ? 1.0 : t;
	}

	ClashContact2D c;
	c.pair = pair;
	c.t = t;
	c.passed = t < 1.0;
	c.fresh = fresh;
	Vector2 normal(1, 0);
	double dist = 0.0;
	if (!c.passed) {
		const Vector2 d = a.at - b.at;
		const real_t length = Math::sqrt(d.x * d.x + d.y * d.y);
		dist = length;
		if (length > (real_t)0.0001) {
			normal = d / length;
		}
	} else {
		const Point d = start + way * t;
		dist = d.length();
		if (dist > 0.0001) {
			normal = (d * (1.0 / dist)).to_vector();
		}
	}
	c.push = (real_t)(MAX(reach - dist, 0.0) * 0.5);
	// Parting from the start: nothing to bounce off.
	const bool parting = c.passed && overlapped && start.dot(way) >= 0.0;
	const auto side = [&](const Piece &self, const ClashBody2D &body, const Piece &other, const ClashBody2D &other_body, const Vector2 &away) {
		if (parting && groups[(size_t)body.group].rules.response == bounce_id) {
			return;
		}
		c.self = self.body;
		c.other = other.body;
		c.normal = away;
		c.place = body.place(t);
		c.point = other_body.place(t) + away * other_body.radius;
		add(c);
	};
	if (who.a) {
		side(pa, a, pb, b, normal);
	}
	if (who.b) {
		side(pb, b, pa, a, -normal);
	}
}

// A pair's identity across sweeps, the same whichever side came first; both
// lives included, so a reused volley never inherits a contact.
uint64_t ClashSolver2D::pair_key(const ClashBody2D &a, const ClashBody2D &b) const {
	const ClashGroup2D &ga = groups[(size_t)a.group];
	const ClashGroup2D &gb = groups[(size_t)b.group];
	const bool a_first = ga.volley_id < gb.volley_id || (ga.volley_id == gb.volley_id && a.bullet < b.bullet);
	const ClashGroup2D &lo = a_first ? ga : gb;
	const ClashGroup2D &hi = a_first ? gb : ga;
	const uint64_t key = mix(mix(mix(mix(0, lo.volley_id), lo.life), (uint64_t)(a_first ? a.bullet : b.bullet)), hi.volley_id);
	return mix(mix(key, hi.life), (uint64_t)(a_first ? b.bullet : a.bullet));
}

// Fresh ones are kept for the signals and Destroy; of those at the end of the
// tick a Bounce bullet also keeps its deepest.
void ClashSolver2D::add(const ClashContact2D &c) {
	++found;
	any_passed = any_passed || c.passed;
	if (c.fresh || c.passed) {
		contacts.push_back(c); // settle() finds out whether it came about
	} else {
		touching.insert(c.pair);
	}
	if (!c.passed && group_of(c.self).rules.response == bounce_id) {
		ClashContact2D &best = deepest[(size_t)c.self];
		if (best.self < 0 || best.push < c.push) {
			best = c;
		}
	}
}

void ClashSolver2D::begin_beam(const ClashBeam2D &beam) {
	beams.push_back(beam);
	group_reacts.resize(groups.size());
	for (size_t g = 0; g < groups.size(); ++g) {
		group_reacts[g] = groups[g].reacts_to(beam.clash_layer, beam.laser_id, beam.owner_id) ? 1 : 0;
	}
	beam_touched.clear();
}

void ClashSolver2D::meet_segment(const Vector2 &p0, const Vector2 &p1, double since, double until) {
	if (!p0.is_finite() || !p1.is_finite()) {
		return;
	}
	++segment;
	const double grow = (double)beams.back().half + (double)max_radius + piece_reach;
	const int64_t x0 = cell_coord(MIN(p0.x, p1.x) - grow);
	const int64_t x1 = cell_coord(MAX(p0.x, p1.x) + grow);
	const int64_t y0 = cell_coord(MIN(p0.y, p1.y) - grow);
	const int64_t y1 = cell_coord(MAX(p0.y, p1.y) + grow);
	if ((double)(x1 - x0 + 1) * (double)(y1 - y0 + 1) > (double)bodies.size()) {
		for (int i = 0; i < (int)bodies.size(); ++i) {
			meet_beam(i, p0, p1, since, until); // a long beam over a sparse field
		}
		return;
	}
	for (int64_t y = y0; y <= y1; ++y) {
		for (int64_t x = x0; x <= x1; ++x) {
			const int index = find_cell(x, y);
			if (index < 0) {
				continue;
			}
			const Cell &cell = cells[(size_t)index];
			for (int k = cell.begin; k < cell.begin + cell.count; ++k) {
				const int body = members[(size_t)k].body;
				if (looked_at[(size_t)body] != segment) {
					looked_at[(size_t)body] = segment;
					meet_beam(body, p0, p1, since, until);
				}
			}
		}
	}
	for (const int body : distant) {
		meet_beam(body, p0, p1, since, until);
	}
}

void ClashSolver2D::meet_beam(int index, const Vector2 &p0, const Vector2 &p1, double since, double until) {
	const ClashBody2D &body = bodies[(size_t)index];
	++pairs_tested;
	if (group_reacts[(size_t)body.group] == 0) {
		return;
	}
	const ClashBeam2D &beam = beams.back();
	const Point a(p0);
	const Point b(p1);
	const double reach = (double)beam.half + (double)body.radius;
	const Point to(body.place(until));
	const Point away = to - closest_on_segment(to, a, b);
	const double dist = away.length();
	const bool overlap_now = dist < reach;
	if (!overlap_now && !((double)body.way > 0.0 && dist < reach + (double)body.way)) {
		return;
	}
	const uint64_t pair = [&] {
		const ClashGroup2D &g = groups[(size_t)body.group];
		const uint64_t key = mix(mix(mix(mix(0, g.volley_id), g.life), (uint64_t)body.bullet), beam.laser_id);
		return mix(mix(key, beam.life), (uint64_t)beam.beam + 0x51ED270B27ULL);
	}();
	const bool fresh = !known.contains(pair);
	double t = until;
	if ((double)body.way > 0.0) {
		const Point from(body.place(since));
		const Point way = to - from;
		const Point apart = from - closest_on_segment(from, a, b);
		const bool overlapped = apart.length() < reach;
		if (!overlap_now) {
			if (overlapped && since <= 0.0) {
				const ClashGroup2D &g = groups[(size_t)body.group];
				if (!fresh || (g.owner_id != 0 && g.owner_id == beam.owner_id)) {
					return;
				}
			}
			const double at = overlapped ? 0.0 : first_touch_segment(from, way, a, b, reach);
			if (at == NEVER) {
				return;
			}
			t = since + (until - since) * at;
		} else if (fresh && !overlapped && away.dot(way) > 0.0) {
			// Across it already: they met on the way in.
			const double at = first_touch_segment(from, way, a, b, reach);
			t = at == NEVER ? until : since + (until - since) * at;
		}
	}
	ClashContact2D &best = beam_best[(size_t)index];
	if (best.self >= 0) {
		if (best.t <= t) {
			return;
		}
	} else {
		beam_touched.push_back(index);
	}
	const Point at(body.place(t));
	const Point on = closest_on_segment(at, a, b);
	const Point d = at - on;
	const double length = d.length();
	best.self = index;
	best.beam = (int)beams.size() - 1;
	best.t = t;
	best.pair = pair;
	best.passed = t < 1.0;
	best.fresh = fresh;
	best.place = body.place(t);
	best.point = on.to_vector();
	best.push = (real_t)MAX(reach - length, 0.0);
	if (length > 0.0001) {
		best.normal = (d * (1.0 / length)).to_vector();
	} else {
		const Vector2 along = p1 - p0;
		best.normal = along.length_squared() > (real_t)0.0 ? Vector2(-along.y, along.x).normalized() : Vector2(1, 0);
	}
}

void ClashSolver2D::end_beam() {
	for (const int body : beam_touched) {
		add(beam_best[(size_t)body]);
		beam_best[(size_t)body] = ClashContact2D();
	}
}

void ClashSolver2D::settle() {
	std::sort(contacts.begin(), contacts.end(), [](const ClashContact2D &a, const ClashContact2D &b) {
		if (a.t != b.t) {
			return a.t < b.t;
		}
		if (a.self != b.self) {
			return a.self < b.self;
		}
		return a.other != b.other ? a.other < b.other : a.beam < b.beam;
	});
	over.assign(any_passed ? bodies.size() : 0, NEVER);
	if (any_passed) {
		size_t kept = 0;
		for (const ClashContact2D &c : contacts) {
			double &self_over = over[(size_t)c.self];
			if (self_over < c.t || (c.other >= 0 && over[(size_t)c.other] < c.t)) {
				continue; // one of them never got there
			}
			touching.insert(c.pair);
			const int response = group_of(c.self).rules.response;
			if (response == bounce_id) {
				if (c.passed && self_over > c.t) {
					self_over = c.t;
					bounces.push_back(c);
				}
			} else if (response == destroy_id && c.fresh && --bodies[(size_t)c.self].hits_left <= 0 && self_over > c.t) {
				self_over = c.t;
				if (c.passed) {
					ends.push_back(c);
				}
			}
			if (c.fresh) {
				contacts[kept++] = c;
			}
		}
		contacts.resize(kept);
	} else {
		for (const ClashContact2D &c : contacts) {
			touching.insert(c.pair);
		}
	}
	known.swap(touching);
	for (size_t i = 0; i < deepest.size(); ++i) {
		const ClashContact2D &c = deepest[i];
		if (c.self >= 0 && (!any_passed || (over[i] >= 1.0 && (c.other < 0 || over[(size_t)c.other] >= 1.0)))) {
			bounces.push_back(c);
		}
	}
}

} // namespace BlastBullets2D
