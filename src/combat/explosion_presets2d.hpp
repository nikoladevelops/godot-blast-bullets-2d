#pragma once

#include "combat/bullet_explosion2d.hpp"

namespace BlastBullets2D {

// Builds BulletExplosion2D's presets out of its ordinary properties.
struct ExplosionPresets2D {
	static BulletExplosion2D::Settings make(int preset);
	static String name_of(int preset);
	static StringName constant_of(int preset);
	static String menu_hint();
};

} // namespace BlastBullets2D
