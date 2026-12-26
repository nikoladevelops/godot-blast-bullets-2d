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

bool ZoneShape2D::touches(const Point &p, double r) const {
	return side_of(p, r) == SIDE_INSIDE;
}

ZoneShape2D::Side ZoneShape2D::side_of(const Point &p, double r) const {
	if (circle) {
		const double distance = p.length();
		return distance > radius + r ? SIDE_OUTSIDE : (distance < inner_radius - r ? SIDE_HOLE : SIDE_INSIDE);
	}
	const double x = std::max(std::abs(p.x) - half_x, 0.0);
	const double y = std::max(std::abs(p.y) - half_y, 0.0);
	return x * x + y * y > r * r ? SIDE_OUTSIDE : SIDE_INSIDE;
}

double ZoneShape2D::first_touch(const Point &from, const Point &to, double r) const {
	const Side side = side_of(from, r);
	if (side == SIDE_INSIDE) {
		return 0.0;
	}
	const Point way{ to.x - from.x, to.y - from.y };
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

ZoneShape2D::WayOut ZoneShape2D::way_out(const Point &p, double r, Side side) const {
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
