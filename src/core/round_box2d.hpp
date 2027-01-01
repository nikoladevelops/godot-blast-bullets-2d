#pragma once

#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/variant/rect2.hpp>
#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

#include <cmath>

namespace BlastBullets2D {
using namespace godot;

// Whether two shapes touch, told without a physics query. MAYBE = so close to
// the edge (or a shape this does not know) that only Godot's own test counts.
enum class Touching2D {
	NO,
	MAYBE,
	YES,
};

// A shape of the physics server as a box with round corners: a circle is a
// point with a radius, a capsule a line with one, a rectangle has none. What
// fits none of the three is the box around it, and never surely touched.
struct RoundBox2D {
	Vector2 center;
	Vector2 ux = Vector2(1.0, 0.0); // unit axes
	Vector2 uy = Vector2(0.0, 1.0);
	real_t hx = 0.0; // half sizes along them, without the radius
	real_t hy = 0.0;
	real_t radius = 0.0;
	real_t around = 0.0; // the circle around all of it
	bool is_exact = false;
	bool is_known = false; // else it could be anywhere

	static RoundBox2D from_box(const Vector2 &at, const Vector2 &axis, real_t half_x, real_t half_y) {
		RoundBox2D b;
		b.center = at;
		b.ux = axis;
		b.uy = Vector2(-axis.y, axis.x);
		b.hx = half_x;
		b.hy = half_y;
		b.is_exact = true;
		b.close();
		return b;
	}

	// half: a rectangle's half extents, (radius, 0) of a circle, (radius,
	// height) of a capsule.
	static RoundBox2D from_shape(PhysicsServer2D::ShapeType type, const Vector2 &half, const Transform2D &pose) {
		const Vector2 &x = pose.columns[0];
		const Vector2 &y = pose.columns[1];
		const real_t sx = std::sqrt(x.x * x.x + x.y * x.y);
		const real_t sy = std::sqrt(y.x * y.x + y.y * y.y);
		const bool is_rectangle = type == PhysicsServer2D::SHAPE_RECTANGLE;
		const Vector2 size = is_rectangle ? half : Vector2(half.x, type == PhysicsServer2D::SHAPE_CAPSULE ? MAX(half.y * (real_t)0.5, half.x) : half.x);
		const bool is_straight = std::fabs(x.x * y.x + x.y * y.y) <= (real_t)1e-5 * sx * sy;
		if (!(sx > (real_t)0.0) || !(sy > (real_t)0.0) || !is_straight || (!is_rectangle && std::fabs(sx - sy) > (real_t)1e-5 * sx)) {
			return from_bounds(Rect2(-size, size * (real_t)2.0), pose);
		}
		RoundBox2D b;
		b.center = pose.columns[2];
		b.ux = Vector2(x.x / sx, x.y / sx);
		b.uy = Vector2(y.x / sy, y.y / sy);
		if (is_rectangle) {
			b.hx = half.x * sx;
			b.hy = half.y * sy;
		} else {
			b.radius = half.x * sx;
			b.hy = (size.y - half.x) * sy;
		}
		b.is_exact = true;
		b.close();
		return b;
	}

	// Everything of a shape that lies in `local` under this pose.
	static RoundBox2D from_bounds(const Rect2 &local, const Transform2D &pose) {
		const Vector2 half = local.size * (real_t)0.5;
		RoundBox2D b;
		b.center = pose.xform(local.position + half);
		b.hx = std::fabs(pose.columns[0].x) * half.x + std::fabs(pose.columns[1].x) * half.y;
		b.hy = std::fabs(pose.columns[0].y) * half.x + std::fabs(pose.columns[1].y) * half.y;
		b.close();
		return b;
	}

	// The shape of an area or body as a space query meets it now.
	static RoundBox2D from_target(PhysicsServer2D *server, const RID &target, bool is_area, int shape_index);

	Touching2D touches(const RoundBox2D &o) const {
		if (!is_known || !o.is_known) {
			return Touching2D::MAYBE;
		}
		const real_t dx = o.center.x - center.x;
		const real_t dy = o.center.y - center.y;
		const real_t both = radius + o.radius;
		// What float32 places and Godot's own rounding may be off by.
		const real_t far = MAX(MAX(std::fabs(center.x), std::fabs(center.y)), MAX(std::fabs(o.center.x), std::fabs(o.center.y)));
		const real_t slack = (real_t)0.01 + far * (real_t)2e-6;
		const real_t apart = around + o.around + slack;
		if (dx * dx + dy * dy > apart * apart) {
			return Touching2D::NO;
		}
		// The gap along the four axes; below zero on all: the cores overlap.
		const real_t xx = std::fabs(ux.x * o.ux.x + ux.y * o.ux.y);
		const real_t xy = std::fabs(ux.x * o.uy.x + ux.y * o.uy.y);
		const real_t yx = std::fabs(uy.x * o.ux.x + uy.y * o.ux.y);
		const real_t yy = std::fabs(uy.x * o.uy.x + uy.y * o.uy.y);
		real_t gap = std::fabs(dx * ux.x + dy * ux.y) - hx - o.hx * xx - o.hy * xy;
		gap = MAX(gap, std::fabs(dx * uy.x + dy * uy.y) - hy - o.hx * yx - o.hy * yy);
		gap = MAX(gap, std::fabs(dx * o.ux.x + dy * o.ux.y) - o.hx - hx * xx - hy * yx);
		gap = MAX(gap, std::fabs(dx * o.uy.x + dy * o.uy.y) - o.hy - hx * xy - hy * yy);
		if (gap > both + slack) {
			return Touching2D::NO;
		}
		if (!is_exact || !o.is_exact) {
			return Touching2D::MAYBE;
		}
		if (gap > (real_t)0.0) {
			gap = std::sqrt(MIN(corner_distance_squared(o), o.corner_distance_squared(*this)));
		}
		return gap > both + slack ? Touching2D::NO : (gap < both - slack ? Touching2D::YES : Touching2D::MAYBE);
	}

private:
	void close() {
		around = std::sqrt(hx * hx + hy * hy) + radius;
		is_known = std::isfinite(around) && std::isfinite(center.x) && std::isfinite(center.y);
	}
	// From the nearest corner of `o`'s core to this core.
	real_t corner_distance_squared(const RoundBox2D &o) const {
		real_t best = Math::INF;
		for (int k = 0; k < 4; ++k) {
			const real_t a = (k & 1) ? o.hx : -o.hx;
			const real_t b = (k & 2) ? o.hy : -o.hy;
			const real_t x = o.center.x + o.ux.x * a + o.uy.x * b - center.x;
			const real_t y = o.center.y + o.ux.y * a + o.uy.y * b - center.y;
			const real_t gx = MAX(std::fabs(x * ux.x + y * ux.y) - hx, (real_t)0.0);
			const real_t gy = MAX(std::fabs(x * uy.x + y * uy.y) - hy, (real_t)0.0);
			best = MIN(best, gx * gx + gy * gy);
		}
		return best;
	}
};

} // namespace BlastBullets2D
