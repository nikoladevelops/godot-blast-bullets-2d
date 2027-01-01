#include "combat/status_paint2d.hpp"

#include "combat/status_shader2d.hpp"
#include "look/look_library2d.hpp"
#include "look/look_own_code2d.hpp"

#include <godot_cpp/classes/image.hpp>
#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector4_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>
#include <cmath>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int OWN = 100; // the shader's number of the first own surface

// The same fields as the material uniforms, in the order of TEXTURE_INPUTS.
// Keep the texture when the flash ends or the pictures change shaders.
Ref<Image> status_image(int count, const Color &flash) {
	Ref<Image> image = Image::create_empty(2 + 4 * STATUS_LAYERS2D, 1, false, Image::FORMAT_RGBAF);
	image->set_pixel(0, 0, Color((float)count, 0, 0, 0));
	image->set_pixel(1, 0, flash);
	return image;
}

void put_layer(Image &image, int k, int surface, const BulletStatus2D::Settings &s, const Vector4 &state) {
	image.set_pixel(4 * k + 2, 0, Color((float)surface, 0, 0, 0));
	image.set_pixel(4 * k + 3, 0, Color(s.surface_color.r, s.surface_color.g, s.surface_color.b, (float)(s.surface_strength * s.surface_color.a)));
	image.set_pixel(4 * k + 4, 0, Color(s.surface_second_color.r, s.surface_second_color.g, s.surface_second_color.b, (float)s.surface_glow));
	image.set_pixel(4 * k + 5, 0, Color(state.x, state.y, state.z, state.w));
}

void upload(const Ref<ShaderMaterial> &material, const Ref<ShaderMaterial> &overlay, const Ref<Image> &image) {
	Ref<ImageTexture> pixels = material->get_shader_parameter("bb_data");
	if (pixels.is_valid()) {
		pixels->update(image);
		return;
	}
	pixels = ImageTexture::create_from_image(image);
	material->set_shader_parameter("bb_data", pixels);
	material->set_shader_parameter("bb_reference", LookLibrary2D::get()->status_reference(false));
	if (overlay.is_valid()) {
		overlay->set_shader_parameter("bb_data", pixels);
		overlay->set_shader_parameter("bb_reference", LookLibrary2D::get()->status_reference(true));
	}
}

bool is_seen(const ActiveStatus2D &one) {
	const BulletStatus2D::Settings &s = one.status->read();
	return s.surface != BulletStatus2D::SURFACE_NONE && s.surface_strength > 0.0;
}

// The seen ones, at most as many as the shader takes: the newest.
std::vector<const ActiveStatus2D *> seen_of(const StatusStack2D &stack) {
	std::vector<const ActiveStatus2D *> seen;
	for (const ActiveStatus2D &one : stack.all()) {
		if (is_seen(one)) {
			seen.push_back(&one);
		}
	}
	if ((int)seen.size() > STATUS_LAYERS2D) {
		seen.erase(seen.begin(), seen.end() - STATUS_LAYERS2D);
	}
	return seen;
}

bool works(LookLibrary2D &library, bool shell, const std::vector<Ref<ShaderInclude>> &codes) {
	std::vector<String> texts;
	for (const Ref<ShaderInclude> &code : codes) {
		texts.push_back(look_code_of2d(code));
	}
	return LookLibrary2D::is_working(library.status_shader(shell, texts, 0));
}

} // namespace

uint32_t StatusPaint2D::surfaces_of(const BulletStatus2D::Settings &s) {
	const bool inbuilt = s.surface > BulletStatus2D::SURFACE_NONE && s.surface < BulletStatus2D::SURFACE_OWN_SHADER && s.surface_strength > 0.0;
	return 1u << BulletStatus2D::SURFACE_TINT | (inbuilt ? 1u << s.surface : 0u);
}

Ref<Shader> StatusPaint2D::settle(LookLibrary2D &library, bool shell, const std::vector<Ref<BulletStatus2D>> &statuses, std::vector<Ref<ShaderInclude>> &r_own) {
	r_own.clear();
	for (const Ref<BulletStatus2D> &status : statuses) {
		const BulletStatus2D::Settings &s = status->read();
		if (s.surface != BulletStatus2D::SURFACE_OWN_SHADER || s.surface_shader.is_null() || std::find(r_own.begin(), r_own.end(), s.surface_shader) != r_own.end()) {
			continue;
		}
		const Ref<ShaderInclude> code = s.surface_shader;
		if (library.has_given_up_on(look_code_of2d(code))) {
			continue;
		}
		if (!look_code_defines2d(look_code_of2d(code), "status_surface")) {
			library.complain(code, "has no function \"vec4 status_surface(vec4 color, vec2 spot, float time, float amount)\": the status draws Tint.", "BulletStatus2D");
			continue;
		}
		if (!works(library, shell, { code })) {
			library.complain(code, "does not compile (Godot's own message is above): the status draws Tint.", "BulletStatus2D");
			library.give_up_on(look_code_of2d(code));
			continue;
		}
		r_own.push_back(code);
	}
	if (r_own.size() > 1 && !works(library, shell, r_own)) {
		library.complain(r_own.front(), "does not compile together with another own surface (the same name in two of them?): only one of them is drawn.", "BulletStatus2D");
		r_own.resize(1);
	}
	std::vector<String> texts;
	for (const Ref<ShaderInclude> &code : r_own) {
		texts.push_back(look_code_of2d(code));
	}
	uint32_t surfaces = 0;
	for (const Ref<BulletStatus2D> &status : statuses) {
		surfaces |= surfaces_of(status->read());
	}
	return library.status_shader(shell, texts, surfaces);
}

