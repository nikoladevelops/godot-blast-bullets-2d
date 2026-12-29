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
		SIDE_HOLE, // from the hole of a ring, or the hollow side of an arc
	};

	// The nearest way out of the area: `depth` px along the unit `normal`.
	struct WayOut {
		Point normal;
		double depth = 0.0;
		// How far a bullet is pushed at most for every px it or the area moved:
		// more than 1 between the two ends of an arc that close in on it.
		double leverage = 1.0;
	};

	bool circle = true;
	double radius = 0.0;
	double inner_radius = 0.0; // above 0 the circle is a ring
	// Below PI the circle or ring covers only this angle to both sides of the
	// zone's x axis: a cone, a curved shield.
	double half_arc = 3.14159265358979323846;
	double half_x = 0.0; // a rectangle
	double half_y = 0.0;
	double center_x = 0.0;
	double center_y = 0.0;
	double cos_angle = 1.0;
	double sin_angle = 0.0;
	double cos_arc = -1.0; // of half_arc (place())
	double sin_arc = 0.0;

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
	bool is_arc() const { return circle && half_arc < 3.14159265358979323846; }
	// The least width of the area.
	double thickness() const;
	// A disc of radius `r` at `p` touches the area (its edge included).
	bool touches(const Point &p, double r) const;
	// Which share of the way `from` -> `to` a disc flies before it touches
	// (0: it touches at `from`), -1 when it never does.
	double first_touch(const Point &from, const Point &to, double r) const;
	Side side_of(const Point &p, double r) const;
	// The side a disc from outside met the area from, at the place of its
	// first touch: the ends of an arc leave both sides open to it.
	Side met_side(const Point &met, Side start) const;
	WayOut way_out(const Point &p, double r, Side side) const;

private:
	// The point of an arc that is nearest to a place, which way (a unit vector)
	// the arc faces there, and how far it is (0 in the arc).
	struct Nearest {
		Point place;
		Point away;
		double distance = 0.0;
	};
	Nearest arc_nearest(const Point &p) const;
	double arc_first_touch(const Point &from, const Point &way, double r) const;
	WayOut arc_way_out(const Point &p, double r, Side side) const;
	// How far from the center, out through the gap, a disc touches neither end.
	double arc_gap_place(double r) const;
};

} // namespace BlastBullets2D
