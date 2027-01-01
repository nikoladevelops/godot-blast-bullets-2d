#include "laser/lightning_arc2d.hpp"

#include "core/color_math2d.hpp"
#include "laser/laser_geometry2d.hpp"
#include "patterns/shot_randomizer2d.hpp"

#include <godot_cpp/variant/packed_color_array.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector2_array.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>

namespace BlastBullets2D {

namespace {

// A longer line keeps this many bends, farther apart.
constexpr int MAX_BENDS = 1024;
constexpr int MAX_FORK_BENDS = 32;
// Px a size may reach on its way to the renderer (its math must stay finite).
constexpr double MAX_SIZE = 1.0e6;
constexpr double MAX_LIGHT = 1.0e4;

// A soft edge as a few points: how far out (of 1), how bright.
struct SoftPoint {
	real_t out;
	real_t light;
};
constexpr SoftPoint SOFT_EDGE[] = { { 0.0f, 1.0f }, { 0.14f, 0.72f }, { 0.32f, 0.34f }, { 0.6f, 0.1f }, { 1.0f, 0.0f } };
constexpr int SOFT_POINTS = (int)std::size(SOFT_EDGE);
constexpr int DISC_SIDES = 18;

// 64 random bits of one place of the arc, handed out in parts.
struct Rolls {
	uint64_t bits;
	Rolls(uint64_t key, uint64_t place) :
			bits(shot_roll_mix64(key ^ (place * 0x9E3779B97F4A7C15ull))) {}
	// 0..1, four of them.
	real_t part(int which) const { return (real_t)((bits >> (which * 16)) & 0xFFFFu) * (real_t)(1.0 / 65535.0); }
	// -1..1
	real_t either_way(int which) const { return part(which) * (real_t)2.0 - (real_t)1.0; }
};

real_t eased(real_t t) {
	return t * t * ((real_t)3.0 - (real_t)2.0 * t);
}

// The slow swinging under the sharp bends, -1..1: a curve through a random
// value at every whole `x`.
real_t slow_wave(uint64_t key, real_t x) {
	const real_t cell = Math::min(std::floor(x), (real_t)1.0e9); // a place the hash can count
	const real_t a = Rolls(key, 0x51000000ull + (uint64_t)cell).either_way(0);
	const real_t b = Rolls(key, 0x51000000ull + (uint64_t)cell + 1).either_way(0);
	return Math::lerp(a, b, eased(Math::min(x - cell, (real_t)1.0)));
}

double sized(double value) {
	return Math::is_finite(value) ? Math::clamp(value, 0.0, MAX_SIZE) : MAX_SIZE;
}

Color lit(const Color &color, double light, double alpha) {
	const auto part = [light](float c) { return (float)Math::clamp((double)c * light, -MAX_LIGHT, MAX_LIGHT); };
	return Color(part(color.r), part(color.g), part(color.b), (float)((double)color.a * alpha));
}

// Walks a line by distance, forward only.
class Walk {
public:
	Walk(const std::vector<Vector2> &p_line, const std::vector<real_t> &p_distances) :
			line(p_line), distances(p_distances) {}
	void to(real_t along) {
		while (k + 1 < line.size() && distances[k] < along) {
			++k;
		}
		const real_t length = distances[k] - distances[k - 1];
		if (length > (real_t)0.0) {
			axis = (line[k] - line[k - 1]) / length;
		}
		at = line[k - 1] + axis * (along - distances[k - 1]);
	}
	Vector2 at;
	Vector2 axis = Vector2(1, 0);

private:
	const std::vector<Vector2> &line;
	const std::vector<real_t> &distances;
	size_t k = 1;
};

Vector2 side_of(const Vector2 &axis) {
	return Vector2(-axis.y, axis.x);
}

// The way across the line at every point, as long as a strip of half width 1
// needs to keep its width around the corner (at most twice as long).
template <typename Point>
void lay_across(const std::vector<Point> &line, std::vector<Vector2> &r_across) {
	const size_t count = line.size();
	r_across.resize(count);
	Vector2 before;
	for (size_t k = 0; k + 1 < count; ++k) {
		const Vector2 way = line[k + 1].at - line[k].at;
		const real_t length = std::sqrt(way.x * way.x + way.y * way.y);
		const Vector2 after = side_of(length > (real_t)0.0 ? way / length : Vector2(1, 0));
		if (k == 0) {
			r_across[0] = after;
		} else {
			const real_t reach = (real_t)1.0 + before.x * after.x + before.y * after.y;
			r_across[k] = reach > (real_t)0.05 ? (before + after) / Math::max(reach, (real_t)0.5) : after;
		}
		before = after;
	}
	if (count > 1) {
		r_across[count - 1] = before;
	}
}

} // namespace

void LightningArc2D::set_cuts(const YSortCuts2D *cuts) {
	glow.cuts = cuts;
	arcs.cuts = cuts;
	cores.cuts = cuts;
}

void LightningArc2D::begin(const LightningSettings2D &p_settings, const Color &own_color, const Color &tint, const Ref<Gradient> &p_ramp, double width, double full_width, double clock, uint64_t p_seed) {
	glow.clear();
	discs.clear();
	arcs.clear();
	cores.clear();
	settings = &p_settings;
	ramp = p_ramp;
	seed = p_seed;
	// Growing in and fading out: thinner (the width) and fainter.
	const double grown = full_width > 0.0 ? Math::clamp(width / full_width, 0.0, 1.0) : 0.0;
	arc_color = lit((own_color.a > 0.0f ? own_color : p_settings.color) * tint, p_settings.brightness, grown);
	core_color = lit(p_settings.core_color * tint, p_settings.brightness, grown);
	arc_half = (real_t)sized(width * p_settings.arc_width_scale * 0.5);
	core_half = (real_t)sized(width * p_settings.core_width_scale * 0.5);
	halo_half = (real_t)sized(width * p_settings.halo_width_scale * 0.5);
	flare_radius = (real_t)sized(width * p_settings.flare_scale * 0.5);
	const double rolls = clock * p_settings.flicker_rate;
	time = Math::is_finite(rolls) ? std::fmod(rolls, 2147483648.0) : 0.0;
	const double scrolled = -p_settings.texture_scroll_speed * clock / p_settings.texture_length;
	scroll = Math::is_finite(scrolled) ? (real_t)Math::fposmod(scrolled, 1.0) : (real_t)0.0;
}

LightningArc2D::Moment LightningArc2D::moment_of(int beam) const {
	const uint64_t own = shot_roll_mix64(seed + (uint64_t)beam * 0xD6E8FEB86659FD93ull);
	const auto roll_key = [own](double roll) { return shot_roll_mix64(own ^ (uint64_t)(int64_t)roll); };
	// The beams of one laser never roll in step.
	const double t = settings->flicker_rate > 0.0 ? time + Rolls(own, 1).part(0) : 0.0;
	const double roll = std::floor(t);
	const real_t passed = (real_t)(t - roll);
	Moment m = { roll_key(roll), roll_key(roll + 1.0), 0.0, 1.0, 1.0 };
	if (settings->flicker_rate > 0.0) {
		const real_t dimming = (real_t)settings->flicker_dimming;
		const auto light_of = [dimming](uint64_t key) { return (real_t)1.0 - dimming * Rolls(key, 0x4C000000ull).part(0); };
		if (settings->flowing) {
			m.flow = eased(passed);
			m.light = Math::lerp(light_of(m.now), light_of(m.next), m.flow);
			m.forks = (real_t)4.0 * passed * ((real_t)1.0 - passed); // they grow out and fade with their roll
		} else {
			m.light = light_of(m.now) * ((real_t)1.0 - dimming * (real_t)0.4 * passed); // a flash that dies down
		}
	}
	return m;
}

void LightningArc2D::split_into_legs(const std::vector<Vector2> &line, bool flies) {
	const real_t corner = flies ? (real_t)0.5 : (real_t)0.985; // cosines: 60 and 10 degrees
	distances.assign(1, 0.0);
	legs.clear();
	real_t from = 0.0;
	Vector2 axis;
	for (size_t k = 1; k < line.size(); ++k) {
		const Vector2 way = line[k] - line[k - 1];
		const real_t length = segment_length2d(line[k - 1], line[k]);
		if (length > (real_t)0.0) {
			const Vector2 next = way / length;
			const real_t start = distances.back();
			if (start > from && axis.x * next.x + axis.y * next.y < corner) {
				legs.push_back({ from, start });
				from = start;
			}
			axis = next;
		}
		distances.push_back(distances.back() + length);
	}
	if (distances.back() > from) {
		legs.push_back({ from, distances.back() });
	}
}

Color LightningArc2D::along_ramp(const Color &color, real_t share) const {
	if (ramp.is_null()) {
		return color;
	}
	const Color sampled = ramp->sample(share);
	return color_is_finite2d(sampled) ? color * sampled : color;
}

void LightningArc2D::lay_strand(const std::vector<Vector2> &line, const Moment &m, int strand, real_t step) {
	const uint64_t salt = (uint64_t)strand * 0xA24BAED4963EE407ull;
	const uint64_t now = m.now ^ salt;
	const uint64_t next = m.next ^ salt;
	Walk walk(line, distances);
	bends.clear();
	soft_bends.clear();
	bends.push_back({ line.front(), 0.0, line.front() });
	soft_bends.push_back(bends.back());
	const real_t jaggedness = (real_t)sized(settings->jaggedness);
	const real_t sway = (real_t)sized(settings->sway);
	const real_t per_wave = (real_t)(1.0 / settings->sway_length);
	// Every bend rolls its own numbers, counted in its leg: one that gets a hair
	// shorter and loses a bend must not roll the legs after it anew.
	uint64_t leg_number = 0;
	for (const Leg &leg : legs) {
		const real_t length = leg.to - leg.from;
		// A short leg stays close to its line, and still bends once.
		const real_t calm = Math::min((real_t)1.0, length * (real_t)0.25 / Math::max(jaggedness + sway, (real_t)1.0));
		const real_t ramp_up = Math::min(length * (real_t)0.5, Math::max(step * (real_t)2.5, (real_t)sized(settings->sway_length * 0.4)));
		const real_t gap = Math::min(step, length * (real_t)0.5);
		const int count = Math::max(1, (int)Math::round(length / gap) - 1);
		const uint64_t first_bend = leg_number++ << 32;
		for (int i = 1; i <= count; ++i) {
			const uint64_t bend = first_bend + (uint64_t)i;
			const Rolls own(now, bend);
			real_t sharp = own.either_way(0);
			real_t shift = own.either_way(1);
			if (settings->flowing) {
				const Rolls then(next, bend);
				sharp = Math::lerp(sharp, then.either_way(0), m.flow);
				shift = Math::lerp(shift, then.either_way(1), m.flow);
			}
			const real_t into = ((real_t)i + shift * (real_t)0.3) * gap;
			if (!(into < length)) {
				break;
			}
			const real_t wave_at = (leg.from + into) * per_wave;
			real_t wave = slow_wave(now, wave_at);
			if (settings->flowing) {
				wave = Math::lerp(wave, slow_wave(next, wave_at), m.flow);
			}
			walk.to(leg.from + into);
			const Vector2 side = side_of(walk.axis) * (calm * eased(Math::min((real_t)1.0, Math::min(into, length - into) / ramp_up)));
			const Vector2 swung = walk.at + side * (sway * wave);
			bends.push_back({ swung + side * (jaggedness * sharp), leg.from + into, walk.at });
			if (strand > 0) {
				continue;
			}
			soft_bends.push_back({ swung, leg.from + into, walk.at });
			const Rolls fork(now, 0x46000000ull + bend);
			if (m.forks > (real_t)0.0 && fork.part(0) < (real_t)settings->fork_chance) {
				add_fork(bends.back().at, walk.at, walk.axis, (real_t)sized(settings->fork_length), fork.bits, m.light * m.forks, step, 0);
			}
		}
		walk.to(leg.to);
		bends.push_back({ walk.at, leg.to, walk.at });
		soft_bends.push_back(bends.back());
	}
}

void LightningArc2D::add_fork(const Vector2 &from, const Vector2 &ground, const Vector2 &along, real_t length, uint64_t roll, real_t light, real_t step, int depth) {
	const Rolls shape(roll, 7);
	const real_t turn = (real_t)Math::deg_to_rad(settings->fork_angle_degrees) * ((real_t)0.55 + (real_t)0.45 * shape.part(0)) * (shape.part(1) < (real_t)0.5 ? (real_t)-1.0 : (real_t)1.0);
	const real_t reach = length * ((real_t)0.45 + (real_t)0.55 * shape.part(2));
	if (!(reach > (real_t)1.0)) {
		return;
	}
	const Vector2 axis = along.rotated(turn);
	const Vector2 side = side_of(axis);
	const int count = (int)Math::clamp((double)std::ceil(reach / (step * (real_t)0.8)), 2.0, (double)MAX_FORK_BENDS);
	const real_t swing = Math::min((real_t)sized(settings->jaggedness + settings->sway * 0.4), reach * (real_t)0.2) * (real_t)0.7;
	fork_bends.clear();
	fork_bends.push_back({ from, 0.0, ground });
	Vector2 branch_at;
	bool branches = false;
	for (int i = 1; i <= count; ++i) {
		const Rolls r(roll, 16 + (uint64_t)i);
		const real_t into = reach * (real_t)i / (real_t)count;
		fork_bends.push_back({ from + axis * into + side * (swing * r.either_way(0)), into, ground });
		if (depth == 0 && !branches && i < count && r.part(1) < (real_t)0.3) {
			branches = true;
			branch_at = fork_bends.back().at;
		}
	}
	const real_t thinner = (real_t)settings->fork_width_scale * (depth == 0 ? (real_t)1.0 : (real_t)0.7);
	const real_t start = shape.part(3);
	lay_across(fork_bends, across);
	add_strip(arcs, fork_bends, arc_half * thinner, lit(arc_color, 1.0, light * 0.8), 0.12f, start);
	add_strip(cores, fork_bends, core_half * thinner, lit(core_color, 1.0, light * 0.7), 0.12f, start);
	if (branches) {
		add_fork(branch_at, ground, axis, length * (real_t)0.5, shape.bits, light * (real_t)0.8, step, 1);
	}
}

void LightningArc2D::add_strip(LaserMesh2D &mesh, const std::vector<Bend> &line, real_t half, const Color &color, real_t end_share, real_t texture_start) const {
	const real_t total = line.back().along;
	half = Math::min(half, (real_t)MAX_SIZE);
	if (!(half > (real_t)1.0e-3) || line.size() < 2 || !(total > (real_t)0.0)) {
		return;
	}
	const real_t per_px = (real_t)(1.0 / settings->texture_length);
	const real_t taper = Math::min(Math::max(half * (real_t)3.0, (real_t)settings->bend_length), total * (real_t)0.5);
	for (size_t k = 0; k < line.size(); ++k) {
		const real_t share = line[k].along / total;
		const real_t left = Math::lerp((real_t)1.0, end_share, share);
		// An arc runs out into a point at both ends.
		const real_t point = end_share < (real_t)1.0 ? (real_t)1.0 : Math::min((real_t)1.0, (real_t)0.25 + (real_t)0.75 * Math::min(line[k].along, total - line[k].along) / taper);
		const Vector2 side = across[k] * (half * left * point);
		Color c = end_share < (real_t)1.0 ? color : along_ramp(color, share);
		c.a *= left;
		const real_t u = line[k].along * per_px + scroll + texture_start;
		mesh.points.push_back(line[k].at + side);
		mesh.points.push_back(line[k].at - side);
		if (mesh.cuts != nullptr) {
			mesh.grounds.add_same(2, line[k].ground);
		}
		mesh.uvs.push_back(Vector2(u, 1.0)); // the bottom of the picture
		mesh.uvs.push_back(Vector2(u, 0.0));
		mesh.colors.push_back(c);
		mesh.colors.push_back(c);
		if (k > 0) {
			mesh.join<2>();
		}
	}
}

void LightningArc2D::add_halo(const std::vector<Bend> &line, const Color &color) {
	const real_t total = line.back().along;
	if (!(halo_half > (real_t)1.0e-3) || !(color.a > 0.0f) || line.size() < 2 || !(total > (real_t)0.0)) {
		return;
	}
	constexpr int ACROSS = SOFT_POINTS * 2 - 1;
	const real_t fade = Math::min(halo_half, total * (real_t)0.5);
	for (size_t k = 0; k < line.size(); ++k) {
		const Vector2 side = across[k] * halo_half;
		const real_t along = line[k].along;
		// Round ends: it fades in over its own half width.
		const real_t shown = Math::clamp(Math::min(along, total - along) / fade, (real_t)0.0, (real_t)1.0);
		const Color c = along_ramp(color, along / total);
		if (glow.cuts != nullptr) {
			glow.grounds.add_same(ACROSS, line[k].ground);
		}
		for (int i = 0; i < ACROSS; ++i) {
			const int out = i - (SOFT_POINTS - 1);
			const SoftPoint &p = SOFT_EDGE[out < 0 ? -out : out];
			glow.points.push_back(line[k].at + side * (out < 0 ? -p.out : p.out));
			glow.colors.push_back(Color(c.r, c.g, c.b, c.a * p.light * shown));
		}
		if (k > 0) {
			glow.join<ACROSS>();
		}
	}
}

// The corners of every disc, worked out once: a picture draws dozens of them.
static const Vector2 *disc_sides() {
	static const std::array<Vector2, DISC_SIDES> sides = [] {
		std::array<Vector2, DISC_SIDES> out;
		for (int i = 0; i < DISC_SIDES; ++i) {
			const real_t angle = (real_t)(Math::TAU * i / DISC_SIDES);
			out[(size_t)i] = Vector2(std::cos(angle), std::sin(angle));
		}
		return out;
	}();
	return sides.data();
}

Ref<ArrayMesh> LightningArc2D::make_disc_mesh() {
	LightningArc2D arc;
	arc.add_disc(Vector2(), 1.0, Color(1, 1, 1, 1));
	Array arrays;
	arrays.resize(Mesh::ARRAY_MAX);
	arrays[Mesh::ARRAY_VERTEX] = packed_copy<PackedVector2Array>(arc.glow.points);
	arrays[Mesh::ARRAY_COLOR] = packed_copy<PackedColorArray>(arc.glow.colors);
	arrays[Mesh::ARRAY_INDEX] = packed_copy<PackedInt32Array>(arc.glow.indices);
	Ref<ArrayMesh> mesh;
	mesh.instantiate();
	mesh->add_surface_from_arrays(Mesh::PRIMITIVE_TRIANGLES, arrays, Array(), Dictionary(), Mesh::ARRAY_FLAG_USE_2D_VERTICES);
	return mesh;
}

void LightningArc2D::add_disc(const Vector2 &at, real_t radius, const Color &color) {
	if (!(radius > (real_t)1.0e-3) || !(color.a > 0.0f)) {
		return;
	}
	if (instances_discs) {
		const float all[DISC_FLOATS] = { (float)radius, 0.0f, 0.0f, (float)at.x, 0.0f, (float)radius, 0.0f, (float)at.y, color.r, color.g, color.b, color.a };
		std::copy_n(all, DISC_FLOATS, discs.add(DISC_FLOATS));
		return;
	}
	const int32_t base = (int32_t)glow.points.size();
	if (glow.cuts != nullptr) {
		glow.grounds.add_same((SOFT_POINTS - 1) * DISC_SIDES + 1, at);
	}
	glow.points.push_back(at);
	glow.colors.push_back(color);
	const Vector2 *sides = disc_sides();
	for (int ring = 1; ring < SOFT_POINTS; ++ring) {
		const SoftPoint &p = SOFT_EDGE[ring];
		for (int i = 0; i < DISC_SIDES; ++i) {
			glow.points.push_back(at + sides[i] * (radius * p.out));
			glow.colors.push_back(Color(color.r, color.g, color.b, color.a * p.light));
			const int32_t here = base + 1 + (ring - 1) * DISC_SIDES + i;
			const int32_t next = base + 1 + (ring - 1) * DISC_SIDES + (i + 1) % DISC_SIDES;
			if (ring == 1) {
				glow.indices.add_all({ base, here, next });
			} else {
				glow.indices.add_all({ here - DISC_SIDES, here, next - DISC_SIDES, here, next, next - DISC_SIDES });
			}
		}
	}
}

void LightningArc2D::add_beam(const std::vector<Vector2> &line, int beam, bool flies) {
	if (line.size() < 2) {
		return;
	}
	split_into_legs(line, flies);
	const real_t total = distances.back();
	if (legs.empty() || !Math::is_finite(total) || !line.front().is_finite() || !line.back().is_finite()) {
		return;
	}
	const Moment m = moment_of(beam);
	const real_t step = Math::max((real_t)settings->bend_length, total / (real_t)MAX_BENDS);
	for (int strand = 0; strand < settings->strands; ++strand) {
		lay_strand(line, m, strand, step);
		// The first strand carries the arc, the others wind around it.
		const real_t share = strand == 0 ? (real_t)1.0 : (real_t)0.55;
		const real_t light = m.light * (strand == 0 ? (real_t)1.0 : (real_t)0.6);
		const real_t start = Rolls(m.now, 0x55000000ull + (uint64_t)strand).part(0);
		lay_across(bends, across);
		add_strip(arcs, bends, arc_half * share, lit(arc_color, 1.0, light), 1.0, start);
		add_strip(cores, bends, core_half * share, lit(core_color, 1.0, light), 1.0, start);
		if (strand == 0) {
			lay_across(soft_bends, across);
			add_halo(soft_bends, lit(arc_color, 1.0, m.light * settings->halo_strength));
		}
	}
}

void LightningArc2D::add_flare(const Vector2 &at, int beam) {
	if (!at.is_finite()) {
		return;
	}
	const Moment m = moment_of(beam);
	const real_t radius = flare_radius * ((real_t)0.85 + (real_t)0.3 * Rolls(m.now, 0x46500000ull).part(0));
	add_disc(at, radius, lit(arc_color, 1.0, m.light * 0.9));
	add_disc(at, radius * (real_t)0.4, lit(core_color, 1.0, m.light));
}

void LightningArc2D::finish() {
	const int32_t base = (int32_t)arcs.points.size();
	arcs.points.add_all(cores.points);
	arcs.uvs.add_all(cores.uvs);
	arcs.colors.add_all(cores.colors);
	arcs.grounds.add_all(cores.grounds);
	for (const int32_t index : cores.indices) {
		arcs.indices.push_back(base + index);
	}
	ramp.unref();
	settings = nullptr;
}

} // namespace BlastBullets2D
