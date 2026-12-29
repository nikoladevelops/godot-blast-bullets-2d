#pragma once

#include <godot_cpp/variant/string.hpp>

#include <vector>

namespace BlastBullets2D {

// The shader code users write themselves (ShaderInclude resources), as it goes
// into the shader of a look:
//   LookLayer2D.shader    vec4 look_picture(vec2 spot, float time, float seed, inout float heat)
//   BulletLook2D.shader   vec4 look_color(vec4 color, vec2 spot, float time, float seed)
//                         vec2 look_move(vec2 spot, float time, float seed)
// Any number of them live in one shader. What a piece of code names itself
// (functions, constants, structs, macros) is its own; a uniform of the same name
// in two of them is one uniform; and the plugin's names never clash with theirs.
struct LookOwnCode2D {
	std::vector<godot::String> pictures;
	godot::String whole;
	bool colors = false;
	bool moves = false;

	bool is_empty() const { return pictures.empty() && !colors && !moves; }
};

// Whether the code, or a file it includes, has a function of that name.
bool look_code_defines2d(const godot::String &code, const char *function);

// The users' part of the shader. `rest`, the plugin's part that follows it,
// gets names nobody else has: a uniform called "size" is everybody's idea.
godot::String look_own_code_text2d(const LookOwnCode2D &own, godot::String &rest);

// The same for the surfaces of statuses (BulletStatus2D.surface_shader):
//   vec4 status_surface(vec4 color, vec2 spot, float time, float amount)
godot::String status_own_code_text2d(const std::vector<godot::String> &surfaces, godot::String &rest);

} // namespace BlastBullets2D
