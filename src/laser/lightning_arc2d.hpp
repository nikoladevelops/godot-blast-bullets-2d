#pragma once

#include "data/laser_lightning2d.hpp"
#include "laser/laser_mesh2d.hpp"

#include <godot_cpp/classes/array_mesh.hpp>
#include <godot_cpp/classes/gradient.hpp>

namespace BlastBullets2D {
using namespace godot;

// Builds the arcs along the beams of one laser. Everything random is a hash of
// (seed, beam, roll, bend), so one moment always draws one and the same arc,
// also in the frames between two ticks.
class LightningArc2D {
public:
	// Halos and flares: soft, untextured, drawn first.
	LaserMesh2D glow;
	// The arcs with their forks, the hot cores after them.
	LaserMesh2D arcs;
	// The flares as instances of make_disc_mesh (MultiMesh floats: 2D transform
	// and color) instead of corners in `glow`: a twelfth of the data. Only for
	// light that adds up, where nobody sees what was drawn first.
	static constexpr size_t DISC_FLOATS = 12;
	MeshBuffer2D<float> discs;
	bool instances_discs = false; // kept by begin
	static Ref<ArrayMesh> make_disc_mesh(); // radius 1

	// A new drawing. `width` = the laser's width now, `full_width` = fully
	// grown; `clock` = seconds it has been firing; `own_color` replaces the
	// settings' arc color unless its alpha is 0.
	void begin(const LightningSettings2D &p_settings, const Color &own_color, const Color &tint, const Ref<Gradient> &p_ramp, double width, double full_width, double clock, uint64_t p_seed);
	// The arc along `line`, beam number `beam` of the laser. It touches the
	// line at both ends and at every corner: a turn of a few degrees, or with
	// `flies` (a flown path, full of small turns) a sharp one.
	void add_beam(const std::vector<Vector2> &line, int beam, bool flies);
	// A round glow: the muzzle, the end, whatever the arc strikes.
	void add_flare(const Vector2 &at, int beam);
	void finish();
	// The rows to cut the meshes into (LaserMesh2D::cuts), null for none.
	void set_cuts(const YSortCuts2D *cuts);

private:
	struct Bend {
		Vector2 at;
		real_t along; // px from the start of the line
		Vector2 ground; // the point of the line it swings around
	};
	struct Leg {
		real_t from;
		real_t to;
	};
	// What one beam looks like at this moment.
	struct Moment {
		uint64_t now; // the roll shown
		uint64_t next; // the one it flows into
		real_t flow; // 0..1 on the way there
		real_t light; // 0..1
		real_t forks; // how much of the forks shows
	};

	const LightningSettings2D *settings = nullptr;
	Ref<Gradient> ramp;
	Color arc_color;
	Color core_color;
	real_t arc_half = 0.0;
	real_t core_half = 0.0;
	real_t halo_half = 0.0;
	real_t flare_radius = 0.0;
	double time = 0.0; // in rolls
	real_t scroll = 0.0;
	uint64_t seed = 0;

	LaserMesh2D cores;
	std::vector<real_t> distances;
	std::vector<Leg> legs;
	std::vector<Bend> bends;
	std::vector<Bend> soft_bends;
	std::vector<Bend> fork_bends;
	std::vector<Vector2> across; // of the line the next strips or halo follow

	Moment moment_of(int beam) const;
	void split_into_legs(const std::vector<Vector2> &line, bool flies);
	void lay_strand(const std::vector<Vector2> &line, const Moment &m, int strand, real_t step);
	void add_fork(const Vector2 &from, const Vector2 &ground, const Vector2 &along, real_t length, uint64_t roll, real_t light, real_t step, int depth);
	// `end_share`: the width and light left at its far end.
	void add_strip(LaserMesh2D &mesh, const std::vector<Bend> &line, real_t half, const Color &color, real_t end_share, real_t texture_start) const;
	void add_halo(const std::vector<Bend> &line, const Color &color);
	void add_disc(const Vector2 &at, real_t radius, const Color &color);
	Color along_ramp(const Color &color, real_t share) const;
};

} // namespace BlastBullets2D
