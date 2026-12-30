#pragma once

#include <godot_cpp/classes/physics_server2d.hpp>
#include <godot_cpp/variant/rid.hpp>
#include <godot_cpp/variant/transform2d.hpp>

#include <cmath>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// Where a physics shape stands, read from the physics server, and the grid
// cells it is near. A cell is painted when the shape grown by `pad` px on
// each side may reach it: never too few, sometimes a cell too many (round
// corners count as square). The formats are the ones of GodotShape2D's
// get_data, the same in every Godot 4.
class ShapeFootprint2D {
public:
	// Any grid of bytes (1 = painted).
	struct Grid {
		uint8_t *cells = nullptr;
		int width = 0;
		int height = 0;
		double min_x = 0.0;
		double min_y = 0.0;
		double cell = 1.0; // px
	};

	// Reads shape `index` of a body or an area standing at `object`. Returns
	// how many corners it has.
	int read(PhysicsServer2D *server, const RID &rid, bool is_area, int index, const Transform2D &object);
	void paint(const Grid &grid, double pad) const;
	// The box around the shape (infinite for one without an end).
	struct Box {
		double x0 = -INFINITY;
		double y0 = -INFINITY;
		double x1 = INFINITY;
		double y1 = INFINITY;
		bool reaches(double x, double y, double pad) const { return x >= x0 - pad && x <= x1 + pad && y >= y0 - pad && y <= y1 + pad; }
	};
	Box get_box() const;
	// How far a place is from the shape, 0 on it (points in no useful order
	// count as their box).
	double distance_to(double x, double y) const;
	// Exact Euclidean distance from (x, y) to a circle of `radius` transformed
	// by `at` (0 inside). Fast path for uniform scale.
	static double circle_distance(const Transform2D &at, double radius, double x, double y);

private:
	enum Kind {
		KIND_EMPTY, // unconfigured, empty, or invalid shape: reaches nowhere
		KIND_ANYWHERE, // a shape type nobody knows: every cell
		KIND_CONVEX, // one point, a line, or a convex polygon in order
		KIND_ELLIPSE, // a circle under `at` (points[0] is its center)
		KIND_CAPSULE, // a capsule under `at` (points[0..1] are segment ends; [2..5] its box when skewed)
		KIND_CLOUD, // points in no useful order: their box
		KIND_SEGMENTS, // pairs of points
		KIND_HALF_PLANE, // solid below points[0] + normal
	};
	struct Point {
		double x = 0.0;
		double y = 0.0;
	};
	struct Ellipse {
		double major = 0.0;
		double minor = 0.0;
		double ux = 1.0;
		double uy = 0.0;
		double pad_x = 0.0;
		double pad_y = 0.0;
		bool uniform = true;

		static Ellipse from(const Transform2D &at, double radius);
		double distance_to(double dx, double dy) const;
	};

	Kind kind = KIND_ANYWHERE;
	std::vector<Point> points;
	double round_x = 0.0; // the round border of a circle or a capsule (for painting / box)
	double round_y = 0.0;
	Ellipse ellipse;
	Transform2D capsule_at;
	double capsule_radius = 0.0;
	double capsule_half = 0.0;
	bool capsule_skewed = false;
	Point normal;

	void add(const Transform2D &at, const Vector2 &point);
	void add_box(const Transform2D &at, const Vector2 &half);
	void set_round(const Transform2D &at, double radius);
	bool is_convex() const;
	static void paint_convex(const Grid &grid, const Point *p, int count, double pad_x, double pad_y);
	static void paint_box(const Grid &grid, double x0, double y0, double x1, double y1);
	void paint_half_plane(const Grid &grid, double pad) const;
};

} // namespace BlastBullets2D
