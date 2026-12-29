#pragma once

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/string.hpp>

#include <cstdint>
#include <cstring>

namespace BlastBullets2D {

// Many values mixed into one number: two resources with the same one are the
// same. Tells presets apart; never saved.
struct Fingerprint2D {
	uint64_t value = 1469598103934665603ull;

	void add(uint64_t bits) {
		value = (value ^ bits) * 1099511628211ull;
		value ^= value >> 29;
	}
	void add(double number) {
		uint64_t bits = 0;
		std::memcpy(&bits, &number, sizeof bits);
		add(bits);
	}
	void add(int number) { add((uint64_t)(int64_t)number); }
	void add(bool on) { add((uint64_t)(on ? 1 : 0)); }
	void add(uint32_t number) { add((uint64_t)number); }
	void add(const godot::Color &color) {
		add((double)color.r);
		add((double)color.g);
		add((double)color.b);
		add((double)color.a);
	}
	void add(const godot::String &text) { add((uint64_t)text.hash() << 1 | 1); }
};

} // namespace BlastBullets2D
