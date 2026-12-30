#pragma once

// Pictures cut out of a sheet (AtlasTexture frames) for characters: 500 mobs
// of 6 kinds cut each frame once, not 500 times. Nobody owns them but their
// users: a picture is freed with the last character that holds it. (The
// factory's FrameTextureCache2D keeps its own; a character may have no factory
// when its frames are assigned.)

#include "sprite/frame_image2d.hpp"

#include <godot_cpp/classes/texture2d.hpp>

#include <memory>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

using SharedFrame2D = std::shared_ptr<const Ref<Texture2D>>;

// What a mesh draw shows for `source` (FrameTextureCache2D::build_drawable),
// cut anew when its region, margin, atlas or size changed. What it had to cut
// or share is added to `r_holds`: it lives as long as that. Any thread may ask
// (scenes are built on worker threads): nothing of Godot runs under the lock.
Ref<Texture2D> shared_drawable2d(const Ref<Texture2D> &source, FrameImageReader2D &reader, std::vector<SharedFrame2D> &r_holds);

} // namespace BlastBullets2D
