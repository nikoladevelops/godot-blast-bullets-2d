// The shader of BulletStatus2D (canvas_item, all renderers): up to
// STATUS_LAYERS2D surfaces, one over the other, on whatever the canvas item
// draws. Every surface is a function
//     vec4 bb_surface_<id>(vec4 base, BbSpot at)
// that gets the picture so far and gives back what it looks like now. How far
// a status has spread is the same for all of them: patches that grow together
// (bb_spread), so ice creeps over a target and slime runs down it without a
// line of code of their own.
//
// Everything is measured in px of the item (VERTEX), not in parts of the
// texture: patterns keep still while an animation changes its frame.
#include "combat/status_shader2d.hpp"

#include "look/look_own_code2d.hpp"

#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

const char *const UNIFORMS = R"glsl(
#ifdef BB_SHELL
uniform int bb_kind;
uniform vec4 bb_color;
uniform vec4 bb_other;
uniform float bb_size;
#else
uniform int bb_count = 0;
uniform int bb_what[BB_LAYERS];       // the surface, or 100 + the number of an own one
uniform vec4 bb_first[BB_LAYERS];     // color, strength
uniform vec4 bb_second[BB_LAYERS];    // second color, glow
uniform vec4 bb_state[BB_LAYERS];     // how far it has spread 0..1, size in px, its clock, its number 0..1
#endif
uniform sampler2D bb_noise : filter_linear_mipmap, repeat_enable;
)glsl";

const char *const FLASH_UNIFORMS = R"glsl(uniform vec4 bb_flash = vec4(0.0);     // of a hit: laid over everything
uniform bool bb_over = false;          // a second picture on top of the real one: only the paint
)glsl";

// Between sRGB and what the viewport wants.
const char *const TRANSFER = R"glsl(
// Surfaces, including their literal colors and custom functions, are authored
// in sRGB. Godot converts source_color to linear only for linear viewports.
// A mid-grey reference follows that choice even across live HDR changes.
uniform vec4 bb_mid : source_color = vec4(0.5, 0.5, 0.5, 1.0);
vec3 bb_display(vec3 c) {
	if (bb_mid.r > 0.4) { return c; }
	return mix(12.92 * c, 1.055 * pow(max(c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

vec3 bb_output(vec3 c, float alpha) {
	if (bb_mid.r > 0.4) { return c; }
	// Hardware blends after this conversion. Approximate the displayed
	// contribution of translucent paint between straight and premultiplied
	// sRGB, without sampling the canvas or changing coverage. Keep excess
	// brightness linear so glowing edges do not get gamma boosted twice.
	float coverage = mix(0.5, 1.0, alpha);
	vec3 rgb = min(c, vec3(1.0)) * coverage;
	vec3 linear = mix(rgb / 12.92, pow(max((rgb + 0.055) / 1.055, vec3(0.0)), vec3(2.4)), step(vec3(0.04045), rgb));
	return linear / coverage + max(c - 1.0, vec3(0.0));
}

)glsl";

const char *const PASSED_ON = R"glsl(
varying vec2 bb_px;
#ifdef BB_SHELL
varying flat float bb_opacity;
varying flat float bb_clock;
varying flat vec4 bb_mine;            // spread, nothing, number, px across
#endif

// For own code, the same as in looks: two smooth noises (0..1) that repeat
// after 1.0.
vec2 look_noise(vec2 uv) {
	return texture(bb_noise, uv).rg;
}

vec2 look_turned(vec2 v, float angle) {
	float c = cos(angle);
	float s = sin(angle);
	return vec2(v.x * c - v.y * s, v.x * s + v.y * c);
}

)glsl";

const char *const SURFACES = R"glsl(
struct BbSpot {
	vec2 p;       // px / size
	vec2 px;
	vec2 uv;      // 0..1 over the picture, y down
	float time;
	float seed;
	float edge;   // 0 inside .. 1 at the outline
	float light;  // how bright the picture is here
	float spread;
	float glow;
	vec3 a;
	vec3 b;
};

vec2 bb_clouds(vec2 at) {
	return texture(bb_noise, at).rg;
}

// The same numbers on every graphics card: whole numbers are exact everywhere,
// the last bits of a sine are each driver's own.
float bb_dice(vec2 cell) {
	uvec2 q = uvec2(ivec2(floor(cell * 256.0 + 0.5)));
	uint h = q.x * 1597334673u ^ q.y * 3812015801u;
	h = (h ^ (h >> 15u)) * 2246822519u;
	h = (h ^ (h >> 13u)) * 3266489917u;
	return float((h ^ (h >> 16u)) >> 8u) / 16777216.0;
}

// The clock starts over at BB_LOOP seconds (StatusStack2D::advance). Everything
// that moves goes through these four: their speeds are rounded to whole turns
// in that time, so nothing jumps there, and what they return stays small.
const float BB_LOOP = 4096.0;
float bb_drift(float time, float speed) { // of a noise picture or a band: 0..1
	return fract(time * (floor(speed * BB_LOOP + 0.5) / BB_LOOP));
}
float bb_phase(float time, float speed) { // of a sine: 0..TAU
	return 6.2831853 * fract(time * (floor(speed * BB_LOOP / 6.2831853 + 0.5) / BB_LOOP));
}
float bb_roam(float time, float speed) { // of the points of bb_cells, which also take 1.7 times of it
	return 6.2831853 * 10.0 * fract(time * (floor(speed * BB_LOOP / 62.831853 + 0.5) / BB_LOOP));
}
const float BB_ROWS = 64.0; // so many rows of cells, then the same again
float bb_scroll(float time, float speed) { // of cells: 0..BB_ROWS
	return mod(time * (floor(speed * 64.0 + 0.5) / 64.0), BB_ROWS);
}

// Distance to the nearest and second nearest of scattered points, the dice of
// the nearest.
vec3 bb_cells(vec2 at, float moves) {
	vec2 cell = floor(at);
	vec2 inside = at - cell;
	vec3 found = vec3(8.0, 8.0, 0.0);
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			vec2 other = vec2(float(x), float(y));
			float roll = bb_dice(vec2(cell.x + other.x, mod(cell.y + other.y, BB_ROWS)));
			float turn = 6.2831853 * roll + moves;
			float far = length(other + 0.5 + 0.38 * vec2(cos(turn), sin(turn * 1.7 + roll)) - inside);
			// The first one wins a tie. No branches: a driver unrolls this.
			found.z = far < found.x ? roll : found.z;
			found.y = min(found.y, max(far, found.x));
			found.x = min(found.x, far);
		}
	}
	return found;
}

