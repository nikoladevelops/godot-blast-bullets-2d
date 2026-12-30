#pragma once

#include "combat/status_stack2d.hpp"

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/shader_material.hpp>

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

	// Fills `r_own` with the code of the statuses' own surfaces and gives back
	// the shader; statuses whose surface can't be painted draw a tint.
	static Ref<Shader> settle(LookLibrary2D &library, bool shell, const std::vector<Ref<BulletStatus2D>> &statuses, std::vector<Ref<ShaderInclude>> &r_own);

	static Ref<ShaderMaterial> shell_material(const Ref<BulletStatus2D> &status);

private:
	Ref<ShaderMaterial> material;
	std::vector<Ref<ShaderInclude>> own; // as numbered in the shader
	uint64_t own_key = 0;

	static uint64_t key_of(const StatusStack2D &stack);
	void write(const StatusStack2D &stack, const Color &flash);
};

} // namespace BlastBullets2D
