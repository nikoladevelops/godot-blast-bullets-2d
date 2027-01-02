#include "look/look_library2d.hpp"

#include "combat/status_shader2d.hpp"
#include "look/laser_body_shader2d.hpp"
#include "look/look_shapes2d.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/packed_byte_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <vector>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int NOISE = 128;
std::shared_ptr<LookLibrary2D> shared;

Ref<ImageTexture> with_mipmaps(int width, int height, const PackedByteArray &pixels) {
	Ref<Image> image = Image::create_from_data(width, height, false, Image::FORMAT_RG8, pixels);
	image->generate_mipmaps();
	return ImageTexture::create_from_image(image);
}

} // namespace

const std::shared_ptr<LookLibrary2D> &LookLibrary2D::get() {
	if (!shared) {
		shared.reset(new LookLibrary2D());
	}
	return shared;
}

void LookLibrary2D::forget() {
	shared.reset();
}

const Ref<ImageTexture> &LookLibrary2D::shapes() {
	if (shapes_texture.is_null()) {
		const std::vector<uint8_t> painted = LookShapes2D::paint();
		PackedByteArray pixels;
		pixels.resize((int64_t)painted.size());
		std::copy(painted.begin(), painted.end(), pixels.ptrw());
		shapes_texture = with_mipmaps(LookShapes2D::TILE * LookShapes2D::COLUMNS, LookShapes2D::TILE * LookShapes2D::ROWS, pixels);
	}
	return shapes_texture;
}

const Ref<ImageTexture> &LookLibrary2D::noise() {
	if (noise_texture.is_null()) {
		const std::vector<float> rough = look_cloud2d(NOISE, 4, 4, 3);
		const std::vector<float> fine = look_cloud2d(NOISE, 8, 3, 31);
		PackedByteArray pixels;
		pixels.resize((int64_t)NOISE * NOISE * 2);
		uint8_t *to = pixels.ptrw();
		for (size_t i = 0; i < rough.size(); ++i) {
			*to++ = (uint8_t)(rough[i] * 255.0f + 0.5f);
			*to++ = (uint8_t)(fine[i] * 255.0f + 0.5f);
		}
		noise_texture = with_mipmaps(NOISE, NOISE, pixels);
	}
	return noise_texture;
}

Ref<Shader> LookLibrary2D::own_shader(const String &code) {
	const auto known = own_shaders.find(code);
	if (known != own_shaders.end()) {
		return known->second;
	}
	// Code that was edited away: nobody draws with it any more.
	for (auto it = own_shaders.begin(); it != own_shaders.end();) {
		it = it->second->get_reference_count() == 1 ? own_shaders.erase(it) : std::next(it);
	}
	Ref<Shader> made;
	made.instantiate();
	made->set_code(code);
	own_shaders.emplace(code, made);
	return made;
}

const Ref<ImageTexture> &LookLibrary2D::status_reference(bool overlay) {
	Ref<ImageTexture> &texture = status_references[overlay ? 1 : 0];
	if (texture.is_null()) {
		Ref<Image> grey = Image::create_empty(1, 1, false, Image::FORMAT_RGBA8);
		grey->set_pixel(0, 0, Color(0.5f, overlay ? 1.0f : 0.0f, 0.0f));
		texture = ImageTexture::create_from_image(grey);
	}
	return texture;
}

Ref<Shader> LookLibrary2D::flash_shader() {
	if (flash.is_null()) {
		flash.instantiate();
		flash->set_code(flash_shader_code2d());
	}
	return flash;
}

Ref<Shader> LookLibrary2D::status_shader(bool shell, const std::vector<String> &own, uint32_t surfaces) {
	if (!own.empty()) {
		return own_shader(status_shader_code2d(shell, own, surfaces));
	}
	if (!shell && (surfaces & ~picture_surfaces) != 0) {
		picture_surfaces |= surfaces;
		picture_shader.unref(); // who draws with it keeps it
	}
	Ref<Shader> &made = shell ? shell_shaders[surfaces] : picture_shader;
	if (made.is_null()) {
		made.instantiate();
		made->set_code(status_shader_code2d(shell, own, shell ? surfaces : picture_surfaces));
	}
	return made;
}

Ref<Shader> LookLibrary2D::shader(const LookFeatures2D &look, const LookOwnCode2D &own) {
	const LookFeatures2D features = look.in_code();
	Ref<Shader> made;
	if (!own.is_empty()) {
		return own_shader(look_shader_code2d(features, own));
	}
	const auto known = shaders.find(features.key());
	if (known != shaders.end()) {
		return known->second;
	}
	made.instantiate();
	made->set_code(look_shader_code2d(features, own));
	shaders.emplace(features.key(), made);
	return made;
}

Ref<Shader> LookLibrary2D::laser_body_shader(int pattern, bool adds, bool hue) {
	Ref<Shader> &made = laser_body_shaders[pattern * 4 + (adds ? 2 : 0) + (hue ? 1 : 0)];
	if (made.is_null()) {
		made.instantiate();
		made->set_code(laser_body_shader_code2d(pattern, adds, hue));
	}
	return made;
}

bool LookLibrary2D::is_working(const Ref<Shader> &shader) {
	return !shader->get_shader_uniform_list().is_empty(); // Godot knows no uniform of a shader it could not read
}

void LookLibrary2D::give_up_on(const String &code) {
	if (code.contains("#include")) {
		return; // may work again without a change of its own
	}
	if (given_up.size() > 256) {
		given_up.clear();
	}
	given_up.insert(code);
}

void LookLibrary2D::complain(const Ref<ShaderInclude> &code, const String &what, const char *whose) {
	uint32_t &last = complained[code->get_instance_id()];
	const uint32_t now = (code->get_code() + what).hash();
	if (last != now) {
		last = now;
		const String path = code->get_path();
		UtilityFunctions::push_error(whose, ": ", path.is_empty() ? String("a shader include") : path, " ", what);
	}
}

} // namespace BlastBullets2D