// The cells of the surface `what`, zero for one without. Searched in this one
// place: functions are inlined and the loop unrolled, and five copies of it kept
// the GLES compiler of Apple's Simulator busy for minutes.
vec3 bb_cells_of(int what, BbSpot at) {
	vec2 spot = at.p * 1.25 + at.seed * 17.0; // ice
	float moves = 0.0;
	if (what == 4) { // poison
		spot = vec2(at.p.x * 1.5, at.p.y * 1.5 + bb_scroll(at.time, 0.9)) + at.seed * 9.0;
	} else if (what == 6) { // lava
		vec2 flow = (bb_clouds(at.p * 0.14 + vec2(bb_drift(at.time, 0.02), at.seed)) - 0.5) * 0.9;
		spot = at.p * 0.95 + flow + at.seed * 13.0;
		moves = bb_roam(at.time, 0.35);
	} else if (what == 7) { // stone
		float rough = bb_clouds(at.p * 0.22 + at.seed * 2.0).r;
		spot = at.p * 0.7 + (rough - 0.5) * 1.2 + at.seed * 11.0;
	} else if (what == 8) { // water
		vec2 bend = (bb_clouds(at.p * 0.16 + vec2(at.seed, bb_drift(at.time, 0.11))) - 0.5);
		spot = at.p * 0.9 + bend + vec2(0.0, -bb_scroll(at.time, 0.35));
		moves = bb_roam(at.time, 1.1);
	} else if (what != 3) {
		return vec3(0.0);
	}
	return bb_cells(spot, moves);
}

vec4 bb_surface_1(vec4 base, BbSpot at) { // tint
	return vec4(at.a * (0.25 + at.light * 1.15), base.a);
}

vec4 bb_surface_2(vec4 base, BbSpot at) { // fire
	vec2 sway = (bb_clouds(at.p * 0.12 + vec2(at.seed, bb_drift(at.time, 0.13))) - 0.5) * 0.35;
	float low = bb_clouds(at.p * vec2(0.26, 0.15) + sway + vec2(at.seed, bb_drift(at.time, 0.42))).r;
	float quick = bb_clouds(at.p * vec2(0.42, 0.24) + sway + vec2(at.seed * 3.0, bb_drift(at.time, 0.71))).g;
	float heat = low * 0.62 + quick * 0.48 + at.edge * 0.22 + (at.uv.y - 0.5) * 0.16;
	float flame = smoothstep(0.5, 0.68, heat);
	vec3 burning = mix(at.b, at.a, smoothstep(0.56, 0.74, heat)) + vec3(1.0, 0.9, 0.6) * smoothstep(0.74, 0.86, heat);
	vec3 charred = base.rgb * vec3(0.42, 0.34, 0.32) + at.b * 0.10;
	return vec4(mix(charred, burning * at.glow, flame), base.a);
}

vec4 bb_surface_3(vec4 base, BbSpot at, vec3 facet) { // ice
	float crack = 1.0 - smoothstep(0.015, 0.085, facet.y - facet.x);
	float frost = bb_clouds(at.p * 0.45 + at.seed).g;
	float tone = clamp(at.light * 0.75 + facet.z * 0.26 + 0.12, 0.0, 1.0);
	vec3 ice = mix(at.b, at.a, tone);
	ice += vec3(0.85, 0.95, 1.0) * (crack * 0.42 + at.edge * 0.55 + smoothstep(0.55, 0.75, frost) * 0.22);
	// A glint wanders over the facets.
	float band = fract((at.p.x + at.p.y * 0.6) * 0.16 - bb_drift(at.time, 0.22) + facet.z * 0.12);
	ice += vec3(1.0) * smoothstep(0.93, 0.985, band) * (0.35 + facet.z * 0.65) * at.glow;
	return vec4(ice, base.a);
}

vec4 bb_surface_4(vec4 base, BbSpot at, vec3 cells) { // poison: veins under the skin, bubbles that rise
	vec2 n = bb_clouds(at.p * 0.2 + vec2(at.seed, bb_drift(at.time, 0.05)));
	float vein = pow(1.0 - abs(n.r * 2.0 - 1.0), 7.0);
	vec3 skin = mix(at.b, at.a, clamp(at.light * 0.9 + 0.08, 0.0, 1.0)) * (0.82 + 0.18 * sin(bb_phase(at.time, 3.0) + n.g * 6.0));
	float size = 0.10 + cells.z * 0.22;
	float there = step(0.45, cells.z);
	float bubble = there * (1.0 - smoothstep(size - 0.05, size, cells.x));
	float rim = there * (1.0 - smoothstep(0.0, 0.07, abs(cells.x - size)));
	skin = mix(skin, at.a * 1.25, bubble * 0.45) + at.a * (rim * 0.7 + vein * 0.55) * at.glow;
	return vec4(mix(base.rgb * at.a, skin, 0.8) + at.a * at.edge * 0.35, base.a);
}

vec4 bb_surface_5(vec4 base, BbSpot at) { // lightning
	float beat = floor(at.time * 14.0);
	vec2 jump = vec2(bb_dice(vec2(beat, at.seed)), bb_dice(vec2(at.seed, beat)));
	float arcs = 0.0;
	for (int k = 0; k < 2; k++) {
		vec2 n = bb_clouds(at.p * (0.13 + 0.09 * float(k)) + jump + float(k) * 0.37);
		float ridge = abs(mix(n.r, n.g, 0.25) - 0.5);
		arcs += (1.0 - smoothstep(0.0, 0.022, ridge)) + 0.45 * (1.0 - smoothstep(0.0, 0.11, ridge));
	}
	float flash = step(0.72, bb_dice(vec2(beat, at.seed + 4.0)));
	vec3 lit = base.rgb * (0.72 + 0.5 * flash) + at.b * (0.16 + at.edge * (0.55 + 0.7 * flash));
	return vec4(lit + mix(at.b, at.a, clamp(arcs, 0.0, 1.0)) * arcs * at.glow, base.a);
}

