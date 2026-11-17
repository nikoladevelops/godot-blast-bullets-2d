#pragma once

#include "data/bullet_clash2d.hpp"
#include <godot_cpp/classes/ref.hpp>

#include <cstdint>

namespace BlastBullets2D {
using namespace godot;

// Who clashes how (BulletClash2D): a spawner owns one and shares it with
// every volley and laser it armed (edits, a new resource and the switch reach
// what is in flight; orphans keep it), BulletVolley2D.clash_join and
// LaserVolley2D.clash_join give their own.
struct ClashConfig2D {
	Ref<BulletClash2D> clash;
	bool enabled = true;
};

} // namespace BlastBullets2D
