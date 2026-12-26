#include "data/lightning_texture2d.hpp"

#include "data/laser_lightning2d.hpp"
#include "patterns/shot_randomizer2d.hpp"

#include <godot_cpp/variant/packed_byte_array.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

namespace {

constexpr int WIDTH = 256;
constexpr int HEIGHT = 64;
constexpr double TURN = 6.283185307179586;

double smooth_step(double from, double to, double x) {
	const double t = std::clamp((x - from) / (to - from), 0.0, 1.0);
	return t * t * (3.0 - 2.0 * t);
}

double random_at(int64_t x, int64_t y) {
	return (double)(shot_roll_mix64((uint64_t)x * 0x9E3779B97F4A7C15ull ^ (uint64_t)(y + 4096)) >> 40) / 16777215.0;
}

// Smooth noise 0..1 that repeats after `columns` cells along the arc.
double noise(double along, double across, int columns) {
	const double x = along * columns;
	const double cell_x = std::floor(x);
	const double cell_y = std::floor(across);
	const double fx = smooth_step(0.0, 1.0, x - cell_x);
	const double fy = smooth_step(0.0, 1.0, across - cell_y);
	const auto corner = [&](int dx, int dy) {
		return random_at(((int64_t)cell_x + dx) % columns, (int64_t)cell_y + dy + columns * 1000);
	};
	const double top = corner(0, 0) + (corner(1, 0) - corner(0, 0)) * fx;
	const double bottom = corner(0, 1) + (corner(1, 1) - corner(0, 1)) * fx;
	return top + (bottom - top) * fy;
}

double cloud(double along, double across) {
	return noise(along, across * 2.0, 8) * 0.5 + noise(along, across * 4.0 + 7.0, 18) * 0.3 + noise(along, across * 8.0 + 31.0, 40) * 0.2;
}

// `out`: 0 on the arc, 1 at the texture's edge.
double soft_line(double out) {
	const double rest = std::max(0.0, 1.0 - out * out);
	return rest * rest * std::exp(-3.0 * out * out);
}

double light_at(int style, double along, double across) {
	const double out = std::abs(across);
	switch (style) {
		case LaserLightning2D::TEXTURE_SHARP:
			return 1.0 - smooth_step(0.62, 0.78, out);
		case LaserLightning2D::TEXTURE_PLASMA:
			return std::min(1.0, soft_line(out * 0.9) * (0.35 + 1.15 * cloud(along, across + 3.0)));
		case LaserLightning2D::TEXTURE_FILAMENTS: {
			double light = 0.28 * soft_line(out);
			for (int k = 0; k < 4; ++k) {
				const double middle = 0.5 * std::sin(TURN * (along * (k + 1) + 0.27 * k)) + 0.18 * std::sin(TURN * (along * (5 - k) + 0.61 * k));
				const double away = (across - middle) / 0.11;
				light += (1.0 - 0.15 * k) * std::exp(-away * away);
			}
			return std::min(1.0, light) * (1.0 - smooth_step(0.8, 1.0, out));
		}
		case LaserLightning2D::TEXTURE_PULSES: {
			const double beat = 0.5 + 0.5 * std::cos(TURN * along * 4.0);
			return soft_line(out) * (0.3 + 0.7 * beat * beat);
		}
		case LaserLightning2D::TEXTURE_FRAYED: {
			const double edge = 0.3 + 0.65 * (0.6 * noise(along, across > 0.0 ? 50.0 : 90.0, 22) + 0.4 * noise(along, across > 0.0 ? 130.0 : 170.0, 58));
			const double inside = std::max(0.0, 1.0 - out / edge);
			return std::min(1.0, 1.35 * smooth_step(0.0, 0.75, inside));
		}
		default:
			return soft_line(out);
	}
}

} // namespace

Ref<Image> make_lightning_image2d(int style) {
	PackedByteArray pixels;
	pixels.resize(WIDTH * HEIGHT * 4);
	uint8_t *to = pixels.ptrw();
	for (int y = 0; y < HEIGHT; ++y) {
		const double across = ((double)y + 0.5) / HEIGHT * 2.0 - 1.0;
		for (int x = 0; x < WIDTH; ++x) {
			const double light = std::clamp(light_at(style, (double)x / WIDTH, across), 0.0, 1.0);
			*to++ = 255;
			*to++ = 255;
			*to++ = 255;
			*to++ = (uint8_t)(light * 255.0 + 0.5);
		}
	}
	Ref<Image> image = Image::create_from_data(WIDTH, HEIGHT, false, Image::FORMAT_RGBA8, pixels);
	image->generate_mipmaps(); // a thin arc shows it many times smaller
	return image;
}

} // namespace BlastBullets2D
