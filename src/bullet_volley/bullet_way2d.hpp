#pragma once

// The straight way every bullet of a volley flew since someone last looked at
// it (the zones, the clash pass: each has its own, noted only while it is
// needed). Noted at the start of a sweep, before anything moves.

#include <godot_cpp/variant/vector2.hpp>

#include <cstdint>
#include <vector>

namespace BlastBullets2D {

class BulletWay2D {
public:
	void begin(const std::vector<godot::Vector2> &places, int p_life, uint64_t p_sweep) {
		// A handler ended the last sweep before anyone looked: both ways are one.
		const bool goes_on = starts(p_life, places.size()) != nullptr && sweep + 1 == p_sweep;
		sweep = p_sweep;
		if (!goes_on) {
			origins = places;
			life = p_life;
			pending = true;
		}
	}
	// Put there by hand: no way led there.
	void jump(int bullet, const godot::Vector2 &place) {
		if (pending && bullet >= 0 && bullet < (int)origins.size()) {
			origins[(size_t)bullet] = place;
		}
	}
	void end() { pending = false; } // looked at, or the life is over
	// Null: none are known.
	const godot::Vector2 *starts(int p_life, size_t bullets) const {
		return pending && life == p_life && origins.size() == bullets ? origins.data() : nullptr;
	}
	bool noted_in(uint64_t p_sweep) const { return sweep == p_sweep; }

private:
	std::vector<godot::Vector2> origins;
	int life = 0;
	uint64_t sweep = 0; // the last one it was noted (or went on) in
	bool pending = false;
};

} // namespace BlastBullets2D
