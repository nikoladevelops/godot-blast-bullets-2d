#pragma once

#include "look/look_renderer2d.hpp"

#include <godot_cpp/classes/material.hpp>
#include <godot_cpp/classes/mesh.hpp>

#include <algorithm>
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
		uint32_t path = 0; // where it flew (LookPaths2D), 0: its look leaves nothing behind
		uint16_t seed = 0; // 0..LOOK_SEEDS2D - 1
		uint32_t clock_turns = 0; // completed turns of the shader clock
	};
	std::shared_ptr<LookStage2D> stage; // null: this life wears no look
	std::vector<Bullet> bullets;
	// What the volley shows without a look. Null: its own quad, no material.
	Ref<Mesh> plain_mesh;
	Ref<Material> plain_material;
	uint32_t path_epoch = 0; // whose paths these are
	bool turned = false; // a bullet's axes changed in the last tick

	~VolleyLook2D() { end_paths(); }
	int count_paths() const {
		if (stage == nullptr || path_epoch != stage->paths.get_epoch()) {
			return 0;
		}
		return (int)std::count_if(bullets.begin(), bullets.end(), [](const Bullet &bullet) { return bullet.path != 0; });
	}
	// An edit of the look may void every path: from then on nobody holds one of
	// the old, their rows are somebody else's.
	void catch_up_paths() {
		if (stage != nullptr && path_epoch != stage->paths.get_epoch()) {
			path_epoch = stage->paths.get_epoch();
			for (Bullet &bullet : bullets) {
				bullet.path = 0;
			}
		}
	}
	void end_path(Bullet &bullet) {
		catch_up_paths();
		stage->paths.end(bullet.path, path_epoch);
		bullet.path = 0;
	}
	void end_paths() {
		if (stage == nullptr) {
			return;
		}
		catch_up_paths();
		if (stage->paths.is_used()) {
			for (Bullet &bullet : bullets) {
				end_path(bullet);
			}
		}
	}
};

} // namespace BlastBullets2D