vec4 bb_surface_6(vec4 base, BbSpot at, vec3 plate) { // lava: a crust, and what shows through it
	float gap = 1.0 - smoothstep(0.02, 0.20, plate.y - plate.x);
	float glow = gap * (0.75 + 0.35 * sin(bb_phase(at.time, 1.6) + plate.z * 6.0)) + smoothstep(0.62, 0.8, bb_clouds(at.p * 0.3 - vec2(0.0, bb_drift(at.time, 0.06))).r) * 0.25;
	vec3 crust = at.b * (0.35 + at.light * 0.6 + plate.z * 0.25);
	vec3 melt = mix(at.a, vec3(1.0, 0.92, 0.55), smoothstep(0.7, 1.05, glow));
	return vec4(mix(crust, melt * at.glow, clamp(glow, 0.0, 1.0)) + at.a * at.edge * 0.3, base.a);
}

vec4 bb_surface_7(vec4 base, BbSpot at, vec3 plate) { // stone
	float grain = bb_clouds(at.p * 0.9 + at.seed).g;
	float rough = bb_clouds(at.p * 0.22 + at.seed * 2.0).r;
	float crack = 1.0 - smoothstep(0.01, 0.055, plate.y - plate.x);
	float tone = clamp(at.light * 0.85 + (grain - 0.5) * 0.5 + (rough - 0.5) * 0.35 + 0.1, 0.0, 1.0);
	vec3 rock = mix(at.b, at.a, tone) * (1.0 - crack * 0.65);
	return vec4(rock * (1.0 - at.edge * 0.25), base.a);
}

vec4 bb_surface_8(vec4 base, BbSpot at, vec3 net) { // water
	float caustic = pow(1.0 - clamp(net.y - net.x, 0.0, 1.0), 9.0);
	float run = bb_clouds(vec2(at.p.x * 0.5, at.p.y * 0.1 - bb_drift(at.time, 0.28)) + at.seed).g;
	vec3 wet = mix(base.rgb, mix(at.b, at.a, at.light), 0.62);
	wet += at.a * (caustic * 0.6 + smoothstep(0.62, 0.74, run) * 0.45 + at.edge * 0.4) * at.glow;
	return vec4(wet, base.a);
}

vec4 bb_surface_9(vec4 base, BbSpot at) { // acid: it eats holes
	float eaten = bb_clouds(at.p * 0.24 + at.seed).r * 0.7 + bb_clouds(at.p * 0.6 + vec2(at.seed, bb_drift(at.time, 0.03))).g * 0.3;
	float hole = 0.5 + 0.15 * at.spread + 0.012 * sin(bb_phase(at.time, 5.0) + at.p.x * 4.0);
	float rim = 1.0 - smoothstep(0.0, 0.075, abs(eaten - hole));
	float gone = smoothstep(hole, hole + 0.02, eaten);
	float fizz = step(0.8, bb_dice(floor(at.p * 7.0) + floor(at.time * 9.0)));
	vec3 left = base.rgb * mix(vec3(1.0), at.b * 1.4 + 0.25, 0.55);
	vec3 color = left + mix(at.b, at.a, rim) * rim * (1.0 + fizz * 0.8) * at.glow;
	return vec4(color, base.a * (1.0 - gone * 0.92));
}

vec4 bb_surface_10(vec4 base, BbSpot at) { // dark
	vec2 swirl = (bb_clouds(at.p * 0.1 + vec2(bb_drift(at.time, 0.05), at.seed)) - 0.5) * 0.7;
	float smoke = bb_clouds(at.p * 0.2 + swirl + vec2(at.seed, bb_drift(at.time, 0.12))).r;
	vec3 shade = at.b * (0.25 + at.light * 0.7);
	float wisp = smoothstep(0.5, 0.74, smoke);
	float pulse = 0.75 + 0.25 * sin(bb_phase(at.time, 2.6));
	return vec4(shade + at.a * (wisp * 0.55 + at.edge * 1.1 * pulse) * at.glow, base.a);
}

vec4 bb_surface_11(vec4 base, BbSpot at) { // holy
	float band = fract((at.uv.x + at.uv.y * 0.7) * 0.55 - bb_drift(at.time, 0.35));
	float ray = smoothstep(0.78, 0.9, band) * (1.0 - smoothstep(0.9, 1.0, band));
	vec2 cell = floor(at.p * 2.2);
	float roll = bb_dice(cell + at.seed * 31.0);
	vec2 off = abs(fract(at.p * 2.2) - 0.5);
	float star = max(0.0, 1.0 - (off.x * off.y * 90.0 + max(off.x, off.y) * 2.2));
	float twinkle = step(0.75, roll) * star * max(0.0, sin(bb_phase(at.time, 4.0) + roll * 40.0));
	vec3 lit = mix(base.rgb, base.rgb * at.a * 1.25 + at.b * 0.22, 0.7);
	return vec4(lit + at.a * (ray * 0.8 + twinkle * 1.4 + at.edge * 0.9) * at.glow, base.a);
}

vec4 bb_surface_12(vec4 base, BbSpot at) { // blood: it runs down
	float column = bb_clouds(vec2(at.p.x * 0.35 + at.seed, 0.37)).r;
	float thin = bb_clouds(vec2(at.p.x * 0.9 + at.seed, 0.81)).g;
	float reach = (column * 1.4 - 0.35) * (0.55 + 0.75 * at.spread) + (thin - 0.5) * 0.25;
	float run = 1.0 - smoothstep(reach - 0.03, reach + 0.02, at.uv.y);
	float splash = smoothstep(0.58, 0.63, bb_clouds(at.p * 0.3 + at.seed * 5.0).r);
	float there = max(run, splash);
	float shine = smoothstep(0.66, 0.8, bb_clouds(at.p * vec2(0.7, 0.25) + vec2(0.0, -bb_drift(at.time, 0.04))).g);
	vec3 red = mix(at.b, at.a, clamp(at.light * 0.8 + 0.15, 0.0, 1.0)) + vec3(1.0, 0.7, 0.7) * shine * 0.4 * at.glow;
	return vec4(mix(base.rgb * vec3(1.0, 0.82, 0.82), red, there * 0.92), base.a);
}

