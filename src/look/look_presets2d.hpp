#pragma once

#include "data/effect_layer_data2d.hpp"
#include "look/look_burst2d.hpp"

#include <initializer_list>
#include <utility>

namespace BlastBullets2D {

// Builds BulletLook2D's presets out of ordinary layers and bursts: everything
// a preset does, a user can do in the inspector.
class LookPresets2D {
public:
	TypedArray<LookLayer2D> layers;
	TypedArray<LookBurst2D> bursts;
	bool afterglow = true;

	static LookPresets2D make(int preset);
	// What BulletStatus2D's presets throw off a target, and the parts of
	// BulletExplosion2D's.
	static TypedArray<LookBurst2D> make_status_bursts(int preset);
	static TypedArray<LookBurst2D> make_explosion_bursts(int preset);
	// Everything the shader would be told of them, in one number.
	static uint64_t fingerprint(const TypedArray<LookLayer2D> &layers, const TypedArray<LookBurst2D> &bursts, bool afterglow);
	// The preset these layers and bursts are (0: none).
	static int matching(const TypedArray<LookLayer2D> &layers, const TypedArray<LookBurst2D> &bursts, bool afterglow);
	static String name_of(int preset);
	static StringName constant_of(int preset);
	static String menu_hint();

private:
	static constexpr int64_t ON_SPAWN = 1 << EFFECT_ON_SPAWN;
	static constexpr int64_t ON_HIT = 1 << EFFECT_ON_ANY_HIT;
	static constexpr int64_t ON_BOUNCE = 1 << EFFECT_ON_BOUNCE;
	static constexpr int64_t ON_END = 1 << EFFECT_ON_LIFETIME_OVER | 1 << EFFECT_ON_CLEAR;

	using Ramp = std::initializer_list<std::pair<float, Color>>;
	// Where layers go: into the look, or into the burst being built.
	LookBurst2D *open_burst = nullptr;

	void add(const Ref<LookLayer2D> &layer, const Ramp &ramp, double brightness, double glow);
	LookBody2D &body(int picture, double size, const Ramp &ramp, double brightness = 1.0, double glow = 0.8);
	LookTail2D &tail(double length, double width, const Ramp &ramp, double brightness = 1.0, double glow = 0.8);
	LookParticles2D &particles(int picture, int count, double life_sec, double size, double end_size, const Ramp &ramp, double brightness = 1.0, double glow = 0.8);
	LookSatellites2D &satellites(int picture, int count, double size, double radius, double orbit_degrees, const Ramp &ramp, double brightness = 1.0, double glow = 0.6);
	LookBurst2D &burst(int64_t triggers, double flash_sec = 0.15, double flash_from = 0.6, double flash_to = 1.4);

	// Particles of a burst: full size at once, thrown and braked.
	LookParticles2D &thrown(int picture, int count, double life_sec, double size, double end_size, const Ramp &ramp, double speed, double drag, double brightness = 1.0, double glow = 0.8);

	void fire(int preset);
	void frost(int preset);
	void poison(int preset);
	void lightning(int preset);
	void magic(int preset);
	void water(int preset);
	void haze(int preset);
	void machine(int preset);
	void curtain(int preset);
	// look_presets_elements2d.cpp
	void earth(int preset);
	void flow(int preset);
	void storm(int preset);
	// look_presets_things2d.cpp
	void metal(int preset);
	void sound(int preset);
	void joy(int preset);
	void omen(int preset);
	void status(int preset); // look_presets_status2d.cpp
	void explosion(int preset); // look_presets_explosions2d.cpp
};

} // namespace BlastBullets2D
