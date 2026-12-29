#include "zone/zone_shape2d.hpp"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <initializer_list>

using namespace godot;

namespace BlastBullets2D {

namespace {

using Point = ZoneShape2D::Point;

// The share of the way p + t * d (t in 0..1) at which |p + t * d| crosses
// `radius` inward (`entering`) or outward, -1 when it does not.
double cross_circle(const Point &p, const Point &d, double radius, bool entering) {
	const double a = d.x * d.x + d.y * d.y;
	if (!(a > 0.0)) {
		return -1.0;
	}
	const double b = p.x * d.x + p.y * d.y;
	const double c = p.x * p.x + p.y * p.y - radius * radius;
	const double disc = b * b - a * c;
	if (!(disc >= 0.0)) {
		return -1.0;
	}
	const double t = (entering ? -b - std::sqrt(disc) : -b + std::sqrt(disc)) / a;
	return t >= 0.0 && t <= 1.0 ? t : -1.0;
}

// The same for the box |x| <= half_x, |y| <= half_y, entered from outside.
double enter_box(const Point &p, const Point &d, double half_x, double half_y) {
	double first = 0.0;
	double last = 1.0;
	for (const auto &axis : { std::initializer_list<double>{ p.x, d.x, half_x }, std::initializer_list<double>{ p.y, d.y, half_y } }) {
		const double at = axis.begin()[0];
		const double step = axis.begin()[1];
		const double half = axis.begin()[2];
		if (step == 0.0) {
			if (std::abs(at) > half) {
				return -1.0;
			}
			continue;
		}
		const double a = (-half - at) / step;
		const double b = (half - at) / step;
		first = std::max(first, std::min(a, b));
		last = std::min(last, std::max(a, b));
	}
	return first <= last ? first : -1.0;
}

double sooner(double a, double b) {
	return a < 0.0 ? b : (b < 0.0 ? a : std::min(a, b));
}

} // namespace

double ZoneShape2D::Point::length() const {
	return std::hypot(x, y);
}

bool ZoneShape2D::place(const Transform2D &transform) {
	const double scale_x = std::hypot((double)transform.columns[0].x, (double)transform.columns[0].y);
	const double scale_y = std::hypot((double)transform.columns[1].x, (double)transform.columns[1].y);
	center_x = transform.columns[2].x;
	center_y = transform.columns[2].y;
	cos_angle = scale_x > 0.0 ? transform.columns[0].x / scale_x : 1.0;
	sin_angle = scale_x > 0.0 ? transform.columns[0].y / scale_x : 0.0;
	cos_arc = is_arc() ? std::cos(half_arc) : -1.0;
	sin_arc = is_arc() ? std::sin(half_arc) : 0.0;
	const double scale = std::max(scale_x, scale_y);
	radius *= scale;
	inner_radius *= scale;
	half_x *= scale_x;
	half_y *= scale_y;
	// Every corner stays a float32 position.
	return std::abs(center_x) + reach() < FLT_MAX && std::abs(center_y) + reach() < FLT_MAX;
}

Point ZoneShape2D::to_local(double x, double y) const {
	x -= center_x;
	y -= center_y;
	return Point{ x * cos_angle + y * sin_angle, y * cos_angle - x * sin_angle };
}

Vector2 ZoneShape2D::to_global(const Point &point) const {
	return Vector2((real_t)(center_x + point.x * cos_angle - point.y * sin_angle), (real_t)(center_y + point.x * sin_angle + point.y * cos_angle));
}

Point ZoneShape2D::turn_to_local(const Vector2 &direction) const {
	return Point{ (double)direction.x * cos_angle + (double)direction.y * sin_angle, (double)direction.y * cos_angle - (double)direction.x * sin_angle };
}

Vector2 ZoneShape2D::turn_to_global(const Point &direction) const {
	return Vector2((real_t)(direction.x * cos_angle - direction.y * sin_angle), (real_t)(direction.x * sin_angle + direction.y * cos_angle));
}

double ZoneShape2D::reach() const {
	return circle ? radius : std::hypot(half_x, half_y);
}

double ZoneShape2D::thickness() const {
	if (!circle) {
		return std::min(half_x, half_y) * 2.0;
	}
	const double depth = radius - inner_radius;
	return is_arc() ? std::min(depth, 2.0 * radius * (half_arc < 1.5707963267948966 ? sin_arc : 1.0)) : depth;
}

bool ZoneShape2D::touches(const Point &p, double r) const {
	return side_of(p, r) == SIDE_INSIDE;
}

ZoneShape2D::Side ZoneShape2D::side_of(const Point &p, double r) const {
	if (is_arc()) {
		return arc_nearest(p).distance <= r ? SIDE_INSIDE : (p.length() < inner_radius ? SIDE_HOLE : SIDE_OUTSIDE);
	}
	if (circle) {
		const double distance = p.length();
		return distance > radius + r ? SIDE_OUTSIDE : (distance < inner_radius - r ? SIDE_HOLE : SIDE_INSIDE);
	}
	const double x = std::max(std::abs(p.x) - half_x, 0.0);
	const double y = std::max(std::abs(p.y) - half_y, 0.0);
	return x * x + y * y > r * r ? SIDE_OUTSIDE : SIDE_INSIDE;
}

ZoneShape2D::Side ZoneShape2D::met_side(const Point &met, Side start) const {
	if (!is_arc() || start == SIDE_INSIDE) {
		return start;
	}
	// A point pressed against the hollow side stands on it but for what a
	// float32 place is rounded by.
	const double rounding = 5e-7 * (std::abs(center_x) + std::abs(center_y) + radius);
	return met.length() <= inner_radius + rounding ? SIDE_HOLE : SIDE_OUTSIDE;
}

double ZoneShape2D::first_touch(const Point &from, const Point &to, double r) const {
	const Side side = side_of(from, r);
	if (side == SIDE_INSIDE) {
		return 0.0;
	}
	const Point way{ to.x - from.x, to.y - from.y };
	if (is_arc()) {
		return arc_first_touch(from, way, r);
	}
	if (circle) {
		return side == SIDE_HOLE ? cross_circle(from, way, inner_radius - r, false) : cross_circle(from, way, radius + r, true);
	}
	// A box whose corners a disc rounds: two boxes and four corner circles.
	double t = sooner(enter_box(from, way, half_x + r, half_y), enter_box(from, way, half_x, half_y + r));
	if (r > 0.0) {
		for (const double x : { -half_x, half_x }) {
			for (const double y : { -half_y, half_y }) {
				t = sooner(t, cross_circle(Point{ from.x - x, from.y - y }, way, r, true));
			}
		}
	}
	return t;
}

// ---- Arcs -------------------------------------------------------------------
// The area is the same on both sides of the x axis, so a point is measured
// with |y|: it is either within the angle, where only its distance from the
// center counts, or past it, where the straight end of the arc is nearest.

// On the edge the distance is rounding: `away` is never read from p - place
// there, it is the way the edge faces.
ZoneShape2D::Nearest ZoneShape2D::arc_nearest(const Point &p) const {
	const double from_center = p.length();
	if (p.x >= from_center * cos_arc) {
		const double kept = std::clamp(from_center, inner_radius, radius);
		const Point out = from_center > 0.0 ? Point{ p.x / from_center, p.y / from_center } : Point{ 1.0, 0.0 };
		const Point place{ out.x * kept, out.y * kept };
		return from_center < kept ? Nearest{ place, Point{ -out.x, -out.y }, kept - from_center } : Nearest{ place, out, from_center - kept };
	}
	const double side = p.y < 0.0 ? -1.0 : 1.0;
	const Point end{ cos_arc, sin_arc * side };
	const double along = p.x * end.x + p.y * end.y;
	const double kept = std::clamp(along, inner_radius, radius);
	const Point place{ end.x * kept, end.y * kept };
	const Point faces{ -sin_arc, cos_arc * side };
	if (along == kept) { // beside the straight end
		return Nearest{ place, faces, std::max(p.x * faces.x + p.y * faces.y, 0.0) };
	}
	const Point way{ p.x - place.x, p.y - place.y };
	const double distance = way.length();
	return Nearest{ place, distance > 0.0 ? Point{ way.x / distance, way.y / distance } : faces, distance };
}

double ZoneShape2D::arc_first_touch(const Point &from, const Point &way, double r) const {
	double first = -1.0;
	// The round sides, where they are met within the angle.
	for (const bool outer : { true, false }) {
		if (!outer && inner_radius <= r) {
			continue; // no room for it in the hollow side
		}
		const double t = outer ? cross_circle(from, way, radius + r, true) : cross_circle(from, way, inner_radius - r, false);
		if (t >= 0.0) {
			const Point at{ from.x + way.x * t, from.y + way.y * t };
			if (at.x >= at.length() * cos_arc) {
				first = sooner(first, t);
			}
		}
	}
	// The two straight ends, rounded by the disc.
	const double middle = (inner_radius + radius) * 0.5;
	const double half = (radius - inner_radius) * 0.5;
	for (const double side : { -1.0, 1.0 }) {
		const Point u{ cos_arc, sin_arc * side };
		const Point start{ from.x * u.x + from.y * u.y - middle, from.y * u.x - from.x * u.y };
		const Point step{ way.x * u.x + way.y * u.y, way.y * u.x - way.x * u.y };
		first = sooner(first, enter_box(start, step, half, r));
		if (r > 0.0) {
			first = sooner(first, cross_circle(Point{ start.x - half, start.y }, step, r, true));
			first = sooner(first, cross_circle(Point{ start.x + half, start.y }, step, r, true));
		}
	}
	return first;
}

double ZoneShape2D::arc_gap_place(double r) const {
	// (-place, 0), measured from an end of the arc: its inner corner, its
	// straight line or its outer corner is the nearest to it.
	const double cos_gap = -cos_arc;
	auto off_corner = [&](double at) { return at * cos_gap + std::sqrt(std::max(r * r - at * at * sin_arc * sin_arc, 0.0)); };
	const double inner = off_corner(inner_radius);
	if (inner * cos_gap <= inner_radius) {
		return std::max(inner, 0.0);
	}
	const double line = sin_arc > 0.0 ? r / sin_arc : radius * 2.0 + r;
	return line * cos_gap <= radius ? line : off_corner(radius);
}

ZoneShape2D::WayOut ZoneShape2D::arc_way_out(const Point &p, double r, Side side) const {
	const Nearest nearest = arc_nearest(p);
	const double distance = p.length();
	const Point out = distance > 0.0 ? Point{ p.x / distance, p.y / distance } : Point{ 1.0, 0.0 };
	const bool has_hole = inner_radius > r;
	WayOut best;
	best.depth = -1.0;
	// Only what leads out of the whole area is a way out: past one end of the
	// arc the other one may be waiting.
	const double hair = 1e-9 * (1.0 + radius);
	const bool is_point = r <= hair; // no farther from the edge than from the inside: it is looked at a hair farther out
	auto offer = [&](const Point &normal, double depth, double leverage = 1.0) {
		depth = std::max(depth, 0.0);
		if (best.depth >= 0.0 && best.depth <= depth) {
			return;
		}
		const double way = is_point ? depth + hair : depth;
		if (arc_nearest(Point{ p.x + normal.x * way, p.y + normal.y * way }).distance >= (is_point ? hair * 0.5 : r - hair)) {
			best = WayOut{ normal, depth, leverage };
		}
	};
	if (nearest.distance > 0.0) { // its center is not in the area: straight away from it
		offer(nearest.away, r - nearest.distance);
	} else if (side != SIDE_HOLE) {
		for (const double end : { -1.0, 1.0 }) {
			const Point normal{ -sin_arc, cos_arc * end };
			offer(normal, r - (p.x * normal.x + p.y * normal.y));
		}
	}
	if (has_hole && side != SIDE_OUTSIDE) {
		offer(Point{ -out.x, -out.y }, distance - (inner_radius - r));
	}
	if (r > 0.0) { // squeezed out between the two ends of the arc
		const Point place{ -arc_gap_place(r), 0.0 };
		const Point way{ place.x - p.x, place.y - p.y };
		const double depth = way.length();
		offer(depth > 0.0 ? Point{ way.x / depth, way.y / depth } : Point{ -1.0, 0.0 }, depth, r / std::max(std::abs(arc_nearest(place).place.y), r * 0.001));
	}
	if (side != SIDE_HOLE || best.depth < 0.0) {
		offer(out, radius + r - distance);
	}
	return best;
}

ZoneShape2D::WayOut ZoneShape2D::way_out(const Point &p, double r, Side side) const {
	if (is_arc()) {
		return arc_way_out(p, r, side);
	}
	if (circle) {
		const double distance = p.length();
		const Point out = distance > 0.0 ? Point{ p.x / distance, p.y / distance } : Point{ 0.0, -1.0 };
		const WayOut outward{ out, std::max(radius + r - distance, 0.0) };
		const WayOut inward{ Point{ -out.x, -out.y }, std::max(distance - (inner_radius - r), 0.0) };
		const bool has_hole = inner_radius > r;
		return side == SIDE_HOLE || (side == SIDE_INSIDE && has_hole && inward.depth < outward.depth) ? inward : outward;
	}
	const double x = std::abs(p.x) - half_x;
	const double y = std::abs(p.y) - half_y;
	const double sign_x = p.x < 0.0 ? -1.0 : 1.0;
	const double sign_y = p.y < 0.0 ? -1.0 : 1.0;
	if (x > 0.0 && y > 0.0) { // off a corner
		const double distance = std::hypot(x, y);
		return WayOut{ Point{ sign_x * x / distance, sign_y * y / distance }, std::max(r - distance, 0.0) };
	}
	return x > y ? WayOut{ Point{ sign_x, 0.0 }, std::max(r - x, 0.0) } : WayOut{ Point{ 0.0, sign_y }, std::max(r - y, 0.0) };
}

} // namespace BlastBullets2D
