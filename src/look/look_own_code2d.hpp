#pragma once

#include <godot_cpp/classes/shader_include.hpp>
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

// The user's code with the files it includes pasted in (paths beside it too).
// Loads them: a script's `changed` handler is user code.
godot::String look_code_of2d(const godot::Ref<godot::ShaderInclude> &include);

// Whether the code has a function of that name.
bool look_code_defines2d(const godot::String &code, const char *function);

// Shader code of the plugin whose every name begins with bb_: a uniform called
// "size" is everybody's idea, and Godot takes it for a local of that name too.
godot::String shader_with_private_names2d(const godot::String &code);

// The users' part of the shader. `head` and `rest`, the plugin's parts before
// and behind it, get private names (see above).
godot::String look_own_code_text2d(const LookOwnCode2D &own, godot::String &head, godot::String &rest);

// The same for the surfaces of statuses (BulletStatus2D.surface_shader):
//   vec4 status_surface(vec4 color, vec2 spot, float time, float amount)
godot::String status_own_code_text2d(const std::vector<godot::String> &surfaces, godot::String &head, godot::String &rest);

} // namespace BlastBullets2D
