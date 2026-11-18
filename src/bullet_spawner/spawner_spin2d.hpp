#pragma once

#include <godot_cpp/core/math.hpp>

namespace BlastBullets2D {
using namespace godot;

// HOW a spawner's shot frame turns over time (the Spin group): Continuous
// turns at a signed speed forever, Oscillate swings +-amplitude at a
// frequency. Holds the settings and the runtime angle and phase clock
// (never stored); the angle is what every shot and the preview turn the
// pattern by. Settings are trusted here: the spawner validates them (its
// error texts name its class).
struct SpawnerSpin2D {
	// Serialized ids (PatternSpawner2D.spin_mode): never renumber.
	enum Mode : int {
		CONTINUOUS = 0,
		OSCILLATE = 1,
	};

	bool enabled = false;
	double speed_deg_per_sec = 90.0;
	int mode = CONTINUOUS;
	double amplitude_deg = 45.0;
	double frequency_hz = 0.5;
	bool random_start_phase = false;

	// Runtime state: the angle shots use (degrees) and the oscillation phase
	// (a fraction of one swing, [0, 1)). A phase, not a time: a frequency
	// change keeps the swing where it is (a time wrapped by the new period
	// jumped), and a frequency of 0 holds it.
	double angle_deg = 0.0;
	double phase = 0.0;

	// Advances the angle by delta seconds of the spawner's clock.
	void advance(double delta) {
		if (mode == OSCILLATE) {
			const double step = frequency_hz * delta;
			if (Math::is_finite(step)) {
				// Wrapped to one swing: an unbounded clock loses sin()
				// precision after hours of spinning.
				phase = Math::fposmod(phase + step, 1.0);
			}
			const double angle = amplitude_deg * Math::sin(Math::TAU * phase);
			if (Math::is_finite(angle) && Math::is_finite(phase)) {
				angle_deg = angle;
			} else {
				phase = 0.0; // an overflowed phase restarts (never a NaN angle for good)
			}
		} else {
			// Any finite time_scale is accepted: a step that overflows holds the
			// angle (fposmod of INF is NaN, and NaN would stick forever).
			const double step = speed_deg_per_sec * delta;
			if (Math::is_finite(step)) {
				angle_deg = Math::fposmod(angle_deg + step, 360.0);
			}
		}
	}

	// Back to the start: angle and clock 0.
	void reset() {
		angle_deg = 0.0;
		phase = 0.0;
	}

	// Starts at a point of the turn: `unit` in [0, 1) of a full turn
	// (Continuous) or of the oscillation period (Oscillate).
	void start_at_phase(double unit) {
		if (mode == OSCILLATE) {
			phase = Math::fposmod(unit, 1.0); // a point inside the swing
			angle_deg = amplitude_deg * Math::sin(Math::TAU * phase);
			return;
		}
		angle_deg = 360.0 * unit;
	}
};

} // namespace BlastBullets2D