Ref<ShaderMaterial> StatusPaint2D::shell_material(const Ref<BulletStatus2D> &status) {
	LookLibrary2D &library = *LookLibrary2D::get();
	std::vector<Ref<ShaderInclude>> codes;
	const Ref<Shader> shader = settle(library, true, { status }, codes);
	const BulletStatus2D::Settings &s = status->read();
	int surface = s.surface;
	if (surface == BulletStatus2D::SURFACE_OWN_SHADER) {
		surface = codes.empty() ? (int)BulletStatus2D::SURFACE_TINT : OWN;
	}
	Ref<ShaderMaterial> result;
	result.instantiate();
	result->set_shader(shader);
	result->set_shader_parameter("bb_noise", library.noise());
	if (status_uses_texture2d()) {
		const Ref<Image> image = status_image(1, Color(0, 0, 0, 0));
		put_layer(**image, 0, surface, s, Vector4(0, (real_t)s.surface_size, 0, 0));
		upload(result, {}, image);
		return result;
	}
	result->set_shader_parameter("bb_kind", surface);
	result->set_shader_parameter("bb_color", Vector4(s.surface_color.r, s.surface_color.g, s.surface_color.b, (real_t)(s.surface_strength * s.surface_color.a)));
	result->set_shader_parameter("bb_other", Vector4(s.surface_second_color.r, s.surface_second_color.g, s.surface_second_color.b, (real_t)s.surface_glow));
	result->set_shader_parameter("bb_size", s.surface_size);
	return result;
}

uint64_t StatusPaint2D::key_of(const StatusStack2D &stack) {
	uint64_t key = 0;
	for (const ActiveStatus2D &one : stack.all()) {
		const BulletStatus2D::Settings &s = one.status->read();
		if (s.surface == BulletStatus2D::SURFACE_OWN_SHADER && s.surface_shader.is_valid()) {
			key = key * 1099511628211ull + s.surface_shader->get_instance_id() + s.surface_shader->get_code().hash();
		}
	}
	return key;
}

Ref<ShaderMaterial> StatusPaint2D::material_for(const StatusStack2D &stack, const Color &flash) {
	const auto seen = seen_of(stack);
	if (seen.empty() && !(flash.a > 0.0f)) {
		return Ref<ShaderMaterial>();
	}
	LookLibrary2D &library = *LookLibrary2D::get();
	const uint64_t key = seen.empty() ? 0 : key_of(stack);
	uint32_t needed = 0;
	for (const ActiveStatus2D *one : seen) {
		needed |= surfaces_of(one->status->read());
	}
	if (material.is_null() || flash_only != seen.empty() || key != own_key || (needed & ~holds) != 0) {
		flash_only = seen.empty();
		own_key = key;
		Ref<Shader> shader;
		if (flash_only) {
			own.clear();
			holds = 0;
			shader = library.flash_shader();
		} else {
			std::vector<Ref<BulletStatus2D>> statuses;
			for (const ActiveStatus2D &one : stack.all()) {
				statuses.push_back(one.status);
			}
			shader = settle(library, false, statuses, own);
			holds = own.empty() ? library.get_picture_surfaces() : ALL_STATUS_SURFACES2D;
		}
		if (material.is_null()) {
			material.instantiate();
		}
		for (const Ref<ShaderMaterial> &one : { material, overlay_material }) {
			if (one.is_valid()) {
				one->set_shader(shader);
				if (!flash_only) {
					one->set_shader_parameter("bb_noise", library.noise());
				}
			}
		}
	}
	write(seen, flash);
	return material;
}

