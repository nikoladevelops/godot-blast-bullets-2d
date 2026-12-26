#pragma once

#include <godot_cpp/variant/transform2d.hpp>
#include <godot_cpp/variant/vector2.hpp>

namespace BlastBullets2D {

// The area of a BulletZone2D and the exact math of a bullet (a disc) meeting
// it. Everything is measured in the zone's own frame (its center, turned by
// its rotation, sizes already scaled), in double: a bullet far from the world
// origin is met as exactly as one at it. No engine calls, no user code.
struct ZoneShape2D {
	struct Point {
		double x = 0.0;
		double y = 0.0;
		double length() const;
	};

	// Which side of the area a bullet came from.
	enum Side : unsigned char {
		SIDE_NONE = 0,
		SIDE_INSIDE, // it was in the area when the zone first saw it
		SIDE_OUTSIDE,
		SIDE_HOLE, // from the hole of a ring
	};

	// The nearest way out of the area: `depth` px along the unit `normal`.
	struct WayOut {
		Point normal;
		double depth = 0.0;
	};

	bool circle = true;
	double radius = 0.0;
	double inner_radius = 0.0; // above 0 the circle is a ring
	double half_x = 0.0; // a rectangle
	double half_y = 0.0;
	double center_x = 0.0;
	double center_y = 0.0;
	double cos_angle = 1.0;
	double sin_angle = 0.0;

	// `transform`'s place, rotation and scale; a circle grows with the larger
	// axis. False when the transform is broken or the area too large to hold.
	bool place(const godot::Transform2D &transform);

	Point to_local(const godot::Vector2 &position) const { return to_local((double)position.x, (double)position.y); }
	Point to_local(double x, double y) const;
	godot::Vector2 to_global(const Point &point) const;
	Point turn_to_local(const godot::Vector2 &direction) const;
	godot::Vector2 turn_to_global(const Point &direction) const;

	// No part of the area is farther from the center.
	double reach() const;
	// A disc of radius `r` at `p` touches the area (its edge included).
	bool touches(const Point &p, double r) const;
	// Which share of the way `from` -> `to` a disc flies before it touches
	// (0: it touches at `from`), -1 when it never does.
	double first_touch(const Point &from, const Point &to, double r) const;
	Side side_of(const Point &p, double r) const;
	WayOut way_out(const Point &p, double r, Side side) const;
};

} // namespace BlastBullets2D
