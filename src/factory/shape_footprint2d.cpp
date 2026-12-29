#include "factory/shape_footprint2d.hpp"

#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/variant.hpp>

#include <algorithm>
#include <cmath>
#include <cstring>

using namespace godot;

namespace BlastBullets2D {

void ShapeFootprint2D::add(const Transform2D &at, const Vector2 &point) {
	const Vector2 p = at.xform(point);
	points.push_back({ (double)p.x, (double)p.y });
}

void ShapeFootprint2D::add_box(const Transform2D &at, const Vector2 &half) {
	add(at, Vector2(-half.x, -half.y));
	add(at, Vector2(half.x, -half.y));
	add(at, Vector2(half.x, half.y));
	add(at, Vector2(-half.x, half.y));
}

void ShapeFootprint2D::set_round(const Transform2D &at, double radius) {
	// How far a circle reaches along each axis once scaled and skewed.
	round_x = std::fabs(radius) * std::hypot((double)at.columns[0].x, (double)at.columns[1].x);
	round_y = std::fabs(radius) * std::hypot((double)at.columns[0].y, (double)at.columns[1].y);
}

bool ShapeFootprint2D::is_convex() const {
	// Every corner turns the same way and x runs back and forth only once (a
	// star drawn in one line turns one way too, but winds twice).
	const int n = (int)points.size();
	int turn = 0;
	int run = 0;
	int first_run = 0;
	int flips = 0;
	for (int i = 0; i < n; ++i) {
		const Point &a = points[i];
		const Point &b = points[(i + 1) % n];
		const Point &c = points[(i + 2) % n];
		const double cross = (b.x - a.x) * (c.y - b.y) - (b.y - a.y) * (c.x - b.x);
		const int side = cross > 0.0 ? 1 : (cross < 0.0 ? -1 : 0);
		if (side != 0) {
			if (turn != 0 && side != turn) {
				return false;
			}
			turn = side;
		}
		const int step = b.x > a.x ? 1 : (b.x < a.x ? -1 : 0);
		if (step != 0) {
			if (run == 0) {
				first_run = step;
			} else if (step != run) {
				++flips;
			}
			run = step;
		}
	}
	flips += run != first_run ? 1 : 0;
	return flips <= 2;
}

int ShapeFootprint2D::read(PhysicsServer2D *server, const RID &rid, bool is_area, int index, const Transform2D &object) {
	kind = KIND_ANYWHERE;
	points.clear();
	round_x = 0.0;
	round_y = 0.0;
	const RID shape = is_area ? server->area_get_shape(rid, index) : server->body_get_shape(rid, index);
	if (!shape.is_valid()) {
		return 0;
	}
	const Transform2D at = object * (is_area ? server->area_get_shape_transform(rid, index) : server->body_get_shape_transform(rid, index));
	if (!at.is_finite()) {
		return 0;
	}
	const Variant data = server->shape_get_data(shape);
	const Variant::Type type = data.get_type();
	Kind found = KIND_CONVEX;
	// Godot tests a skewed rectangle or capsule along the wrong axes and also
	// reports what is only inside its box: there the box is what counts.
	const Vector2 &u = at.columns[0];
	const Vector2 &v = at.columns[1];
	const bool skewed = std::fabs((double)u.x * v.x + (double)u.y * v.y) > 1.0e-4 * std::hypot((double)u.x, (double)u.y) * std::hypot((double)v.x, (double)v.y);
	switch (server->shape_get_type(shape)) {
		case PhysicsServer2D::SHAPE_CIRCLE: {
			if (type != Variant::FLOAT && type != Variant::INT) {
				return 0;
			}
			add(at, Vector2());
			set_round(at, (double)data);
		} break;
		case PhysicsServer2D::SHAPE_RECTANGLE: {
			if (type != Variant::VECTOR2) {
				return 0;
			}
			add_box(at, data);
			found = skewed ? KIND_CLOUD : KIND_CONVEX;
		} break;
		case PhysicsServer2D::SHAPE_CAPSULE: {
			if (type != Variant::VECTOR2) {
				return 0;
			}
			// get_data gives (height, radius), set_data reads (radius, height);
			// the height is never under two radii, so the larger one is it.
			const Vector2 size = data;
			const real_t radius = Math::min(size.x, size.y);
			if (skewed) {
				add_box(at, Vector2(radius, Math::max(size.x, size.y) * (real_t)0.5));
				found = KIND_CLOUD;
				break;
			}
			const real_t half = Math::max(Math::max(size.x, size.y) * (real_t)0.5 - radius, (real_t)0.0);
			add(at, Vector2(0.0, -half));
			add(at, Vector2(0.0, half));
			set_round(at, radius);
		} break;
		case PhysicsServer2D::SHAPE_SEGMENT: {
			if (type != Variant::RECT2) {
				return 0;
			}
			const Rect2 ends = data; // (a, b), not (a, size)
			add(at, ends.position);
			add(at, ends.size);
		} break;
		case PhysicsServer2D::SHAPE_SEPARATION_RAY: {
			if (type != Variant::DICTIONARY) {
				return 0;
			}
			add(at, Vector2());
			add(at, Vector2(0.0, (real_t)((Dictionary)data).get("length", 0.0)));
		} break;
		case PhysicsServer2D::SHAPE_CONVEX_POLYGON:
		case PhysicsServer2D::SHAPE_CONCAVE_POLYGON: {
			if (type != Variant::PACKED_VECTOR2_ARRAY) {
				return 0;
			}
			const PackedVector2Array local = data;
			const Vector2 *from = local.ptr();
			for (int64_t i = 0; i < local.size(); ++i) {
				add(at, from[i]);
			}
			if (server->shape_get_type(shape) == PhysicsServer2D::SHAPE_CONCAVE_POLYGON) {
				found = KIND_SEGMENTS;
			} else if (!is_convex()) {
				found = KIND_CLOUD;
			}
		} break;
		case PhysicsServer2D::SHAPE_WORLD_BOUNDARY: {
			if (type != Variant::ARRAY || ((Array)data).size() != 2) {
				return 0;
			}
			const Array plane = data; // [normal, distance]
			const Vector2 local_normal = plane[0];
			const Vector2 n = at.basis_xform(local_normal);
			const double length = std::hypot((double)n.x, (double)n.y);
			if (!(length > 0.0) || !std::isfinite(length)) {
				return 0;
			}
			normal = { (double)n.x / length, (double)n.y / length };
			add(at, local_normal * (real_t)plane[1]);
			found = KIND_HALF_PLANE;
		} break;
		default:
			return 0;
	}
	for (const Point &p : points) {
		if (!std::isfinite(p.x) || !std::isfinite(p.y)) {
			return 0;
		}
	}
	kind = std::isfinite(round_x) && std::isfinite(round_y) ? found : KIND_ANYWHERE;
	return (int)points.size();
}

double ShapeFootprint2D::distance_to(double x, double y) const {
	const auto to_segment = [&](const Point &a, const Point &b) {
		const double dx = b.x - a.x;
		const double dy = b.y - a.y;
		const double length = dx * dx + dy * dy;
		const double t = length > 0.0 ? std::clamp(((x - a.x) * dx + (y - a.y) * dy) / length, 0.0, 1.0) : 0.0;
		return std::hypot(a.x + dx * t - x, a.y + dy * t - y);
	};
	double away = INFINITY;
	switch (kind) {
		case KIND_CONVEX: {
			const size_t count = points.size();
			int left = 0;
			int right = 0;
			for (size_t i = 0; i < count; ++i) {
				const Point &a = points[i];
				const Point &b = points[(i + 1) % count];
				away = std::min(away, to_segment(a, b));
				const double side = (b.x - a.x) * (y - a.y) - (b.y - a.y) * (x - a.x);
				left += side > 0.0 ? 1 : 0;
				right += side < 0.0 ? 1 : 0;
			}
			if (count > 2 && (left == 0 || right == 0)) {
				return 0.0; // inside
			}
			return std::max(0.0, away - std::max(round_x, round_y));
		}
		case KIND_SEGMENTS:
			for (size_t i = 0; i + 1 < points.size(); i += 2) {
				away = std::min(away, to_segment(points[i], points[i + 1]));
			}
			return away;
		case KIND_HALF_PLANE:
			return std::max(0.0, (x - points[0].x) * normal.x + (y - points[0].y) * normal.y);
		case KIND_CLOUD: {
			const Box box = get_box();
			return std::hypot(std::max({ box.x0 - x, 0.0, x - box.x1 }), std::max({ box.y0 - y, 0.0, y - box.y1 }));
		}
		default:
			return 0.0;
	}
}

void ShapeFootprint2D::paint_box(const Grid &grid, double x0, double y0, double x1, double y1) {
	// Compared in floating point first: an int cast out of range is undefined.
	const double inv = 1.0 / grid.cell;
	const double c0 = std::max(std::floor((x0 - grid.min_x) * inv), 0.0);
	const double c1 = std::min(std::floor((x1 - grid.min_x) * inv), (double)(grid.width - 1));
	const double r0 = std::max(std::floor((y0 - grid.min_y) * inv), 0.0);
	const double r1 = std::min(std::floor((y1 - grid.min_y) * inv), (double)(grid.height - 1));
	if (!(c0 <= c1 && r0 <= r1)) {
		return;
	}
	for (int r = (int)r0; r <= (int)r1; ++r) {
		std::memset(grid.cells + (size_t)r * (size_t)grid.width + (size_t)c0, 1, (size_t)(c1 - c0) + 1);
	}
}

void ShapeFootprint2D::paint_convex(const Grid &grid, const Point *p, int count, double pad_x, double pad_y) {
	double x0 = p[0].x, x1 = p[0].x, y0 = p[0].y, y1 = p[0].y;
	for (int i = 1; i < count; ++i) {
		x0 = std::min(x0, p[i].x);
		x1 = std::max(x1, p[i].x);
		y0 = std::min(y0, p[i].y);
		y1 = std::max(y1, p[i].y);
	}
	x0 -= pad_x;
	x1 += pad_x;
	y0 -= pad_y;
	y1 += pad_y;
	if (count == 1 || x1 - x0 <= grid.cell || y1 - y0 <= grid.cell) {
		paint_box(grid, x0, y0, x1, y1); // the box is about as tight
		return;
	}
	// Row by row: what of the outline lies within the row (grown by the pad)
	// spans the columns to paint.
	const double inv = 1.0 / grid.cell;
	const double first = std::max(std::floor((y0 - grid.min_y) * inv), 0.0);
	const double last = std::min(std::floor((y1 - grid.min_y) * inv), (double)(grid.height - 1));
	if (!(first <= last)) {
		return;
	}
	const int edges = count == 2 ? 1 : count;
	for (int r = (int)first; r <= (int)last; ++r) {
		const double row = grid.min_y + (double)r * grid.cell;
		const double top = row - pad_y;
		const double bottom = row + grid.cell + pad_y;
		double from = INFINITY;
		double to = -INFINITY;
		for (int i = 0; i < edges; ++i) {
			const Point &a = p[i];
			const Point &b = p[i + 1 == count ? 0 : i + 1];
			if (std::max(a.y, b.y) < top || std::min(a.y, b.y) > bottom) {
				continue;
			}
			const double slope = b.y != a.y ? (b.x - a.x) / (b.y - a.y) : 0.0;
			const double ax = a.y < top ? a.x + (top - a.y) * slope : (a.y > bottom ? a.x + (bottom - a.y) * slope : a.x);
			const double bx = b.y < top ? a.x + (top - a.y) * slope : (b.y > bottom ? a.x + (bottom - a.y) * slope : b.x);
			from = std::min(from, std::min(ax, bx));
			to = std::max(to, std::max(ax, bx));
		}
		if (from <= to) {
			const double middle = row + grid.cell * 0.5; // this row only
			paint_box(grid, from - pad_x, middle, to + pad_x, middle);
		}
	}
}

void ShapeFootprint2D::paint_half_plane(const Grid &grid, double pad) const {
	// The grid's own box cut along the plane (moved out by the pad).
	const double x0 = grid.min_x;
	const double y0 = grid.min_y;
	const double x1 = x0 + grid.cell * (double)grid.width;
	const double y1 = y0 + grid.cell * (double)grid.height;
	const Point box[4] = { { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
	// A square of side 2 * pad reaches this far along the normal.
	const double out = pad * (std::fabs(normal.x) + std::fabs(normal.y));
	const double level = normal.x * points[0].x + normal.y * points[0].y + out;
	Point cut[8];
	int count = 0;
	for (int i = 0; i < 4; ++i) {
		const Point &a = box[i];
		const Point &b = box[(i + 1) % 4];
		const double da = normal.x * a.x + normal.y * a.y - level;
		const double db = normal.x * b.x + normal.y * b.y - level;
		if (da <= 0.0) {
			cut[count++] = a;
		}
		if ((da < 0.0 && db > 0.0) || (da > 0.0 && db < 0.0)) {
			const double t = da / (da - db);
			cut[count++] = { a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t };
		}
	}
	if (count > 0) {
		paint_convex(grid, cut, count, 1.0, 1.0);
	}
}

ShapeFootprint2D::Box ShapeFootprint2D::get_box() const {
	if (kind == KIND_ANYWHERE || kind == KIND_HALF_PLANE) {
		return Box();
	}
	Box box{ INFINITY, INFINITY, -INFINITY, -INFINITY };
	for (const Point &p : points) {
		box.x0 = std::min(box.x0, p.x - round_x);
		box.y0 = std::min(box.y0, p.y - round_y);
		box.x1 = std::max(box.x1, p.x + round_x);
		box.y1 = std::max(box.y1, p.y + round_y);
	}
	return box;
}

void ShapeFootprint2D::paint(const Grid &grid, double pad) const {
	const double pad_x = pad + round_x;
	const double pad_y = pad + round_y;
	const int count = (int)points.size();
	switch (kind) {
		case KIND_ANYWHERE:
			std::memset(grid.cells, 1, (size_t)grid.width * (size_t)grid.height);
			break;
		case KIND_HALF_PLANE:
			paint_half_plane(grid, pad);
			break;
		case KIND_SEGMENTS:
			for (int i = 0; i + 1 < count; i += 2) {
				paint_convex(grid, &points[(size_t)i], 2, pad_x, pad_y);
			}
			break;
		case KIND_CONVEX:
			if (count > 0) {
				paint_convex(grid, points.data(), count, pad_x, pad_y);
			}
			break;
		case KIND_CLOUD: {
			const Box box = get_box();
			paint_box(grid, box.x0 - pad, box.y0 - pad, box.x1 + pad, box.y1 + pad);
		} break;
	}
}

} // namespace BlastBullets2D
