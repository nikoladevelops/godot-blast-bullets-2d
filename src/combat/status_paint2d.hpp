#pragma once

#include "combat/status_shader2d.hpp"
#include "combat/status_stack2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/shader_material.hpp>

#include <array>
#include <cstdint>
#include <vector>

namespace BlastBullets2D {
using namespace godot;

class LookLibrary2D;

// The material that paints a stack of statuses (and the flash of a hit) over
// whatever wears it. Own surfaces that do not compile are reported once and
// left out.
class StatusPaint2D {
public:
	// Nothing to be seen: null. `flash`: laid over everything, as strong as its
	// alpha.
	Ref<ShaderMaterial> material_for(const StatusStack2D &stack, const Color &flash);
	bool is_ours(const Ref<Material> &other) const { return material.is_valid() && other == material; }
	Ref<ShaderMaterial> get_material() const { return material; }
	// The same for a second picture on top of one with a material of its own:
	// it shows only the paint.
	const Ref<ShaderMaterial> &get_overlay_material();
	// The same for a shader of the user's own, packed (status_include_code2d).
	const std::array<Vector4, STATUS_INSTANCE_VECTORS2D> &get_numbers() const { return numbers; }

	// Fills `r_own` with the code of the statuses' own surfaces and gives back
	// the shader; statuses whose surface can't be painted draw a tint.
	static Ref<Shader> settle(LookLibrary2D &library, bool shell, const std::vector<Ref<BulletStatus2D>> &statuses, std::vector<Ref<ShaderInclude>> &r_own);

	// The bits of status_shader_code2d: what these need, always with the tint.
	static uint32_t surfaces_of(const BulletStatus2D::Settings &s);

	static Ref<ShaderMaterial> shell_material(const Ref<BulletStatus2D> &status);

private:
	Ref<ShaderMaterial> material;
	Ref<ShaderMaterial> overlay_material; // only once somebody needs it
	std::array<Vector4, STATUS_INSTANCE_VECTORS2D> numbers{};
	std::vector<Ref<ShaderInclude>> own; // as numbered in the shader
	uint64_t own_key = 0;
	bool flash_only = false;
	uint32_t holds = 0; // the surfaces our shader can paint

	static uint64_t key_of(const StatusStack2D &stack);
	void write(const std::vector<const ActiveStatus2D *> &seen, const Color &flash);
	void pack(const std::vector<const ActiveStatus2D *> &seen, const Color &flash);
};

} // namespace BlastBullets2D
