#pragma once

#include "laser/laser_mesh2d.hpp"
#include "look/laser_body_look2d.hpp"

#include <godot_cpp/classes/gradient.hpp>

#include <vector>

namespace BlastBullets2D {

// The shape LaserBodyLook2D's shader paints: along each beam a strip of three
// points across, rounded at its ends, and round flares where it starts and
// ends (what the shader reads: look/laser_body_shader2d.cpp).
struct LaserBodyStrip2D {
	LaserMesh2D mesh;

	// `width`: the beam's width now (it grows and fades), `full_width`: at its
	// best, the unit of the picture along the beam. `end_fade`: px.
	void begin(const LaserBodySettings2D &settings, const Color &tint, const Ref<Gradient> &ramp, double width, double full_width, double end_fade);
	// `place`: where in the picture this beam starts (each its own).
	void add_beam(const std::vector<Vector2> &points, double place);

private:
	const LaserBodySettings2D *look = nullptr;
	Color tint;
	Gradient *ramp = nullptr;
	double half = 0.0;
	double unit = 1.0; // px of one width along the beam
	double end_fade = 0.0;

	Color color_at(double share) const;
	void add_round(const Vector2 &at, const Vector2 &axis, double radius, double back, double front, double place, const Color &color);
};

} // namespace BlastBullets2D