vec4 bb_surface_13(vec4 base, BbSpot at) { // rage
	float beat = fract(at.time * 1.5);
	float pulse = exp(-beat * 5.0) + 0.6 * exp(-fract(beat + 0.78) * 6.0);
	vec3 hot = mix(vec3(at.light), base.rgb, 0.45) * mix(vec3(1.0), at.a * 1.5, 0.65);
	float steam = smoothstep(0.58, 0.76, bb_clouds(at.p * vec2(0.3, 0.18) + vec2(at.seed, bb_drift(at.time, 0.6))).r);
	return vec4(hot + at.a * (at.edge * (0.55 + 1.5 * pulse) + pulse * 0.12) * at.glow + at.b * steam * 0.4, base.a);
}

vec4 bb_surface_14(vec4 base, BbSpot at) { // ghost
	float wave = 0.5 + 0.5 * sin(at.p.y * 2.2 + bb_phase(at.time, 2.4) + sin(at.p.x * 0.9 + bb_phase(at.time, 1.0)) * 1.3);
	vec3 pale = mix(at.b, at.a, at.light) + at.a * at.edge * 0.8 * at.glow;
	return vec4(pale, base.a * clamp(0.18 + at.light * 0.25 + wave * 0.18 + at.edge * 0.55, 0.0, 1.0));
}

vec4 bb_surface_16(vec4 base, BbSpot at) { // slime: it runs down from above
	float column = bb_clouds(vec2(at.p.x * 0.22 + at.seed, 0.13)).r;
	float reach = (column * 1.5 - 0.1) * (0.35 + at.spread) + 0.04 * sin(bb_phase(at.time, 1.4) + at.p.x);
	float there = 1.0 - smoothstep(reach - 0.02, reach + 0.03, at.uv.y);
	float lip = there * smoothstep(reach - 0.16, reach, at.uv.y);
	vec2 n = bb_clouds(at.p * 0.2 + vec2(at.seed, -bb_drift(at.time, 0.03)));
	float shine = smoothstep(0.6, 0.66, n.g) * 0.6 + smoothstep(0.7, 0.72, n.r) * 0.6;
	vec3 goo = mix(at.b, at.a, clamp(0.25 + at.light * 0.45 + lip * 0.35, 0.0, 1.0)) + vec3(0.9, 1.0, 0.9) * shine * at.glow * 0.6;
	return vec4(mix(base.rgb * mix(vec3(1.0), at.a, 0.4), mix(base.rgb, goo, 0.82), there), base.a);
}

vec4 bb_surface_17(vec4 base, BbSpot at) { // dissolve: nothing is left at a spread of 1
	float grain = bb_clouds(at.p * 0.3 + at.seed).r * 0.65 + bb_clouds(at.p * 0.85 + at.seed).g * 0.35;
	float front = at.spread * 1.24 - 0.12 - clamp((grain - 0.5) * 1.8 + 0.5, 0.0, 1.0);
	float rim = (1.0 - smoothstep(0.0, 0.13, -front)) * step(0.001, at.spread);
	vec3 color = mix(base.rgb, mix(at.b, at.a, smoothstep(0.3, 1.0, rim)) * at.glow, rim);
	return vec4(color, base.a * (1.0 - smoothstep(-0.01, 0.01, front)));
}

vec4 bb_surface_18(vec4 base, BbSpot at) { // sand: grains that pile up from below
	float heap = bb_clouds(vec2(at.p.x * 0.16 + at.seed, 0.61)).r;
	float level = 1.0 - (0.25 + heap * 0.75) * (0.35 + at.spread * 0.75);
	float dust = bb_clouds(at.p * 0.3 + at.seed).r;
	float there = max(smoothstep(level - 0.05, level + 0.05, at.uv.y), smoothstep(0.52, 0.6, dust));
	vec2 cell = floor(at.px * 0.55 + vec2(0.0, mod(floor(at.time * 8.0), 1024.0) * step(0.5, dust)));
	float grain = bb_dice(vec2(cell.x, mod(cell.y, 1024.0)));
	vec3 sand = mix(at.b, at.a, clamp(at.light * 0.35 + grain * 0.6 + 0.1, 0.0, 1.0)) + vec3(1.0, 0.95, 0.8) * step(0.965, grain) * 0.5 * at.glow;
	return vec4(mix(base.rgb * mix(vec3(1.0), at.a, 0.45), sand, there), base.a);
}

vec4 bb_surface_19(vec4 base, BbSpot at) { // shield: a net of hexagons
	vec2 q = at.p * 1.7;
	vec2 r = vec2(1.0, 1.7320508);
	vec2 one = mod(q, r) - r * 0.5;
	vec2 two = mod(q - r * 0.5, r) - r * 0.5;
	bool nearer = dot(one, one) < dot(two, two);
	vec2 inside = nearer ? one : two;
	vec2 cell = q - inside;
	vec2 far = abs(inside);
	float border = smoothstep(0.40, 0.49, max(dot(far, vec2(0.5, 0.8660254)), far.x));
	float wave = smoothstep(0.75, 1.0, sin(bb_phase(at.time, 2.4) - length(cell) * 0.55 + bb_dice(cell) * 0.9));
	vec3 field = at.a * (border * (0.35 + 0.8 * wave) + wave * 0.16 + at.edge * 1.1) * at.glow;
	return vec4(mix(base.rgb, base.rgb * at.b * 1.4, 0.35) + field, base.a);
}
)glsl";

// A picture whose pieces jump: it reads the picture again, so it needs one. How
// far the pieces are pushed (x) and their colors apart (y); fragment() reads the
// picture itself: Godot cannot hand TEXTURE to a function without a window.
const char *const GLITCH = R"glsl(
vec2 bb_glitch_push(BbSpot at) {
	float beat = floor(at.time * 11.0);
	float row = floor(at.uv.y * 14.0 + bb_dice(vec2(beat, 1.0)) * 3.0);
	float roll = bb_dice(vec2(row, beat + at.seed * 7.0));
	float push = roll > 0.72 ? (bb_dice(vec2(beat, row)) - 0.5) * 0.28 : 0.0;
	return vec2(push, 0.012 + 0.03 * step(0.8, bb_dice(vec2(beat, 5.0))));
}

