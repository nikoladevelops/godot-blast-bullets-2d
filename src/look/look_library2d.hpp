#pragma once

#include "look/look_shader2d.hpp"

#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/templates/hash_map.hpp>

#include <memory>

namespace BlastBullets2D {

// What every look shares: the atlas of small pictures, the noise and the
// compiled shaders (one per set of features). Made by the first factory that
// draws a look and gone with the last one, so nothing outlives Godot.
class LookLibrary2D {
public:
	static std::shared_ptr<LookLibrary2D> get();

	const godot::Ref<godot::ImageTexture> &shapes();
	const godot::Ref<godot::ImageTexture> &noise();
	godot::Ref<godot::Shader> shader(const LookFeatures2D &features);
	int shader_count() const { return (int)shaders.size(); }

private:
	godot::Ref<godot::ImageTexture> shapes_texture;
	godot::Ref<godot::ImageTexture> noise_texture;
	godot::HashMap<uint64_t, godot::Ref<godot::Shader>> shaders;
};

} // namespace BlastBullets2D
