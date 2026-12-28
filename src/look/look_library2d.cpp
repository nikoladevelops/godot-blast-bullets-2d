#include "look/look_library2d.hpp"

#include "patterns/shot_randomizer2d.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int TILE = 64;
constexpr int COLUMNS = 4;
constexpr int NOISE = 128;
constexpr double TURN = 6.283185307179586;

double step_between(double from, double to, double x) {
	const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

double bell(double x) {
	return std::exp(-x * x);
}

// Smooth noise that repeats after `size` pixels: octaves of random grids.
std::vector<float> cloud(int size, int cells, int octaves, uint64_t seed) {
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

struct Spot {
	double light = 1.0;
	double alpha = 0.0;
};

// One point of a tile (x, y in -1..1), in the order of the atlas:
// LookLayer2D.Picture 2..9, then 20 and up.
Spot spot_at(int tile, double x, double y, double n, double n2) {
	const double d = std::hypot(x, y);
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
			const double edge = (wide - std::abs(y)) * TILE / 4.0 + 0.5;
			return { y + 0.25 * x < 0.0 ? 1.0 : 0.62, std::abs(x) < 1.0 ? std::clamp(edge, 0.0, 1.0) : 0.0 };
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
			double angle = std::fmod(std::atan2(y, x) + TURN * 2.0, TURN / 6.0);
			angle = std::min(angle, TURN / 6.0 - angle);
			const double along = d * std::cos(angle);
			const double aside = d * std::sin(angle);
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
			const double edge = (wide - std::abs(y)) * TILE / 4.0 + 0.5;
			const double vein = bell(y / 0.05) * 0.35 + bell((std::fmod(std::abs(x * 3.0 - std::abs(y) * 2.0 + 6.0), 1.0) - 0.5) / 0.12) * 0.12;
			return { (y < 0.0 ? 1.0 : 0.78) - vein, std::abs(x) < 0.98 ? std::clamp(edge, 0.0, 1.0) : 0.0 };
		}
		default:
			return {};
	}
}

uint8_t to_byte(double value) {
	return (uint8_t)(std::clamp(value, 0.0, 1.0) * 255.0 + 0.5);
}

Ref<ImageTexture> with_mipmaps(int size, const PackedByteArray &pixels) {
	Ref<Image> image = Image::create_from_data(size, size, false, Image::FORMAT_RG8, pixels);
	image->generate_mipmaps();
	return ImageTexture::create_from_image(image);
}

} // namespace

std::shared_ptr<LookLibrary2D> LookLibrary2D::get() {
	static std::weak_ptr<LookLibrary2D> shared;
	std::shared_ptr<LookLibrary2D> library = shared.lock();
	if (!library) {
		library = std::shared_ptr<LookLibrary2D>(new LookLibrary2D());
		shared = library;
	}
	return library;
}

const Ref<ImageTexture> &LookLibrary2D::shapes() {
	if (shapes_texture.is_null()) {
		const std::vector<float> n = cloud(TILE, 3, 4, 11);
		const std::vector<float> n2 = cloud(TILE, 5, 4, 23);
		constexpr int SIZE = TILE * COLUMNS;
		PackedByteArray pixels;
		pixels.resize((int64_t)SIZE * SIZE * 2);
		uint8_t *to = pixels.ptrw();
		for (int y = 0; y < SIZE; ++y) {
			for (int x = 0; x < SIZE; ++x) {
				const int inside = (y % TILE) * TILE + x % TILE;
				const Spot spot = spot_at(y / TILE * COLUMNS + x / TILE, (x % TILE + 0.5) / TILE * 2.0 - 1.0, (y % TILE + 0.5) / TILE * 2.0 - 1.0, n[inside], n2[inside]);
				*to++ = to_byte(spot.light);
				*to++ = to_byte(spot.alpha);
			}
		}
		shapes_texture = with_mipmaps(SIZE, pixels);
	}
	return shapes_texture;
}

const Ref<ImageTexture> &LookLibrary2D::noise() {
	if (noise_texture.is_null()) {
		const std::vector<float> rough = cloud(NOISE, 4, 4, 3);
		const std::vector<float> fine = cloud(NOISE, 8, 3, 31);
		PackedByteArray pixels;
		pixels.resize((int64_t)NOISE * NOISE * 2);
		uint8_t *to = pixels.ptrw();
		for (size_t i = 0; i < rough.size(); ++i) {
			*to++ = to_byte(rough[i]);
			*to++ = to_byte(fine[i]);
		}
		noise_texture = with_mipmaps(NOISE, pixels);
	}
	return noise_texture;
}

Ref<Shader> LookLibrary2D::shader(const LookFeatures2D &features) {
	const uint64_t key = features.key();
	const Ref<Shader> *known = shaders.getptr(key);
	if (known != nullptr) {
		return *known;
	}
	Ref<Shader> made;
	made.instantiate();
	made->set_code(look_shader_code2d(features));
	shaders.insert(key, made);
	return made;
}

} // namespace BlastBullets2D
