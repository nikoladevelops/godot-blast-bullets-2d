#pragma once

#include <godot_cpp/classes/image.hpp>

namespace BlastBullets2D {

// The ready-made strip texture of a LaserLightning2D::TextureStyle: white, its
// alpha is the light. x runs along the arc and repeats without a seam, y runs
// across it.
godot::Ref<godot::Image> make_lightning_image2d(int style);

} // namespace BlastBullets2D