// The picture at the left, in the middle and at the right of the push.
vec4 bb_glitch(BbSpot at, vec4 l, vec4 m, vec4 r) {
	float beat = floor(at.time * 11.0);
	float row = floor(at.uv.y * 14.0 + bb_dice(vec2(beat, 1.0)) * 3.0);
	float roll = bb_dice(vec2(row, beat + at.seed * 7.0));
	float line = 0.86 + 0.14 * step(0.5, fract(at.px.y * 0.25));
	vec3 split_up = vec3(l.r * l.a, m.g * m.a, r.b * r.a);
	vec3 color = mix(split_up, split_up * at.a + at.b * 0.12 * step(0.9, roll), 0.6) * line;
	color += (at.a * l.a * (1.0 - m.a) + at.b * r.a * (1.0 - m.a)) * at.glow;
	return vec4(color, max(m.a, max(l.a, r.a) * 0.75));
}
)glsl";

const char *const CHOOSE = R"glsl(
vec4 bb_surface(int what, vec4 base, BbSpot at) {
	vec3 cells = bb_cells_of(what, at);
	if (what == 1) { return bb_surface_1(base, at); }
	if (what == 2) { return bb_surface_2(base, at); }
	if (what == 3) { return bb_surface_3(base, at, cells); }
	if (what == 4) { return bb_surface_4(base, at, cells); }
	if (what == 5) { return bb_surface_5(base, at); }
	if (what == 6) { return bb_surface_6(base, at, cells); }
	if (what == 7) { return bb_surface_7(base, at, cells); }
	if (what == 8) { return bb_surface_8(base, at, cells); }
	if (what == 9) { return bb_surface_9(base, at); }
	if (what == 10) { return bb_surface_10(base, at); }
	if (what == 11) { return bb_surface_11(base, at); }
	if (what == 12) { return bb_surface_12(base, at); }
	if (what == 13) { return bb_surface_13(base, at); }
	if (what == 14) { return bb_surface_14(base, at); }
	if (what == 16) { return bb_surface_16(base, at); }
	if (what == 17) { return bb_surface_17(base, at); }
	if (what == 18) { return bb_surface_18(base, at); }
	if (what == 19) { return bb_surface_19(base, at); }
#if BB_OWN > 0
	if (what >= 100) { return bb_own_surface(what - 100, base, at.p, at.time, at.spread); }
#endif
	return base;
}

// Patches that grow until they are one.
float bb_spread(vec2 p, float seed, float spread) {
	float patch = bb_clouds(p * 0.17 + seed * 7.0).r * 0.75 + bb_clouds(p * 0.5 + seed).g * 0.25;
	return smoothstep(0.0, 0.12, spread * 1.3 - clamp((patch - 0.5) * 1.7 + 0.5, 0.0, 1.0) - 0.02);
}

// `state`: how far it has spread, its size in px, its clock, its number.
BbSpot bb_spot_of(vec4 first, vec4 second, vec4 state, vec2 px, vec2 uv, float edge, vec3 color) {
	BbSpot at;
	at.px = px;
	at.p = px / state.y;
	at.glow = second.a;
	at.a = first.rgb;
	at.b = second.rgb;
	at.uv = uv;
	at.time = state.z;
	at.seed = state.w;
	at.edge = edge;
	at.light = clamp(dot(color, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
	at.spread = state.x;
	return at;
}

// How much of a surface is seen at this spot.
float bb_weight(int what, BbSpot at, float strength) {
	// These spread in a way of their own.
	bool whole = what == 17 || what == 14 || what == 15 || what == 13;
	float there = whole ? (what == 17 ? 1.0 : at.spread) : bb_spread(at.p, at.seed, at.spread);
	return there * strength;
}
)glsl";

const char *const ON_PICTURE = R"glsl(
// SwiftShader GLES 4.0.0.1 misreads even a zero count in fragment(),
// sending the loop past the layer arrays. Read and bound it once per vertex.
varying flat int bb_total;

void vertex() {
	bb_px = VERTEX;
	bb_total = min(bb_count, BB_LAYERS);
}

void fragment() {
	vec4 region = REGION_RECT;
	vec2 span = max(abs(region.zw), vec2(0.000001));
	vec2 uv = (UV - region.xy) / span;
)glsl";

const char *const BEGIN_PAINT = R"glsl(	vec4 unpainted = vec4(bb_display(COLOR.rgb), COLOR.a);
	vec4 color = unpainted;
	vec4 over = vec4(0.0); // the paint alone, premultiplied
	float keep = 1.0;
)glsl";

const char *const LAYERS = R"glsl(	float solid = texture(TEXTURE, UV).a;
	// The outline: how much of a small ring around this spot is empty.
	float empty = 0.0;
	for (int k = 0; k < 8; k++) {
		float turn = 0.7853982 * float(k);
		vec2 near = uv + vec2(cos(turn), sin(turn)) * 0.035;
		vec2 inside = step(vec2(0.0), near) * step(near, vec2(1.0));
		empty += 1.0 - texture(TEXTURE, region.xy + clamp(near, 0.0, 1.0) * span).a * inside.x * inside.y;
	}
	float edge = smoothstep(0.05, 0.6, empty / 8.0) * solid;
	for (int k = 0; k < bb_total; k++) {
		int what = bb_what[k];
		BbSpot at = bb_spot_of(bb_first[k], bb_second[k], bb_state[k], bb_px, uv, edge, color.rgb);
		vec4 painted;
#ifdef BB_GLITCH
		if (what == 15) {
			vec2 push = bb_glitch_push(at);
			vec2 low = region.xy;
			vec2 high = region.xy + region.zw;
			vec4 l = texture(TEXTURE, clamp(UV + vec2(push.x - push.y, 0.0) * region.zw, low, high));
			vec4 m = texture(TEXTURE, clamp(UV + vec2(push.x, 0.0) * region.zw, low, high));
			vec4 r = texture(TEXTURE, clamp(UV + vec2(push.x + push.y, 0.0) * region.zw, low, high));
			l.rgb = bb_display(l.rgb);
			m.rgb = bb_display(m.rgb);
			r.rgb = bb_display(r.rgb);
			painted = bb_glitch(at, l, m, r);
		} else
#endif
		painted = bb_surface(what, color, at);
		float weight = bb_weight(what, at, bb_first[k].a);
		keep *= 1.0 - weight;
		color = mix(color, painted, weight);
		over = mix(over, vec4(painted.rgb * painted.a, painted.a), weight);
	}
)glsl";

