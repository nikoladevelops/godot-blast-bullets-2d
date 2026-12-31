// The shader of LaserBodyLook2D (canvas_item, all renderers). One strip per
// beam (laser/laser_body_strip2d.hpp):
//   UV.x  how far along the beam, in widths, plus a number of the beam's own
//   UV.y  0..1 from side to side; 0.5 is the middle, 0 and 1 burn out. The
//         round ends and flares are squares: 8 x their number is added to it,
//         which says where in the picture their middle is (UV.x is off it by
//         half a width per radius)
//   COLOR the laser's own color
// Everything that moves is one uniform, bb_moment, written once per frame. It
// starts over after 64 units, so every wave and noise below walks in steps of
// 1/64 (or whole cells) per unit and nothing jumps.
#include "look/laser_body_shader2d.hpp"

#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

const char *const HEAD = R"glsl(
uniform sampler2D bb_ramp : source_color, filter_linear, repeat_disable;
uniform sampler2D bb_noise : filter_linear_mipmap, repeat_enable;
uniform vec4 bb_shape = vec4(0.1, 1.0, 0.0, 1.0);  // core, softness, wobble, brightness
uniform vec4 bb_flow = vec4(0.5, 0.25, 0.0, 0.0);  // strength, patterns per width, hue per width
uniform vec4 bb_moment = vec4(0.0, 0.0, 1.0, 0.0); // drift in patterns, seconds, pulse, hue
varying vec4 bb_tint;
varying vec2 bb_at; // from the middle of the beam (or of a round end): along, across

void vertex() {
	bb_tint = COLOR;
	float number = floor(UV.y / 8.0);
	bb_at = vec2(0.0, (UV.y - number * 8.0) * 2.0 - 1.0);
	if (number > 0.0) {
		bb_at.x = 2.0 * (mod(UV.x - (number - 1.0) / 256.0 + 2.0, 4.0) - 2.0);
	}
}

// The same numbers on every graphics card: whole numbers are exact everywhere,
// the last bits of the usual fract(sin()) are each driver's own.
float bb_dice(vec2 cell) {
	cell.x = mod(cell.x, 64.0);
	uvec2 q = uvec2(ivec2(floor(cell * 256.0 + 0.5)));
	uint h = q.x * 1597334673u ^ q.y * 3812015801u;
	h = (h ^ (h >> 15u)) * 2246822519u;
	h = (h ^ (h >> 13u)) * 3266489917u;
	return float((h ^ (h >> 16u)) >> 8u) / 16777216.0;
}

// The two nearest of a scatter of points, one per cell, and the dice of the
// nearest one.
vec3 bb_cells(vec2 at, float restless) {
	vec2 cell = floor(at);
	vec2 in_cell = at - cell;
	float first = 8.0;
	float second = 8.0;
	float dice = 0.0;
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			vec2 other = vec2(float(x), float(y));
			float roll = bb_dice(cell + other);
			float turn = 6.2831853 * (roll + bb_moment.y * restless);
			vec2 way = other + 0.5 + 0.38 * vec2(cos(turn), sin(turn * 2.0)) - in_cell;
			float far = length(way);
			if (far < first) {
				second = first;
				first = far;
				dice = roll;
			} else if (far < second) {
				second = far;
			}
		}
	}
	return vec3(first, second, dice);
}
)glsl";

