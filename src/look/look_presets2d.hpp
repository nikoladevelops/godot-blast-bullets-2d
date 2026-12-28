#pragma once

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
	// The preset these layers and bursts are (0: none).
	static int matching(const TypedArray<LookLayer2D> &layers, const TypedArray<LookBurst2D> &bursts, bool afterglow);
	static String name_of(int preset);
	static StringName constant_of(int preset);
	static String menu_hint();

private:
	using Ramp = std::initializer_list<std::pair<float, Color>>;
	// Where layers go: into the look, or into the burst being built.
	LookBurst2D *open_burst = nullptr;

	void add(const Ref<LookLayer2D> &layer, const Ramp &ramp, double brightness, double glow);
	LookBody2D &body(int picture, double size, const Ramp &ramp, double brightness = 1.0, double glow = 0.8);
	LookTail2D &tail(double length, double width, const Ramp &ramp, double brightness = 1.0, double glow = 0.8);
	LookParticles2D &particles(int picture, int count, double life_sec, double size, double end_size, const Ramp &ramp, double brightness = 1.0, double glow = 0.8);
	LookSatellites2D &satellites(int picture, int count, double size, double radius, double orbit_degrees, const Ramp &ramp, double brightness = 1.0, double glow = 0.6);
	LookBurst2D &burst(int64_t triggers, double flash_sec = 0.15, double flash_from = 0.6, double flash_to = 1.4);

	void fire(int preset);
	void frost(int preset);
	void poison(int preset);
	void lightning(int preset);
	void magic(int preset);
	void water(int preset);
	void haze(int preset);
	void machine(int preset);
	void curtain(int preset);
};

} // namespace BlastBullets2D