// The same flash, overlay blend and HDR correction with or without surfaces.
const char *const END_PAINT = R"glsl(	if (bb_over) {
		over = mix(over, vec4(bb_flash.rgb * color.a, color.a), bb_flash.a);
		// What has to be blended over the picture below (taken for the texture's
		// own colors) so that the result is what the paint itself would give:
		// also in linear light, and where it glows brighter than the screen.
		float solid_here = max(COLOR.a, 0.001);
		float share = min(over.a / solid_here, 1.0);
		vec3 want = unpainted.rgb * (1.0 - share) + over.rgb / solid_here;
		vec3 paint = vec3(0.0);
		if (share > 0.002) {
			if (bb_mid.r > 0.4) {
				want = min(want, vec3(1.0));
				vec3 needed = (want - unpainted.rgb) / max(vec3(1.0) - unpainted.rgb, vec3(0.001));
				share = clamp(max(share, max(needed.r, max(needed.g, needed.b))), 0.0, 1.0);
				paint = (want - unpainted.rgb * (1.0 - share)) / share;
			} else {
				// In linear light, darkening a channel can require more coverage
				// than the sRGB weight. Cover enough of the base that no channel
				// would need negative paint (clipped to zero below).
				vec3 target = bb_output(want, 1.0);
				vec3 needed = (COLOR.rgb - target) / max(COLOR.rgb, vec3(0.000001));
				share = clamp(max(share, max(needed.r, max(needed.g, needed.b))), 0.0, 1.0);
				paint = (target - COLOR.rgb * (1.0 - share)) / share;
			}
			COLOR = vec4(max(paint, vec3(0.0)), share * COLOR.a);
		} else {
			COLOR = vec4(0.0);
		}
	} else {
		color.rgb = mix(color.rgb, bb_flash.rgb, bb_flash.a);
		keep *= 1.0 - bb_flash.a;
		// Only the painted share should pay the transfer's adjustment for
		// coverage and HDR highlights. Leave untouched pixels bit exact.
		if (keep < 1.0) {
			vec3 correction = COLOR.rgb - bb_output(unpainted.rgb, unpainted.a);
			COLOR = vec4(bb_output(color.rgb, color.a) + keep * correction, color.a);
		}
	}
}
)glsl";

const char *const AS_SHELL = R"glsl(
void vertex() {
	bb_mine = INSTANCE_CUSTOM;
	bb_opacity = MODEL_MATRIX[2].x;
	bb_clock = MODEL_MATRIX[2].y; // full precision, unlike INSTANCE_CUSTOM
	// Space beyond the nominal diameter for rising tips and falling drops.
	VERTEX *= 1.65;
	bb_px = VERTEX * bb_mine.w;
}

void fragment() {
	vec2 way = bb_px * (2.0 / max(bb_mine.w, 0.001));
	float spread = bb_mine.x;
	float clock = bb_clock;
	// Compatibility stores INSTANCE_CUSTOM in half precision. Use the
	// same discrete seed for branch decisions on every renderer.
	float seed = floor(bb_mine.z * 256.0 + 0.5) / 256.0;
	float turn = atan(way.y, way.x + 0.00001);
	float radius = length(way);
	float far = radius;
	float shape;
	bool hot = bb_kind == 2 || bb_kind == 6 || bb_kind == 13;
	if (bb_kind == 3 || bb_kind == 7) {
		// Intersect planes rather than jumping between faces at the corners.
		shape = 0.88;
		far = 0.0;
		for (int i = 0; i < 7; ++i) {
			float angle = seed * 6.28 + float(i) * 0.897598;
			far = max(far, dot(way, vec2(cos(angle), sin(angle))) * (0.94 + 0.13 * bb_dice(vec2(float(i), seed))));
		}
	} else if (hot) {
		float up = max(0.0, -way.y);
		float sway = sin(up * 4.0 - bb_phase(clock, 5.0) + seed * 40.0);
		vec2 flow = vec2((way.x + up * 0.09 * sway) * 0.39, way.y * 0.12 + bb_drift(clock, 0.24));
		float flicker = bb_clouds(flow + seed).r;
		float tongue = smoothstep(0.26, 0.72, flicker);
		shape = 0.81 + 0.23 * (flicker - 0.5) + up * (0.04 + 0.39 * tongue);
	} else if (bb_kind == 16 || bb_kind == 12) {
		float drop = 0.5 + 0.5 * cos(way.x * 17.0 + seed * 31.0);
		float drip = drop * (0.65 + 0.35 * sin(bb_phase(clock, 2.5) + way.x * 6.0));
		shape = 0.87 + max(way.y, 0.0) * 0.41 * drip;
	} else {
		shape = 0.90 + (bb_clouds(vec2(cos(turn), sin(turn)) * 0.14 + vec2(seed, bb_drift(clock, 0.12))).r - 0.5) * 0.22;
	}
	shape *= mix(0.48, 1.0, sqrt(spread));
	float soft = max(0.014, 1.35 / max(bb_mine.w, 1.0));
	float skin = (1.0 - smoothstep(shape - soft, shape + soft, far)) * (1.0 - smoothstep(1.46, 1.63, radius));
	float edge = smoothstep(shape * 0.68, shape, far);
	vec3 a = bb_color.rgb;
	vec3 b = bb_other.rgb;
	vec4 base = vec4(mix(b, a, 0.55 - way.y * 0.21), 1.0);
	BbSpot at = bb_spot_of(bb_color, bb_other, vec4(spread, bb_size, clock, seed), bb_px, way * 0.5 + 0.5, edge, base.rgb);
	vec4 painted = bb_surface(bb_kind, base, at);
	float veil = bb_kind == 7 || bb_kind == 6 || bb_kind == 18 ? 0.82 : (bb_kind == 5 || bb_kind == 11 || bb_kind == 19 ? 0.09 : 0.36);
	float shine = clamp(max(painted.r, max(painted.g, painted.b)) - max(a.r, max(a.g, a.b)), 0.0, 1.0);
	float alpha = clamp(veil + edge * 0.56 + shine, 0.0, 1.0);
	if (bb_kind == 3) {
		alpha = clamp(0.18 + edge * 0.76 + shine * 0.42, 0.0, 1.0);
		// A blue underside keeps the silhouette legible against light floors.
		painted.rgb = mix(painted.rgb, b, edge * smoothstep(-0.4, 0.8, way.y) * 0.78);
	} else if (bb_kind == 5) {
		painted.rgb *= 0.64;
		alpha = clamp(0.12 + edge * 0.40 + shine * 0.58, 0.0, 1.0);
	} else if (bb_kind == 2) {
		alpha = smoothstep(0.2, 0.8, radius) * 0.86 + 0.10;
		painted.rgb = mix(painted.rgb, mix(b, a, edge), 0.28);
	} else if (bb_kind == 15) {
		float band = bb_dice(vec2(floor(way.y * 9.0), floor(clock * 14.0) + seed));
		painted.rgb = mix(a, b, step(0.5, band));
		alpha *= smoothstep(0.27, 0.7, band);
	}
	alpha *= painted.a * skin * spread * bb_color.a;
	COLOR = vec4(bb_output(painted.rgb, alpha), alpha * bb_opacity);
}
)glsl";

