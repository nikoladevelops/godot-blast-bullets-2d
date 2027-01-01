#pragma once

#include "look/look_shader2d.hpp"

#include <godot_cpp/classes/image_texture.hpp>
#include <godot_cpp/classes/shader.hpp>
#include <godot_cpp/classes/shader_include.hpp>

#include <map>
#include <memory>
#include <set>
#include <unordered_map>
#include <utility>
#include <vector>

namespace BlastBullets2D {

// What every look shares: the atlas of small pictures, the noise and the
// compiled shaders (one per set of features, one per piece of own code). Made
// with the first look and kept until the plugin is unloaded: compiling them
// again for every level (or after a reset) cost 15 to 25 ms per look.
class LookLibrary2D {
public:
	static const std::shared_ptr<LookLibrary2D> &get();
	static void forget(); // the plugin is unloaded: nothing outlives Godot

	const godot::Ref<godot::ImageTexture> &shapes();
	const godot::Ref<godot::ImageTexture> &noise();
	const godot::Ref<godot::ImageTexture> &status_reference(bool overlay);
	godot::Ref<godot::Shader> shader(const LookFeatures2D &features, const LookOwnCode2D &own);
	// LaserBodyLook2D's (laser_body_shader2d.hpp).
	godot::Ref<godot::Shader> laser_body_shader(int pattern, bool adds, bool hue);
	godot::Ref<godot::Shader> flash_shader();
	// BulletStatus2D's (combat/status_shader2d.hpp); `own`: the users' surfaces.
	// For a picture it holds every surface asked for so far in this game: what was
	// made ready in a level can be mixed without a new shader. A shell shows one.
	godot::Ref<godot::Shader> status_shader(bool shell, const std::vector<godot::String> &own, uint32_t surfaces);
	uint32_t get_picture_surfaces() const { return picture_surfaces; }
	const godot::Ref<godot::Shader> &get_picture_shader() const { return picture_shader; }
	int shader_count() const { return (int)(shaders.size() + own_shaders.size()); }

	// Whether Godot could compile it (own code may be wrong).
	static bool is_working(const godot::Ref<godot::Shader> &shader);
	// Code known not to compile: tried once, not for every part of every look.
	void give_up_on(const godot::String &code);
	bool has_given_up_on(const godot::String &code) const { return given_up.count(code) != 0; }
	// One error per piece of code and what is wrong with it.
	void complain(const godot::Ref<godot::ShaderInclude> &code, const godot::String &what, const char *whose = "BulletLook2D");

private:
	godot::Ref<godot::Shader> own_shader(const godot::String &code);
	godot::Ref<godot::ImageTexture> shapes_texture;
	godot::Ref<godot::ImageTexture> noise_texture;
	godot::Ref<godot::ImageTexture> status_references[2];
	std::map<std::pair<uint64_t, uint64_t>, godot::Ref<godot::Shader>> shaders;
	std::map<int, godot::Ref<godot::Shader>> laser_body_shaders;
	godot::Ref<godot::Shader> flash;
	godot::Ref<godot::Shader> picture_shader; // of the statuses, with picture_surfaces
	uint32_t picture_surfaces = 0;
	std::map<uint32_t, godot::Ref<godot::Shader>> shell_shaders;
	std::map<godot::String, godot::Ref<godot::Shader>> own_shaders; // by their code
	std::set<godot::String> given_up;
	std::unordered_map<uint64_t, uint32_t> complained; // ShaderInclude id -> what was said last
};

} // namespace BlastBullets2D
