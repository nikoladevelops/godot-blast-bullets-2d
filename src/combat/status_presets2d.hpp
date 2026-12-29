#pragma once

#include "combat/bullet_status2d.hpp"

namespace BlastBullets2D {

// Builds BulletStatus2D's presets out of its ordinary properties.
struct StatusPresets2D {
	static BulletStatus2D::Settings make(int preset);
	static String name_of(int preset);
	static StringName constant_of(int preset);
	static String menu_hint();
};

} // namespace BlastBullets2D