// For shaders of the user's own. Everything of the status comes per canvas item
// (enemies share their material), so it is packed: Godot allows 16 such vectors
// in a shader. TEXTURE can't be handed to a function, so a macro reads it. (A
// uniform group must not be named like a macro: Godot then drops the include.)
const char *const INCLUDE_HEAD = R"glsl(// Statuses and hit flashes of BlastBullets2D (BulletHurtbox2D, BulletFactory2D.give_status)
// for a canvas_item shader of your own: include this file at the top,
//     #include "res://addons/blastbullets2d/shaders/status_surface.gdshaderinc"
// and end fragment() with
//     COLOR = bb_status(COLOR, UV);
// Written by tools/update_shaders.py from src/combat/status_shader2d.cpp: do not edit.
#ifndef BB_STATUS_SURFACE
#define BB_STATUS_SURFACE
#define BB_OWN 0
group_uniforms status_surface;
instance uniform vec4 bb_status_head = vec4(0.0); // the flash in pairs, how many there are
instance uniform vec4 bb_status_a0 = vec4(0.0); // both colors, strength and glow in pairs
instance uniform vec4 bb_status_b0 = vec4(0.0); // surface * 2 + spread, size in px, clock, number
instance uniform vec4 bb_status_a1 = vec4(0.0);
instance uniform vec4 bb_status_b1 = vec4(0.0);
instance uniform vec4 bb_status_a2 = vec4(0.0);
instance uniform vec4 bb_status_b2 = vec4(0.0);
instance uniform vec4 bb_status_a3 = vec4(0.0);
instance uniform vec4 bb_status_b3 = vec4(0.0);
uniform sampler2D bb_noise : filter_linear_mipmap, repeat_enable;
uniform vec4 bb_mid : source_color = vec4(0.5, 0.5, 0.5, 1.0);
group_uniforms;
)glsl";

const char *const INCLUDE_PAINT = R"glsl(
// Two numbers of 12 bits each (0 to 16) in every float.
vec4 bb_pairs(vec2 packed) {
	vec2 high = floor(packed / 4096.0);
	vec2 low = packed - high * 4096.0;
	return vec4(high.x, low.x, high.y, low.y) / 256.0;
}

vec4 bb_status_paint(vec4 given, vec2 uv, vec4 region, vec2 pixel, vec4 ring_a, vec4 ring_b) {
	vec2 span = max(abs(region.zw), vec2(0.000001));
	vec2 spot = (uv - region.xy) / span;
	vec2 px = (spot - 0.5) * span / max(pixel, vec2(0.000001));
	vec4 unpainted = vec4(bb_display(given.rgb), given.a);
	vec4 color = unpainted;
	float keep = 1.0;
	float empty = 0.0;
	for (int k = 0; k < 8; k++) {
		float turn = 0.7853982 * float(k);
		vec2 near = spot + vec2(cos(turn), sin(turn)) * 0.035;
		vec2 inside = step(vec2(0.0), near) * step(near, vec2(1.0));
		empty += 1.0 - (k < 4 ? ring_a[k] : ring_b[k - 4]) * inside.x * inside.y;
	}
	float edge = smoothstep(0.05, 0.6, empty / 8.0) * clamp(given.a, 0.0, 1.0);
	int count = int(bb_status_head.z);
	for (int k = 0; k < count; k++) {
		vec4 a = k == 0 ? bb_status_a0 : (k == 1 ? bb_status_a1 : (k == 2 ? bb_status_a2 : bb_status_a3));
		vec4 b = k == 0 ? bb_status_b0 : (k == 1 ? bb_status_b1 : (k == 2 ? bb_status_b2 : bb_status_b3));
		vec4 first = bb_pairs(a.xy);
		vec4 second = bb_pairs(a.zw);
		int what = int(floor(b.x * 0.5));
		b.x -= 2.0 * float(what);
		BbSpot at = bb_spot_of(first, second, b, px, spot, edge, color.rgb);
		vec4 painted = what == 15 ? bb_glitch(at, color, color, color) : bb_surface(what, color, at);
		float weight = bb_weight(what, at, first.a);
		keep *= 1.0 - weight;
		color = mix(color, painted, weight);
	}
	vec4 flash = bb_pairs(bb_status_head.xy);
	if (bb_status_head.w > 0.0) { flash.a = bb_status_head.w; }
	color.rgb = mix(color.rgb, flash.rgb, flash.a);
	keep *= 1.0 - flash.a;
	vec3 correction = given.rgb - bb_output(unpainted.rgb, unpainted.a);
	return keep < 1.0 ? vec4(bb_output(color.rgb, color.a) + keep * correction, color.a) : given;
}

