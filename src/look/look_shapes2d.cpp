#include "look/look_shapes2d.hpp"

#include "patterns/shot_randomizer2d.hpp"

#include <algorithm>
#include <cmath>

namespace BlastBullets2D {

namespace {

constexpr double TURN = 6.283185307179586;

double step_between(double from, double to, double x) {
	const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

double bell(double x) {
	return std::exp(-x * x);
}

struct Spot {
	double light = 1.0;
	double alpha = 0.0;
};

// The same numbers on every machine.
double dice(int a, int b) {
	return (double)(shot_roll_mix64((uint64_t)a * 7919u + (uint64_t)b * 104729u) >> 40) / 16777215.0;
}

// How much of a pixel is covered `depth` (in tile units) inside a shape.
double inside(double depth) {
	return std::clamp(depth * LookShapes2D::TILE / 4.0 + 0.5, 0.0, 1.0);
}

// One point of a tile (x, y in -1..1; x ahead, y down), `n` and `n2` are noise.
Spot spot_at(int tile, double x, double y, double n, double n2) {
	const double d = std::hypot(x, y);
	double angle = std::atan2(y, x);
	angle = angle < 0.0 ? angle + TURN : angle;
	switch (tile) {
		case 0: { // soft
			const double rest = std::max(1.0 - d * d, 0.0);
			return { 1.0, rest * rest * std::exp(-2.2 * d * d) };
		}
		case 1: { // flame
			const double i = 1.0 - d * 1.05 + (n - 0.5) * 0.9;
			return { 0.65 + 0.35 * step_between(0.1, 0.7, i), step_between(0.02, 0.42, i) * step_between(1.0, 0.75, d) };
		}
		case 2: { // smoke
			const double i = 1.0 - d + (n2 - 0.5) * 0.75;
			return { 0.72 + 0.28 * step_between(-0.6, 0.5, -y * 0.6 - x * 0.4 + (n - 0.5)), step_between(0.05, 0.7, i) * step_between(1.0, 0.7, d) * 0.9 };
		}
		case 3: // spark
			return { 1.0, bell(y / 0.16) * step_between(1.0, 0.1, std::abs(x)) };
		case 4: { // shard
			const double wide = 0.42 * std::pow(std::max(1.0 - std::abs(x), 0.0), 0.8);
			return { y + 0.25 * x < 0.0 ? 1.0 : 0.62, std::abs(x) < 1.0 ? inside(wide - std::abs(y)) : 0.0 };
		}
		case 5: { // bubble
			const double rim = step_between(0.62, 0.82, d) * step_between(0.96, 0.88, d);
			const double shine = std::exp(-((x + 0.34) * (x + 0.34) + (y + 0.36) * (y + 0.36)) / 0.02);
			return { std::min(0.75 + shine, 1.0), rim * 0.95 + step_between(0.95, 0.85, d) * 0.28 + shine };
		}
		case 6: { // twinkle
			const double rays = std::exp(-(std::pow(std::abs(x), 0.62) + std::pow(std::abs(y), 0.62)) * 3.1 + 1.05) * step_between(1.0, 0.6, d);
			return { 1.0, std::min(rays, 1.0) + 0.9 * std::exp(-d * d / 0.02) };
		}
		case 7: // ring
			return { 1.0, bell((d - 0.78) / 0.09) };
		case 8: { // snowflake: six arms with two pairs of branches each
			const double turn = std::fmod(angle, TURN / 6.0);
			const double arm = std::min(turn, TURN / 6.0 - turn);
			const double along = d * std::cos(arm);
			const double aside = d * std::sin(arm);
			double ink = bell(aside / 0.045) * step_between(0.95, 0.88, along);
			for (const double root : { 0.38, 0.62 }) {
				// A branch leaves the arm at 60 degrees.
				const double bx = (along - root) * 0.5 + aside * 0.866;
				const double by = (along - root) * 0.866 - aside * 0.5;
				ink = std::max(ink, bell(by / 0.05) * step_between(-0.02, 0.03, bx) * step_between(0.34, 0.26, bx));
			}
			return { 1.0, std::min(ink * 1.2, 1.0) };
		}
		case 9: { // leaf: two arcs that meet in a tip, a dark middle vein
			const double wide = 0.5 * std::cos(std::clamp(x, -1.0, 1.0) * TURN / 4.0) * (1.0 - 0.25 * x);
			const double vein = bell(y / 0.05) * 0.35 + bell((std::fmod(std::abs(x * 3.0 - std::abs(y) * 2.0 + 6.0), 1.0) - 0.5) / 0.12) * 0.12;
			return { (y < 0.0 ? 1.0 : 0.78) - vein, std::abs(x) < 0.98 ? inside(wide - std::abs(y)) : 0.0 };
		}
		case 10: { // grains
			double there = 0.0;
			double light = 1.0;
			for (int k = 0; k < 30; ++k) {
				const double r = std::sqrt(dice(k, 1)) * 0.86;
				const double grain = inside(0.05 + 0.09 * dice(k, 2) - std::hypot(x - r * std::cos(dice(k, 3) * TURN), y - r * std::sin(dice(k, 3) * TURN)));
				if (grain > there) {
					there = grain;
					light = 0.55 + 0.45 * dice(k, 4);
				}
			}
			return { light, there };
		}
		case 11: { // rock: seven flat sides, a lighter plate on top
			static constexpr int SIDES = 7; // static: MSVC does not see a local one in the lambda
			const double turn = angle / TURN * SIDES;
			const int k = std::min((int)turn, SIDES - 1);
			const auto corner = [](int at, double &cx, double &cy) {
				const double r = 0.72 + 0.22 * dice(at % SIDES, 11);
				cx = r * std::cos(at * TURN / SIDES);
				cy = r * std::sin(at * TURN / SIDES);
			};
			double ax, ay, bx, by;
			corner(k, ax, ay);
			corner(k + 1, bx, by);
			const double across = std::hypot(bx - ax, by - ay);
			const double edge = ((bx - ax) * (y - ay) - (by - ay) * (x - ax)) / across;
			const double depth = 1.0 - edge / ((bx - ax) * (0.0 - ay) - (by - ay) * (0.0 - ax)) * across; // 0 in the middle, 1 at the side
			const double facing = ((by - ay) * -0.5 + (bx - ax) * 0.85) / across; // toward the light, upper left
			const double light = depth < 0.52 ? 0.86 : 0.52 + 0.3 * facing;
			return { light + (n - 0.5) * 0.28, inside(edge) };
		}
		case 12: { // petal
			const double t = (x + 1.0) * 0.5;
			const double wide = 0.52 * std::pow(std::max(std::sin(TURN * 0.5 * std::pow(std::clamp(t, 0.0, 1.0), 1.35)), 0.0), 0.75) - 0.16 * bell((x - 0.95) / 0.16) * bell(y / 0.2);
			return { 0.68 + 0.32 * t - 0.12 * bell(y / 0.05) * (1.0 - t), std::abs(x) < 0.97 ? inside(wide - std::abs(y)) : 0.0 };
		}
		case 13: { // heart
			const double u = x * 1.28;
			const double v = 0.16 - y * 1.2;
			const double out = u * u + v * v - 1.0 - std::cbrt(u * u) * v;
			return { 0.78 + 0.22 * bell(std::hypot(x + 0.38, y + 0.34) / 0.2), inside(-out / 2.4) };
		}
		case 14: { // note
			const double hx = (x + 0.26) * 0.94 - (y - 0.56) * 0.34;
			const double hy = (x + 0.26) * 0.34 + (y - 0.56) * 0.94;
			const double head = (1.0 - std::hypot(hx / 0.36, hy / 0.25)) * 0.28;
			const double stem = std::min(0.055 - std::abs(x - 0.05), 0.72 - std::abs(y + 0.14));
			const double t = (y + 0.86) / 0.9;
			const double flag = t > 0.0 && t < 1.0 ? 0.13 * (1.0 - t) + 0.035 - std::abs(x - 0.08 - 0.52 * std::sin(t * 2.3)) * 0.8 : -1.0;
			return { 1.0, inside(std::max({ head, stem, flag })) };
		}
		case 15: // paper: a folded strip
			return { x * 0.9 + y * 0.5 < 0.05 ? 1.0 : 0.72, inside(std::min(0.8 - std::abs(x), 0.46 - std::abs(y))) };
		case 16: { // feather
			const double bow = y - 0.14 * x * x + 0.07;
			const double t = std::clamp((x + 0.62) / 1.56, 0.0, 1.0);
			const double wide = 0.4 * std::pow(std::max(std::sin(TURN * 0.5 * std::pow(t, 0.8)), 0.0), 0.6) * (0.9 + 0.1 * std::sin(x * 34.0 - std::abs(bow) * 26.0));
			const double quill = std::min(0.035 - std::abs(bow), 0.96 - std::abs(x));
			return { 1.0 - 0.35 * bell(bow / 0.035) - 0.16 * (0.5 + 0.5 * std::sin(x * 34.0 - std::abs(bow) * 26.0)), inside(std::max(x > -0.62 ? wide - std::abs(bow) : -1.0, quill)) };
		}
		case 17: // crescent: its back flies ahead
			return { 0.82 + 0.18 * step_between(0.2, 0.9, d), inside(std::min(0.92 - d, std::hypot(x + 0.46, y) - 0.78)) };
		case 18: { // coin
			const double stamp = inside(0.36 - (std::abs(x) + std::abs(y)) * 0.72);
			const double shine = bell((x + y + 0.62) / 0.13) * 0.3;
			return { std::min((d > 0.74 ? 1.0 : 0.66) + stamp * 0.34 + shine - (d > 0.7 && d < 0.76 ? 0.25 : 0.0), 1.0), inside(0.93 - d) };
		}
		case 19: { // gear
			const double tooth = std::cos(angle * 8.0);
			const double r = 0.76 + 0.17 * step_between(-0.35, 0.35, tooth);
			return { d < 0.5 ? 0.62 : (y + x < 0.0 ? 1.0 : 0.8), inside(std::min(r - d, d - 0.25)) };
		}
		case 20: { // skull
			const double dome = (1.0 - std::hypot(x / 0.72, (y + 0.2) / 0.66)) * 0.66;
			const double jaw = std::min(0.42 - std::abs(x), 0.86 - std::abs(y));
			const double eyes = 0.21 - std::hypot(std::abs(x) - 0.31, y + 0.08);
			const double nose = std::min(0.11 - std::abs(x) - (0.3 - y) * 0.35, 0.36 - y);
			const double teeth = y > 0.52 ? 0.03 - std::min(std::abs(x), std::abs(std::abs(x) - 0.22)) : -1.0;
			const double holes = inside(std::max({ eyes, nose > 0.0 && y > 0.16 ? nose : -1.0, teeth }));
			return { (0.82 + 0.18 * step_between(0.4, -0.6, x + y)) * (1.0 - 0.92 * holes), inside(std::max(dome, y > 0.0 ? jaw : -1.0)) };
		}
		case 21: { // gem, seen from above: a table in eight facets
			const double u = std::abs(x);
			const double v = std::abs(y);
			const double out = std::max({ u, v, (u + v) * 0.7071 });
			const int facet = (int)(angle / TURN * 8.0 + 0.5) % 8;
			constexpr double FACETS[8] = { 0.55, 0.42, 0.62, 0.85, 1.0, 0.95, 0.8, 0.66 };
			const double table = bell((x + y + 0.25) / 0.12) * 0.25;
			return { out < 0.46 ? 0.78 + table : FACETS[facet], inside(0.88 - out) };
		}
		case 22: { // tear: the round end flies ahead
			const double t = std::clamp((x + 0.95) / 1.85, 0.0, 1.0);
			const double wide = 1.42 * std::pow(t, 1.6) * std::sqrt(std::max(1.0 - t, 0.0));
			return { 0.72 + 0.28 * bell(std::hypot(x - 0.32, y + 0.2) / 0.16) - 0.12 * step_between(0.0, 0.5, y), inside(wide - std::abs(y)) };
		}
		case 23: { // gust: three streaks
			double there = 0.0;
			for (int k = 0; k < 3; ++k) {
				const double from = -0.92 + 0.22 * k;
				const double to = 0.62 + 0.28 * ((k + 1) % 3) * 0.5;
				const double t = (x - from) / (to - from);
				const double line = -0.5 + 0.5 * k + 0.13 * std::sin(x * 3.2 + k * 1.9);
				if (t > 0.0 && t < 1.0) {
					there = std::max(there, bell((y - line) / (0.03 + 0.07 * t)) * std::pow(std::sin(t * TURN * 0.5), 0.6));
				}
			}
			return { 1.0, there };
		}
		case 24: { // plus
			const double u = std::abs(x);
			const double v = std::abs(y);
			return { 0.85 + 0.15 * step_between(0.3, -0.5, x + y), inside(std::max(std::min(0.27 - u, 0.84 - v), std::min(0.84 - u, 0.27 - v))) };
		}
		case 25: { // flower
			const double r = 0.42 + 0.52 * std::pow(std::abs(std::cos(angle * 2.5)), 0.55);
			return { d < 0.21 ? 0.5 : 0.78 + 0.22 * step_between(0.2, 0.85, d) - 0.12 * bell(std::sin(angle * 2.5 + TURN * 0.25) / 0.12), inside(r - d) };
		}
		case 26: { // arrow
			const double wide_of = std::abs(y);
			const double shaft = std::min(0.05 - wide_of, std::min(0.62 - x, x + 0.9));
			const double head = std::min((0.98 - x) * 0.46 - wide_of, x - 0.4 - wide_of * -0.35);
			const double lean = x + wide_of * 0.7;
			const double vanes = std::min({ 0.25 - wide_of, lean + 0.86, -0.38 - lean });
			return { head > 0.0 ? (y < 0.0 ? 1.0 : 0.72) : (vanes > 0.0 && wide_of > 0.05 ? 0.86 : 0.5), inside(std::max({ shaft, head, vanes })) };
		}
		case 27: { // shuriken: four hooked blades
			const double t = angle / TURN * 4.0 - std::floor(angle / TURN * 4.0);
			const double r = 0.24 + 0.72 * std::pow(1.0 - t, 2.6);
			return { t < 0.16 ? 1.0 : 0.62 + 0.25 * (1.0 - t), inside(std::min((r - d) * 0.75, d - 0.11)) };
		}
		case 28: { // blade
			const double wide_of = std::abs(y);
			const double edge = std::min(0.21 * std::min(1.0, (0.98 - x) / 0.55), x + 0.18) - wide_of;
			const double grip = std::min(0.075 - wide_of, std::min(-0.12 - x, x + 0.95));
			const double guard = std::min(0.05 - std::abs(x + 0.17), 0.29 - wide_of);
			return { guard > 0.0 ? 0.62 : (x < -0.17 ? 0.42 : (y < 0.0 ? 1.0 : 0.7)), inside(std::max({ edge, grip, guard })) };
		}
		case 29: { // eye
			const double lid = 0.6 * std::cos(std::clamp(x, -1.0, 1.0) * TURN * 0.25);
			const double iris = inside(0.4 - d);
			const double pupil = inside((1.0 - std::hypot(x / 0.11, y / 0.36)) * 0.11);
			const double shine = bell(std::hypot(x + 0.16, y + 0.17) / 0.07);
			return { std::min(1.0 - iris * 0.38 - pupil * 0.56 + shine, 1.0), inside(lid - std::abs(y)) };
		}
		default:
			return {};
	}
}

uint8_t to_byte(double value) {
	return (uint8_t)(std::clamp(value, 0.0, 1.0) * 255.0 + 0.5);
}

} // namespace

// Octaves of random grids.
std::vector<float> look_cloud2d(int size, int cells, int octaves, uint64_t seed) {
	std::vector<float> out((size_t)size * size, 0.0f);
	double weight = 0.5;
	for (int octave = 0; octave < octaves; ++octave, cells *= 2, weight *= 0.5) {
		const auto corner = [&](int x, int y) {
			const uint64_t at = (uint64_t)(y % cells) * 4096u + (uint64_t)(x % cells) + (uint64_t)octave * 104729u + seed * 7919u;
			return (double)(shot_roll_mix64(at) >> 40) / 16777215.0;
		};
		for (int y = 0; y < size; ++y) {
			const double v = (double)y * cells / size;
			const int row = (int)v;
			const double fy = step_between(0.0, 1.0, v - row);
			for (int x = 0; x < size; ++x) {
				const double u = (double)x * cells / size;
				const int column = (int)u;
				const double fx = step_between(0.0, 1.0, u - column);
				const double top = corner(column, row) + (corner(column + 1, row) - corner(column, row)) * fx;
				const double bottom = corner(column, row + 1) + (corner(column + 1, row + 1) - corner(column, row + 1)) * fx;
				out[(size_t)y * size + x] += (float)(weight * (top + (bottom - top) * fy));
			}
		}
	}
	const auto [low, high] = std::minmax_element(out.begin(), out.end());
	const float from = *low;
	const float range = std::max(*high - from, 1e-6f);
	for (float &value : out) {
		value = (value - from) / range;
	}
	return out;
}

std::vector<uint8_t> LookShapes2D::paint() {
	const std::vector<float> n = look_cloud2d(TILE, 3, 4, 11);
	const std::vector<float> n2 = look_cloud2d(TILE, 5, 4, 23);
	std::vector<uint8_t> pixels;
	pixels.reserve((size_t)(TILE * TILE * COLUMNS * ROWS * 2));
	for (int y = 0; y < TILE * ROWS; ++y) {
		for (int x = 0; x < TILE * COLUMNS; ++x) {
			const size_t at = (size_t)(y % TILE) * TILE + (size_t)(x % TILE);
			const Spot spot = spot_at(y / TILE * COLUMNS + x / TILE, (x % TILE + 0.5) / TILE * 2.0 - 1.0, (y % TILE + 0.5) / TILE * 2.0 - 1.0, n[at], n2[at]);
			pixels.push_back(to_byte(spot.light));
			pixels.push_back(to_byte(spot.alpha));
		}
	}
	return pixels;
}

} // namespace BlastBullets2D