const char *const FRAGMENT = R"glsl(
void fragment() {
	float across = bb_at.y;
	float along = UV.x * bb_flow.y - bb_moment.x;
	float strength = bb_flow.x;
	float edge = length(bb_at);
	vec2 slow = texture(bb_noise, vec2(along * 0.25, across * 0.35 + bb_moment.y * 0.0625)).rg;
	edge += (slow.g - 0.5) * bb_shape.z * 1.6 * edge;
	float body = pow(1.0 - smoothstep(bb_shape.x, 1.0, edge), bb_shape.y);
	float heat = body;
#if BB_PATTERN == 1 // flames: tongues that tear off toward the edge
	float quick = texture(bb_noise, vec2(along * 0.5, across * 0.5 - bb_moment.y * 0.125)).g;
	float fire = slow.r * 0.6 + quick * 0.4;
	heat = body * (1.0 + strength * (fire * 2.8 - 1.4)) - strength * edge * (1.0 - fire) * 0.8;
#elif BB_PATTERN == 2 // plasma: bright threads
	float quick = texture(bb_noise, vec2(along * 0.5 + 0.37, across * 0.5 - bb_moment.y * 0.125)).r;
	float thread = pow(1.0 - abs(slow.r * 2.0 - 1.0), 5.0) + pow(1.0 - abs(quick * 2.0 - 1.0), 6.0);
	heat = body * mix(1.0, 0.35 + thread * 0.9, strength);
#elif BB_PATTERN == 3 // liquid: long streaks and glints
	float streak = texture(bb_noise, vec2(along * 0.125, across * 0.9)).r;
	float glint = texture(bb_noise, vec2(along * 0.375, across * 0.6 + 0.4)).g;
	heat = body * mix(1.0, 0.5 + streak * 0.6 + smoothstep(0.6, 0.72, glint) * 0.7, strength);
#elif BB_PATTERN == 4 // crystal: facets with bright edges
	vec3 cells = bb_cells(vec2(along * 3.0, across * 1.6 + 7.0), 0.0);
	heat = body * mix(1.0, 0.4 + cells.z * 0.55 + (1.0 - smoothstep(0.0, 0.14, cells.y - cells.x)) * 0.8, strength);
#elif BB_PATTERN == 5 // rings: fronts that run along
	float wave = 0.5 + 0.5 * cos(6.2831853 * (along + edge * edge * 0.3));
	heat = body * mix(1.0, wave * wave * 1.5, strength);
#elif BB_PATTERN == 6 // helix: two strands around each other
	heat = body * (1.0 - strength);
	for (int k = 0; k < 2; k++) {
		float turn = 6.2831853 * (along + 0.5 * float(k));
		float off = (across - sin(turn) * 0.55) / (0.13 + 0.05 * cos(turn));
		heat += strength * exp(-off * off) * (0.75 + 0.3 * cos(turn));
	}
	heat = mix(heat, body, smoothstep(0.0, 0.35, abs(bb_at.x))); // a round end just glows
#elif BB_PATTERN == 7 // bubbles
	vec3 cells = bb_cells(vec2(along * 3.0, across * 1.5 + 5.0), 0.25);
	float size = 0.16 + cells.z * 0.22;
	float bubble = (1.0 - smoothstep(0.0, 0.09, abs(cells.x - size))) + (1.0 - smoothstep(0.0, 0.08, abs(cells.x - size * 0.4))) * 0.4;
	heat = body * mix(1.0, 0.45 + bubble, strength);
#elif BB_PATTERN == 8 // dashes: rows of data
	float row = floor((across * 0.5 + 0.5) * 7.0);
	float roll = bb_dice(vec2(floor(along * 2.0 + row * 0.5), row));
	float gap = abs(fract((across * 0.5 + 0.5) * 7.0) - 0.5);
	heat = body * mix(1.0, 0.25 + step(0.45, roll) * (1.0 - smoothstep(0.28, 0.42, gap)) * (0.6 + roll * 0.6), strength);
#elif BB_PATTERN == 9 // cloud: soft puffs
	float puff = slow.r * 0.55 + texture(bb_noise, vec2(along * 0.5, across * 0.3 + bb_moment.y * 0.0625)).r * 0.45;
	heat = body * 1.1 - strength * (1.0 - puff) * (0.45 + edge * 0.6);
#endif
	heat *= bb_moment.z;
	vec4 paint = texture(bb_ramp, vec2(clamp(heat, 0.0, 1.0), 0.5));
#ifdef BB_HUE
	float turned = (UV.x * bb_flow.z + bb_moment.w);
	vec3 axis = vec3(0.57735);
	paint.rgb = max(paint.rgb * cos(turned) + cross(axis, paint.rgb) * sin(turned) + axis * dot(axis, paint.rgb) * (1.0 - cos(turned)), vec3(0.0));
#endif
	paint.rgb *= bb_shape.w * (1.0 + max(heat - 1.0, 0.0)) * bb_tint.rgb;
	COLOR = vec4(paint.rgb, clamp(paint.a * smoothstep(0.0, 0.3, heat) * step(length(bb_at), 1.0) * bb_tint.a, 0.0, 1.0));
}
)glsl";

} // namespace

String laser_body_shader_code2d(int pattern, bool adds, bool hue) {
	String code = String("shader_type canvas_item;\nrender_mode unshaded, ") + (adds ? "blend_add;\n" : "blend_mix;\n");
	code += vformat("#define BB_PATTERN %d\n", pattern);
	if (hue) {
		code += "#define BB_HUE 1\n";
	}
	return code + HEAD + FRAGMENT;
}

} // namespace BlastBullets2D
