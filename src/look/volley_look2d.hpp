#pragma once

#include "look/look_renderer2d.hpp"

#include <memory>
#include <vector>

namespace BlastBullets2D {

// What a volley keeps of its bullets while it wears a BulletLook2D
// (bullet_volley/bullet_volley2d_look.cpp). The storage stays with the volley
// from life to life, the look does not.
struct VolleyLook2D {
	struct Bullet {
		Vector2 last; // where it was drawn from
		Vector2 step; // the px it moved in its last tick
		Vector2 wake; // its velocity, eased
		float clock_sec = 0.0f; // bullet time, starts over at LOOK_CLOCK_SEC2D
		uint16_t seed = 0; // 0..LOOK_SEEDS2D - 1
		uint8_t steady = 0; // how evenly it turns, 0..3 (3 also in straight flight)
		bool is_old = false; // its clock has started over
	};
	std::shared_ptr<LookStage2D> stage; // null: this life wears no look
	std::vector<Bullet> bullets;
	bool turned = false; // a bullet's axes changed in the last tick
};

} // namespace BlastBullets2D