void StatusPaint2D::write(const std::vector<const ActiveStatus2D *> &seen, const Color &flash) {
	pack(seen, flash);
	const auto surface_number = [this](const BulletStatus2D::Settings &s) {
		if (s.surface != BulletStatus2D::SURFACE_OWN_SHADER) {
			return s.surface;
		}
		const auto at = std::find(own.begin(), own.end(), s.surface_shader);
		return at == own.end() ? (int)BulletStatus2D::SURFACE_TINT : OWN + (int)(at - own.begin());
	};
	if (status_uses_texture2d()) {
		const Ref<Image> image = status_image((int)seen.size(), flash);
		for (size_t k = 0; k < seen.size(); ++k) {
			const ActiveStatus2D &one = *seen[k];
			const BulletStatus2D::Settings &s = one.status->read();
			put_layer(**image, (int)k, surface_number(s), s, Vector4((real_t)(one.grown * s.surface_cover), (real_t)s.surface_size, one.clock, one.seed));
		}
		upload(material, overlay_material, image);
		return;
	}
	for (const Ref<ShaderMaterial> &one : { material, overlay_material }) {
		if (one.is_valid()) {
			one->set_shader_parameter("bb_flash", Vector4(flash.r, flash.g, flash.b, flash.a));
		}
	}
	if (seen.empty()) {
		return;
	}
	PackedInt32Array what;
	PackedVector4Array first;
	PackedVector4Array second;
	PackedVector4Array state;
	what.resize(STATUS_LAYERS2D);
	what.fill(0);
	first.resize(STATUS_LAYERS2D);
	second.resize(STATUS_LAYERS2D);
	state.resize(STATUS_LAYERS2D);
	for (size_t k = 0; k < seen.size(); ++k) {
		const ActiveStatus2D &one = *seen[k];
		const BulletStatus2D::Settings &s = one.status->read();
		what.set((int64_t)k, surface_number(s));
		first.set((int64_t)k, Vector4(s.surface_color.r, s.surface_color.g, s.surface_color.b, (real_t)(s.surface_strength * s.surface_color.a)));
		second.set((int64_t)k, Vector4(s.surface_second_color.r, s.surface_second_color.g, s.surface_second_color.b, (real_t)s.surface_glow));
		state.set((int64_t)k, Vector4((real_t)(one.grown * s.surface_cover), (real_t)s.surface_size, one.clock, one.seed));
	}
	for (const Ref<ShaderMaterial> &one : { material, overlay_material }) {
		if (one.is_valid()) {
			one->set_shader_parameter("bb_count", (int64_t)seen.size());
			one->set_shader_parameter("bb_what", what);
			one->set_shader_parameter("bb_first", first);
			one->set_shader_parameter("bb_second", second);
			one->set_shader_parameter("bb_state", state);
		}
	}
}

const Ref<ShaderMaterial> &StatusPaint2D::get_overlay_material() {
	if (overlay_material.is_null()) {
		overlay_material.instantiate();
		overlay_material->set_shader(material->get_shader());
		if (status_uses_texture2d()) {
			overlay_material->set_shader_parameter("bb_reference", LookLibrary2D::get()->status_reference(true));
			overlay_material->set_shader_parameter("bb_data", material->get_shader_parameter("bb_data"));
			if (!flash_only) {
				overlay_material->set_shader_parameter("bb_noise", material->get_shader_parameter("bb_noise"));
			}
			return overlay_material;
		}
		overlay_material->set_shader_parameter("bb_flash", material->get_shader_parameter("bb_flash"));
		if (!flash_only) {
			for (const char *name : { "bb_noise", "bb_count", "bb_what", "bb_first", "bb_second", "bb_state" }) {
				overlay_material->set_shader_parameter(name, material->get_shader_parameter(name));
			}
		}
		overlay_material->set_shader_parameter("bb_over", true);
	}
	return overlay_material;
}

void StatusPaint2D::pack(const std::vector<const ActiveStatus2D *> &seen, const Color &flash) {
	const auto step = [](double value) { return std::floor(std::clamp(value, 0.0, 15.996) * 256.0 + 0.5); }; // 12 bits
	const auto pair = [&](double a, double b) { return (real_t)(step(a) * 4096.0 + step(b)); };
	numbers.fill(Vector4());
	const size_t count = std::min(seen.size(), (size_t)STATUS_INSTANCE_LAYERS2D);
	if (count == 0 && !(flash.a > 0.0f)) {
		return;
	}
	// The spare component keeps the fade as smooth as on a plain sprite.
	// Keep the packed alpha too for shaders using an older include.
	numbers[0] = Vector4(pair(flash.r, flash.g), pair(flash.b, flash.a), (real_t)((double)count + 0.5), std::clamp(flash.a, 0.0f, 15.996f));
	for (size_t k = 0; k < count; ++k) {
		const ActiveStatus2D &one = *seen[seen.size() - count + k];
		const BulletStatus2D::Settings &s = one.status->read();
		// A shader of the user's own holds no code but ours.
		const int surface = s.surface == BulletStatus2D::SURFACE_OWN_SHADER ? (int)BulletStatus2D::SURFACE_TINT : s.surface;
		const Color &a = s.surface_color;
		const Color &b = s.surface_second_color;
		numbers[1 + 2 * k] = Vector4(pair(a.r, a.g), pair(a.b, s.surface_strength * a.a), pair(b.r, b.g), pair(b.b, s.surface_glow));
		numbers[2 + 2 * k] = Vector4((real_t)(surface * 2 + std::clamp(one.grown * s.surface_cover, 0.0, 1.0)), (real_t)s.surface_size, one.clock, one.seed);
	}
}

} // namespace BlastBullets2D
