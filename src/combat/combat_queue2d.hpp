#pragma once

#include "combat/bullet_explosion2d.hpp"
#include "factory/sound_mixer2d.hpp"

#include <cstdint>
#include <memory>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

// An explosion somebody asked for. Its picture is thrown at once; what it does
// (damage, statuses, bullets, fragments: physics and user code) waits for the
// next sweep, or for damage_delay_sec.
struct ExplosionCall2D {
	Ref<BulletExplosion2D> explosion;
	Vector2 position;
	double rotation = 0.0;
	double scale = 1.0;
	Color color = Color(1, 1, 1);
	double damage_scale = 1.0;
	bool gun_mask = false;
	uint32_t collision_mask = 0; // for an explosion without one of its own
	uint64_t source_id = 0; // who caused it: a spawner, a hurtbox, any node
	uint64_t spared_id = 0; // whom it does nothing to
	Variant custom_data; // of whoever set it off, for the game's handlers
	int z_index = 0;
	double left_sec = 0.0;
};

// What a factory still has to do for explosions and delayed bursts, as plain
// data. In world time: a hit-stop holds it.
struct CombatQueue2D {
	struct LateSound {
		Ref<BulletSoundData2D> sound;
		Vector2 position;
		double left_sec = 0.0;
		float volume_offset_db = 0.0f;
		SoundListenerSpec2D listener;
		int volley_amount = 1;
	};
	std::vector<ExplosionCall2D> explosions;
	std::vector<LateSound> sounds;

	bool is_empty() const { return explosions.empty() && sounds.empty(); }
	// Takes out what is due after `delta` more seconds, in the order it came in.
	template <typename T>
	static std::vector<T> take_due(std::vector<T> &from, double delta) {
		std::vector<T> due;
		size_t kept = 0;
		for (size_t i = 0; i < from.size(); ++i) {
			from[i].left_sec -= delta;
			if (from[i].left_sec <= 1e-9) {
				due.push_back(std::move(from[i]));
			} else {
				if (kept != i) {
					from[kept] = std::move(from[i]);
				}
				++kept;
			}
		}
		from.resize(kept);
		return due;
	}
};

} // namespace BlastBullets2D
