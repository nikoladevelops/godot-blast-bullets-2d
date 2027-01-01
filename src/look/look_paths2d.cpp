#include "look/look_paths2d.hpp"

#include "look/look_layer2d.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/typed_array.hpp>

#include <algorithm>
#include <cstring>

using namespace godot;

namespace BlastBullets2D {

namespace {
// The longest something stays in the air spans this many samples: the few left
// over are what the newest ones are bent with.
constexpr double SAMPLES_IN_USE = 28.0;
constexpr int FASTEST_RATE = 60;
} // namespace

LookPaths2D::~LookPaths2D() {
	RenderingServer *rs = RenderingServer::get_singleton();
	if (texture.is_valid() && rs != nullptr) {
		rs->free_rid(texture);
	}
}

// A whole number of samples per second: the shader's clock starts over every
// LOOK_CLOCK_SEC2D seconds, and the ring must not notice.
void LookPaths2D::set_window(double window_sec) {
	const int wanted = window_sec > 0.0 ? std::clamp((int)(SAMPLES_IN_USE / window_sec), 1, FASTEST_RATE) : 0;
	if (wanted != rate) {
		rate = wanted;
		clear();
	}
}

void LookPaths2D::clear() {
	++epoch;
	taken = 0;
	free_rows.clear();
	starts.clear();
	layers.clear();
	texels.clear();
	width = 0;
	height = 0;
	news = 0;
	is_new_size = false;
}

void LookPaths2D::grow() {
	const int rows_before = height * width;
	// Mobile GPUs can pad each layer to 16 lines. Keep the same linear row
	// numbers and double the shorter side so neither hits the texture limit.
	if (width == 0) {
		width = height = 16;
	} else if (width == height) {
		width *= 2;
	} else {
		height *= 2;
	}
	const int64_t bytes = (int64_t)height * width * 2 * (int64_t)sizeof(float);
	layers.resize((size_t)LAYERS);
	texels.assign((size_t)LAYERS, nullptr);
	for (PackedByteArray &some : layers) {
		const int64_t before = some.size();
		some.resize(bytes);
		std::memset(some.ptrw() + before, 0, (size_t)(bytes - before));
	}
	starts.resize((size_t)(height * width));
	for (int row = height * width - 1; row >= std::max(rows_before, 1); --row) { // row 0 is nobody's
		free_rows.push_back((uint32_t)row);
	}
	is_new_size = true;
}

uint32_t LookPaths2D::begin(const Vector2 &place, float clock_sec) {
	if (rate == 0) {
		return 0;
	}
	if (free_rows.empty()) {
		if ((uint32_t)(height * width) > ROW_MASK / 2) {
			return 0; // two million bullets in one look: the rest leaves nothing behind
		}
		grow();
	}
	const uint32_t row = free_rows.back();
	free_rows.pop_back();
	++taken;
	// Its ring begins at the layer everybody writes now: one upload for all.
	const int sample = (int)std::floor(clock_sec * (float)rate);
	const uint32_t shift = (uint32_t)(newest_layer - sample) & 31u;
	const uint32_t code = row | shift << 22;
	starts[row] = { clock_sec, 1.0f };
	write_start(code);
	write(code, sample, place);
	return code;
}

uint32_t LookPaths2D::jump(uint32_t code, const Vector2 &place, float clock_sec) {
	if (code == 0) {
		return 0;
	}
	Start &start = starts[row_of(code)];
	if (clock_sec > start.clock_sec) { // a second jump at one moment only corrects the first
		start.clock_sec = clock_sec;
		code |= HAS_OLDER;
		write_start(code);
	}
	write(code, (int)std::floor(clock_sec * (float)rate), place);
	return code;
}

void LookPaths2D::end(uint32_t code, uint32_t of_epoch) {
	if (code != 0 && of_epoch == epoch) {
		free_rows.push_back(code & ROW_MASK);
		--taken;
	}
}

void LookPaths2D::set_share(uint32_t code, float share) {
	starts[row_of(code)].share = share;
	write_start(code);
}

void LookPaths2D::turn_clock_back(uint32_t code, float by_sec) {
	if (code != 0) {
		Start &start = starts[row_of(code)];
		start.clock_sec = std::max(start.clock_sec - by_sec, -2.0f * by_sec);
		write_start(code);
	}
}

void LookPaths2D::write_start(uint32_t code) {
	const Start &start = starts[row_of(code)];
	float *at = layer(SAMPLES) + row_of(code) * 2;
	at[0] = start.clock_sec;
	at[1] = start.share;
}

void LookPaths2D::show_to_samplers() const {
	if (texture.is_valid()) {
		for (const RID &material : samplers) {
			RenderingServer::get_singleton()->material_set_param(material, "bb_paths", texture);
		}
	}
}

void LookPaths2D::upload() {
	if (!has_news()) {
		return;
	}
	RenderingServer *rs = RenderingServer::get_singleton();
	const auto image_of = [this](int index) {
		return Image::create_from_data(width, height, false, Image::FORMAT_RGF, layers[(size_t)index]);
	};
	if (is_new_size) {
		TypedArray<Image> images;
		for (int i = 0; i < LAYERS; ++i) {
			images.push_back(image_of(i));
		}
		const RID old = texture;
		texture = rs->texture_2d_layered_create(images, RenderingServer::TEXTURE_LAYERED_2D_ARRAY);
		show_to_samplers();
		if (old.is_valid()) {
			rs->free_rid(old);
		}
	} else {
		for (int i = 0; i < LAYERS; ++i) {
			if (news & 1ull << i) {
				rs->texture_2d_update(texture, image_of(i), i);
			}
		}
	}
	news = 0;
	is_new_size = false;
	std::fill(texels.begin(), texels.end(), nullptr); // Godot holds the images: the next write is to a copy
}

// Two half floats (the Compatibility renderer keeps INSTANCE_CUSTOM as such) of
// 14 bits each, none of them near zero or infinity.
void LookPaths2D::write_code(float *out, uint32_t code) {
	const auto packed = [](uint32_t bits) {
		const uint32_t half = bits + 1024u; // exponent 1..16
		return std::ldexp(1.0f + (float)(half & 1023u) / 1024.0f, (int)(half >> 10) - 15);
	};
	out[0] = packed(code & 0x3FFFu);
	out[1] = packed(code >> 14 & 0x3FFFu);
}

Vector2 LookPaths2D::place_at(uint32_t code, const Vector2 &head, float clock_sec, float moment) const {
	if (code == 0 || rate == 0) {
		return head;
	}
	const size_t row = row_of(code);
	const auto sample = [&](int k) {
		const float *at = reinterpret_cast<const float *>(layers[(size_t)((uint32_t)(k + (int)(code >> 22 & 31u)) & 31u)].ptr()) + row * 2;
		return Vector2(at[0], at[1]);
	};
	const float start = starts[row].clock_sec;
	float end = clock_sec * (float)rate;
	int last = (int)std::floor(end - 0.08f);
	int first = std::max((int)std::floor(start * (float)rate), last - SAMPLES + 2);
	last = std::max(last, first);
	Vector2 tip = head;
	if ((code & HAS_OLDER) != 0 && moment < start) { // left before the jump
		first = last - SAMPLES + 2;
		last = std::max((int)std::floor(start * (float)rate) - 1, first);
		end = (float)last;
		tip = sample(last);
	}
	const float at = std::clamp(moment * (float)rate, (float)first, end);
	int k = std::min((int)std::floor(at), last);
	const bool to_tip = k >= last;
	const float h = to_tip ? std::max(end - (float)k, 0.01f) : 1.0f;
	const Vector2 p0 = sample(k);
	const Vector2 p1 = to_tip ? tip : sample(k + 1);
	const Vector2 line = (p1 - p0) / h;
	const Vector2 m0 = k > first ? (p1 - sample(k - 1)) / (h + 1.0f) : line;
	const Vector2 m1 = to_tip ? line * 2.0f - m0 : (k + 1 < last ? (sample(k + 2) - p0) * 0.5f : (tip - p0) / (end - (float)k));
	const float u = std::clamp((at - (float)k) / h, 0.0f, 1.0f);
	const Vector2 a = m0 * h;
	const Vector2 b = m1 * h;
	const Vector2 d = p1 - p0;
	return p0 + (a + (d * 3.0f - a * 2.0f - b + (a + b - d * 2.0f) * u) * u) * u;
}

} // namespace BlastBullets2D
