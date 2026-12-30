#include "combat/status_paint2d.hpp"

#include "combat/status_shader2d.hpp"
#include "look/look_library2d.hpp"
#include "look/look_own_code2d.hpp"

#include <godot_cpp/variant/packed_int32_array.hpp>
#include <godot_cpp/variant/packed_vector4_array.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <algorithm>

using namespace godot;

namespace BlastBullets2D {

namespace {

constexpr int OWN = 100; // the shader's number of the first own surface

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
		texts.push_back(code->get_code());
	}
	return LookLibrary2D::is_working(library.status_shader(shell, texts));
}

} // namespace

Ref<Shader> StatusPaint2D::settle(LookLibrary2D &library, bool shell, const std::vector<Ref<BulletStatus2D>> &statuses, std::vector<Ref<ShaderInclude>> &r_own) {
	r_own.clear();
	for (const Ref<BulletStatus2D> &status : statuses) {
		const BulletStatus2D::Settings &s = status->read();
		if (s.surface != BulletStatus2D::SURFACE_OWN_SHADER || s.surface_shader.is_null() || std::find(r_own.begin(), r_own.end(), s.surface_shader) != r_own.end()) {
			continue;
		}
		const Ref<ShaderInclude> code = s.surface_shader;
		if (library.has_given_up_on(code->get_code())) {
			continue;
		}
		if (!look_code_defines2d(code->get_code(), "status_surface")) {
			library.complain(code, "has no function \"vec4 status_surface(vec4 color, vec2 spot, float time, float amount)\": the status draws Tint.", "BulletStatus2D");
			continue;
		}
		if (!works(library, shell, { code })) {
			library.complain(code, "does not compile (Godot's own message is above): the status draws Tint.", "BulletStatus2D");
			library.give_up_on(code->get_code());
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
		texts.push_back(code->get_code());
	}
	return library.status_shader(shell, texts);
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
	if (seen_of(stack).empty() && !(flash.a > 0.0f)) {
		return Ref<ShaderMaterial>();
	}
	LookLibrary2D &library = *LookLibrary2D::get();
	const uint64_t key = key_of(stack);
	if (material.is_null() || key != own_key) {
		own_key = key;
		std::vector<Ref<BulletStatus2D>> statuses;
		for (const ActiveStatus2D &one : stack.all()) {
			statuses.push_back(one.status);
		}
		const Ref<Shader> shader = settle(library, false, statuses, own);
		if (material.is_null()) {
			material.instantiate();
			material->set_shader_parameter("bb_noise", library.noise());
		}
		material->set_shader(shader);
	}
	write(stack, flash);
	return material;
}

void StatusPaint2D::write(const StatusStack2D &stack, const Color &flash) {
	const std::vector<const ActiveStatus2D *> seen = seen_of(stack);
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
		int surface = s.surface;
		if (surface == BulletStatus2D::SURFACE_OWN_SHADER) {
			const auto at = std::find(own.begin(), own.end(), s.surface_shader);
			surface = at == own.end() ? (int)BulletStatus2D::SURFACE_TINT : OWN + (int)(at - own.begin());
		}
		what.set((int64_t)k, surface);
		first.set((int64_t)k, Vector4(s.surface_color.r, s.surface_color.g, s.surface_color.b, (real_t)(s.surface_strength * s.surface_color.a)));
		second.set((int64_t)k, Vector4(s.surface_second_color.r, s.surface_second_color.g, s.surface_second_color.b, (real_t)s.surface_glow));
		state.set((int64_t)k, Vector4((real_t)(one.grown * s.surface_cover), (real_t)s.surface_size, one.clock, one.seed));
	}
	material->set_shader_parameter("bb_count", (int64_t)seen.size());
	material->set_shader_parameter("bb_what", what);
	material->set_shader_parameter("bb_first", first);
	material->set_shader_parameter("bb_second", second);
	material->set_shader_parameter("bb_state", state);
	material->set_shader_parameter("bb_flash", Vector4(flash.r, flash.g, flash.b, flash.a));
}

} // namespace BlastBullets2D