#define BB_SPAN max(abs(REGION_RECT.zw), vec2(0.000001))
#define BB_NEAR(uv, x, y) texture(TEXTURE, REGION_RECT.xy + clamp((uv - REGION_RECT.xy) / BB_SPAN + vec2(x, y), vec2(0.0), vec2(1.0)) * BB_SPAN).a
#define BB_RING_A(uv) vec4(BB_NEAR(uv, 0.035, 0.0), BB_NEAR(uv, 0.02475, 0.02475), BB_NEAR(uv, 0.0, 0.035), BB_NEAR(uv, -0.02475, 0.02475))
#define BB_RING_B(uv) vec4(BB_NEAR(uv, -0.035, 0.0), BB_NEAR(uv, -0.02475, -0.02475), BB_NEAR(uv, 0.0, -0.035), BB_NEAR(uv, 0.02475, -0.02475))
#define bb_status(color, uv) (bb_status_head.z > 0.0 ? bb_status_paint(color, uv, REGION_RECT, TEXTURE_PIXEL_SIZE, BB_RING_A(uv), BB_RING_B(uv)) : (color))
#endif
)glsl";

// Even an unused material int turns a constant-color lit shader grey on
// SwiftShader GLES 4. Samplers work. Keep the same lighting and precision:
// one float texel per uniform, plus a source_color reference for HDR.
const char *const TEXTURE_INPUTS = R"glsl(
uniform sampler2D bb_data : filter_nearest, repeat_disable, hint_default_transparent;
uniform sampler2D bb_reference : source_color, filter_nearest, repeat_disable;
vec4 bb_read(int i) {
	return texelFetch(bb_data, ivec2(i, 0), 0);
}
#define bb_mid texelFetch(bb_reference, ivec2(0), 0)
#define bb_over (bb_mid.g > 0.5)
#define bb_flash bb_read(1)
#define bb_count int(bb_read(0).x)
#ifdef BB_SHELL
#define bb_kind int(bb_read(2).x)
#define bb_color bb_read(3)
#define bb_other bb_read(4)
#define bb_size bb_read(5).y
#endif
)glsl";

String transfer_without_mid() {
	String transfer = TRANSFER;
	const int64_t from = transfer.find("uniform vec4 bb_mid"); // (up in the group)
	transfer = transfer.substr(0, from) + transfer.substr(transfer.find("\n", from) + 1);
	return transfer;
}

} // namespace

bool status_uses_texture2d() {
	static const bool broken_blocks = RenderingServer::get_singleton()->get_video_adapter_api_version().contains("SwiftShader 4.");
	return broken_blocks;
}

String status_include_code2d() {
	String code = transfer_without_mid();
	for (const char *part : { SURFACES, GLITCH, CHOOSE, INCLUDE_PAINT }) {
		code += part;
	}
	return INCLUDE_HEAD + shader_with_private_names2d(code);
}

String flash_shader_code2d() {
	const String inputs = status_uses_texture2d() ? String(TEXTURE_INPUTS) + transfer_without_mid() : String(FLASH_UNIFORMS) + TRANSFER;
	return String("shader_type canvas_item;\n") + inputs + "void fragment() {\n" + BEGIN_PAINT + END_PAINT;
}

// bb_surface() without the lines of the surfaces that are not in `surfaces`:
// Godot leaves out functions nobody calls.
static String choose_among(uint32_t surfaces) {
	constexpr uint32_t WITH_CELLS = 1u << 3 | 1u << 4 | 1u << 6 | 1u << 7 | 1u << 8; // those of bb_cells_of
	String code = CHOOSE;
	for (int id = 0; id < 32; ++id) {
		const int64_t from = (surfaces >> id & 1u) != 0 ? -1 : code.find(vformat("\tif (what == %d)", id));
		if (from >= 0) {
			code = code.erase(from, code.find("\n", from) + 1 - from);
		}
	}
	return (surfaces & WITH_CELLS) != 0 ? code : code.replace("bb_cells_of(what, at)", "vec3(0.0)");
}

String status_shader_code2d(bool shell, const std::vector<String> &own, uint32_t surfaces) {
	if (!own.empty()) {
		surfaces = ALL_STATUS_SURFACES2D;
	}
	String code = "shader_type canvas_item;\nrender_mode unshaded;\n";
	code += vformat("#define BB_LAYERS %d\n#define BB_OWN %d\n", STATUS_LAYERS2D, (int64_t)own.size());
	if (shell) {
		code += "#define BB_SHELL 1\n";
	} else {
		if ((surfaces >> 15 & 1u) != 0) {
			code += "#define BB_GLITCH 1\n";
		}
		code = code.replace("render_mode unshaded;\n", ""); // lights fall on what has a status like on everything else
	}
	String rest = choose_among(surfaces) + (shell ? String(AS_SHELL) : String(ON_PICTURE) + BEGIN_PAINT + LAYERS + END_PAINT);
	String head;
	if (status_uses_texture2d()) {
		head = String(TEXTURE_INPUTS) + "uniform sampler2D bb_noise : filter_linear_mipmap, repeat_enable;\n" + transfer_without_mid();
		rest = rest.replace("bb_what[k]", "int(bb_read(4 * k + 2).x)")
					   .replace("bb_first[k]", "bb_read(4 * k + 3)")
					   .replace("bb_second[k]", "bb_read(4 * k + 4)")
					   .replace("bb_state[k]", "bb_read(4 * k + 5)");
	} else {
		head = String(UNIFORMS) + FLASH_UNIFORMS + TRANSFER;
	}
	for (const char *part : { PASSED_ON, SURFACES, shell ? "" : GLITCH }) {
		head += part;
	}
	if (!own.empty()) {
		const String users = status_own_code_text2d(own, head, rest);
		return code + head + users + rest;
	}
	return code + head + rest;
}

} // namespace BlastBullets2D
