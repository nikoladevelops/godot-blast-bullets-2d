// The shader of every BulletLook2D and LookBurst2D (canvas_item, all
// renderers, no compute, no GPU particles nodes).
//
// One bullet is one MultiMesh instance and the look's whole mesh: a quad per
// body, tail piece, particle and satellite. Nothing is simulated: every quad's
// place follows from the bullet's clock, its last step and its wake, so a
// bullet costs the CPU a few numbers per tick whatever it wears.
//
// What an instance carries (look/look_instance2d.hpp writes it):
//   transform            the bullet, its axes as long as its size in px
//   the two spare floats the px it moved in the last tick (MODEL_MATRIX[2].xy:
//                        Godot fills the matrix from the instance's two rows of
//                        four floats and never reads the third of either). A
//                        ghost (afterglow, burst): its birth on the ghosts'
//                        clock and a number of its own.
//   INSTANCE_CUSTOM      zw its clock and its seed; xy its wake (its velocity
//                        eased over LOOK_WAKE_SEC2D), or, for a look that
//                        leaves something behind, where to find its path
//                        (look/look_paths2d.hpp): tails bend along it, smoke
//                        stays where it was left
#include "look/look_shader2d.hpp"

#include "look/look_layer2d.hpp"

#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

const char *const HEAD = R"glsl(
uniform vec4 bb_layer[BB_LAYERS * 6];
uniform ivec4 bb_what[BB_LAYERS]; // kind, picture, quads, own texture + 8 x how it takes the bullet's color
uniform sampler2D bb_colors : source_color, filter_linear, repeat_disable;
uniform float bb_color_rows = 1.0;
uniform vec4 bb_look = vec4(1.0, 0.0, 0.0, 0.0);     // size, random hue, hue per second, brightness
uniform vec4 bb_sweep = vec4(1.0, 0.0, 0.0, 0.0);    // the look's gradient: length, turns per second
#ifdef BB_ATLAS
uniform sampler2D bb_shapes : filter_linear_mipmap, repeat_disable;
#endif
#ifdef BB_NOISE
uniform sampler2D bb_noise : filter_linear_mipmap, repeat_enable;
#endif
#if BB_OWN > 0
uniform sampler2D bb_own_0 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if BB_OWN > 1
uniform sampler2D bb_own_1 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if BB_OWN > 2
uniform sampler2D bb_own_2 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if BB_OWN > 3
uniform sampler2D bb_own_3 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if BB_OWN > 4
uniform sampler2D bb_own_4 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if BB_OWN > 5
uniform sampler2D bb_own_5 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#ifdef BB_GHOST
uniform float bb_now_sec = 0.0;
uniform vec4 bb_flash = vec4(0.15, 0.6, 1.4, 0.0);   // seconds, from, to
#else
uniform float bb_back = 0.0;       // the part of the last tick still to be shown
#endif
#ifdef BB_PATHS
uniform sampler2DArray bb_paths : filter_nearest, repeat_disable;
uniform int bb_path_rate = 30;     // places per second
uniform float bb_step_sec = 0.0;   // the world's last tick
#endif
uniform float bb_art = 0.0;        // how far the bullet's own texture is turned from its flight

#ifdef BB_NOISE
// Two smooth noises (0..1) that repeat after 1.0.
vec2 look_noise(vec2 uv) {
	return texture(bb_noise, uv).rg;
}
#endif

const float BB_CLOCK = 32.0;
const float BB_WAKE = 0.08;

varying vec2 bb_at;                // the picture's square, -1..1 (textures: 0..1)
varying vec4 bb_tint;
varying vec2 bb_shade;             // where on the gradient, how much the picture moves that
varying flat vec4 bb_info;         // picture, seed 0..1, picture clock, glow
varying flat vec2 bb_rows;         // the gradient's row, own texture
varying flat vec4 bb_dye;          // the bullet's color at full light; how much it replaces the hue, below 0: it tints
#ifdef BB_HUE
varying flat vec2 bb_hue;
#endif
#ifdef BB_SWEEP
varying vec2 bb_swept;           // where on the look's gradient, whether at all
#endif

#if BB_OWN_COLOR
varying vec2 bb_spot;             // seen from the bullet, in its sizes
varying flat vec2 bb_moment;      // the bullet's clock, its number 0..1
#endif

vec4 bb_roll(uvec4 v) {
	v = v * 1664525u + 1013904223u;
	v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
	v ^= v >> uvec4(16u);
	v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
	return vec4(v & uvec4(65535u)) / 65535.0;
}

// smoothstep() for edges in any order: GLSL leaves open what its own gives when
// the first one is not the smaller one.
float bb_smooth(float none, float full, float x) {
	float way = clamp((x - none) / (full - none), 0.0, 1.0);
	return way * way * (3.0 - 2.0 * way);
}

// atan() of the middle is open, too.
float bb_angle(vec2 v) {
	return atan(v.y, v.x == 0.0 && v.y == 0.0 ? 1.0 : v.x);
}

vec2 bb_turned(vec2 v, float angle) {
	float c = cos(angle);
	float s = sin(angle);
	return vec2(v.x * c - v.y * s, v.x * s + v.y * c);
}

vec2 look_turned(vec2 v, float angle) {
	return bb_turned(v, angle);
}

#ifdef BB_PATHS
struct BbPath {
	ivec2 texel;
	int shift;      // the layer its ring begins at
	bool is_mended; // it jumped: an older path is still in the ring
	float start;    // on its clock
	vec2 head;      // where it is ...
	float clock;    // ... at the end of the last tick
};

vec2 bb_place(BbPath path, int k) {
	return texelFetch(bb_paths, ivec3(path.texel, (k + path.shift) & 31), 0).rg;
}

// Where the bullet was at a moment of its clock, and how fast it flew (px/s):
// a smooth line through the places it noted (LookPaths2D::place_at is this one
// on the CPU).
vec2 bb_flown(BbPath path, float moment, out vec2 speed) {
	float rate = float(bb_path_rate);
	float end = path.clock * rate;
	// The clock comes as a half float: the newest place counts once it is there
	// for certain, the oldest one no longer.
	int last = int(floor(end - 0.08));
	int first = max(int(floor(path.start * rate)), last - 30);
	last = max(last, first);
	vec2 tip = path.head;
	if (path.is_mended && moment < path.start) { // left before the jump
		first = last - 30;
		last = max(int(floor(path.start * rate)) - 1, first);
		end = float(last);
		tip = bb_place(path, last);
	}
	float at = clamp(moment * rate, float(first), end);
	int k = min(int(floor(at)), last);
	bool to_tip = k >= last;
	float h = to_tip ? max(end - float(k), 0.01) : 1.0;
	vec2 p0 = bb_place(path, k);
	vec2 p1 = to_tip ? tip : bb_place(path, k + 1);
	vec2 line = (p1 - p0) / h;
	vec2 m0 = k > first ? (p1 - bb_place(path, k - 1)) / (h + 1.0) : line;
	vec2 m1 = to_tip ? line * 2.0 - m0 : (k + 1 < last ? (bb_place(path, k + 2) - p0) * 0.5 : (tip - p0) / (end - float(k)));
	float u = clamp((at - float(k)) / h, 0.0, 1.0);
	vec2 a = m0 * h;
	vec2 b = m1 * h;
	vec2 d = p1 - p0;
	speed = (a + ((d * 3.0 - a * 2.0 - b) * 2.0 + (a + b - d * 2.0) * 3.0 * u) * u) / h * rate;
	return p0 + (a + (d * 3.0 - a * 2.0 - b + (a + b - d * 2.0) * u) * u) * u;
}

#ifdef BB_HAS_TAIL
// How long ago it was `px` back along its way, `most_sec` where that is longer.
float bb_sec_back(BbPath path, float px, float most_sec) {
	float rate = float(bb_path_rate);
	float end = path.clock * rate;
	int last = int(floor(end - 0.08));
	int first = max(int(floor(path.start * rate)), last - 30);
	vec2 from = path.head;
	float at = end;
	for (int k = max(last, first); k >= first && end - at < most_sec * rate; k--) {
		vec2 to = bb_place(path, k);
		float way = distance(from, to);
		if (way > px) {
			return min((end - mix(at, float(k), px / way)) / rate, most_sec);
		}
		px -= way;
		from = to;
		at = float(k);
	}
	return most_sec;
}
#endif
#endif
)glsl";

const char *const VERTEX_START = R"glsl(
void vertex() {
	int l = int(UV.x * 0.5);
	int quad = int(UV.y * 0.5);
	vec2 corner = UV - vec2(float(l), float(quad)) * 2.0;
	vec2 place = VERTEX;
	ivec4 kind = bb_what[l];
	vec4 light = bb_layer[l * 6];
	vec4 size = bb_layer[l * 6 + 1];
	vec4 own = bb_layer[l * 6 + 2];
	vec4 more = bb_layer[l * 6 + 3];
	vec4 turn = bb_layer[l * 6 + 4];
	vec4 life = bb_layer[l * 6 + 5];

	vec2 axis_x = MODEL_MATRIX[0].xy;
	vec2 axis_y = MODEL_MATRIX[1].xy;
	vec2 head = MODEL_MATRIX[3].xy;
	float unit = sqrt(length(axis_x) * length(axis_y));
	vec2 front = bb_turned(axis_x / max(length(axis_x), 0.0001), -bb_art);
	vec2 aside_of_front = bb_turned(axis_y / max(length(axis_y), 0.0001), -bb_art);
	bb_at = vec2(0.0);
	bb_tint = vec4(0.0);
	bb_shade = vec2(0.0);
	bb_info = vec4(0.0);
	int dyed = kind.w / 8; // LookPaint2D's Dye
	bb_rows = vec2((float(l) + 0.5) / bb_color_rows, float(kind.w % 8));
	float value = max(COLOR.r, max(COLOR.g, COLOR.b));
	bb_dye = vec4(1.0, 1.0, 1.0, 0.0);
	if (dyed == 2) {
		value = 1.0;
	} else if (value > 0.0001) {
		float poor = min(COLOR.r, min(COLOR.g, COLOR.b)) / value;
		bb_dye = vec4(COLOR.rgb / value, dyed == 1 ? -1.0 : clamp((1.0 - poor) * 5.0, 0.0, 1.0));
	}
#ifdef BB_SWEEP
	bb_swept = vec2(0.0);
#endif
	VERTEX = head;
	int bits = int(abs(INSTANCE_CUSTOM.w) + 0.5) - 1;
	bool is_old = INSTANCE_CUSTOM.w < 0.0;
	uint part = floatBitsToUint(abs(INSTANCE_CUSTOM.z));
	uint seed = uint((bits >> 5) & 15) + (INSTANCE_CUSTOM.z < 0.0 ? 16u : 0u) + (((part >> 23u) - 127u) & 15u) * 32u;
	float clock = float(bits & 31) + uintBitsToFloat((part & 0x7FFFFFu) | 0x3F800000u) - 1.0;
	vec2 wake = INSTANCE_CUSTOM.xy;
#ifdef BB_PATHS
	uint halves = packHalf2x16(INSTANCE_CUSTOM.xy);
	int code = int((halves & 65535u) - 1024u) | int((halves >> 16u) - 1024u) << 14;
	BbPath path;
	int row = code & 0x3FFFFF;
	int path_width = textureSize(bb_paths, 0).x;
	path.texel = ivec2(row % path_width, row / path_width);
	path.shift = (code >> 22) & 31;
	path.is_mended = ((code >> 27) & 1) == 1;
	vec2 begun = texelFetch(bb_paths, ivec3(path.texel, 32), 0).rg;
	path.start = begun.x;
	path.head = head;
	path.clock = clock;
	float lag = min(BB_WAKE, clock - path.start);
	vec2 flown_at;
	wake = lag > 0.004 ? (head - bb_flown(path, clock - lag, flown_at)) / lag : vec2(0.0);
#endif
#ifdef BB_GHOST
	float since = max(bb_now_sec - MODEL_MATRIX[2].x, 0.0);
	vec2 now = wake;
	seed += uint(MODEL_MATRIX[2].y + 0.5) * 512u; // a turned canvas item leaves it a hair off
	#ifndef BB_BURST
	clock += since;
	if (clock >= BB_CLOCK) {
		clock -= BB_CLOCK;
		is_old = true;
	}
	#endif
#else
	const float since = 0.0;
	vec2 step_px = MODEL_MATRIX[2].xy;
	vec2 now = wake;
	float moved = length(step_px);
	#ifdef BB_PATHS
	if (moved > 0.0001) {
		now = step_px / moved * max(length(wake), 1.0);
	}
	clock = max(clock - bb_step_sec * begun.y * bb_back, 0.0); // its own slow motion included
	#else
	float wake_speed = length(wake);
	if (moved > 0.0001 && wake_speed > 0.0001) {
		// On a circle the eased velocity is shorter by just this lag.
		float lag = dot(step_px, wake) / (moved * wake_speed);
		now = step_px / moved * wake_speed / max(lag, 0.5);
		// The tick as the bullet lived it (its own slow motion included).
		clock = max(clock - min(moved / length(now), 0.1) * bb_back, 0.0);
	}
	#endif
	head -= step_px * bb_back;
#endif
	#ifdef BB_PATHS
		#ifdef BB_GHOST
	float drawn_clock = path.clock;
		#else
	float drawn_clock = clock;
		#endif
	#endif
	unit *= bb_look.x;
	vec4 dice = bb_roll(uvec4(seed, uint(l), 3u, 1u));
#ifdef BB_HUE
	float hue_roll = bb_roll(uvec4(seed, uint(l), 3u, 17u)).x; // a piece of a layer rolls its own
#endif
	float alpha = 1.0;
	vec2 center = head;
	bool shown = unit > 0.0;
#ifdef BB_BURST
	shown = shown && bb_now_sec >= MODEL_MATRIX[2].x; // its time has come (LookBurst2D.delay_sec)
#endif
)glsl";

const char *const VERTEX_TAIL = R"glsl(
#ifdef BB_HAS_TAIL
	if (kind.x == 1) {
		float along = (float(quad) + corner.x) / float(kind.z);
		float long_sec = min(size.x * unit / max(length(wake), 1.0), clamp(path.clock - path.start, 0.0, 1.0));
		long_sec = bb_sec_back(path, size.x * unit, long_sec); // it was faster before: no longer than it is
		float rest_sec = long_sec - since;
		shown = shown && rest_sec > 0.0;
		vec2 flight;
		vec2 spot = bb_flown(path, max(drawn_clock - along * max(rest_sec, 0.0), path.start), flight);
	#ifndef BB_GHOST
		// Between two ticks the bullet is drawn on a straight line: its tail
		// begins at the bullet all the same.
		spot += (head - bb_flown(path, max(drawn_clock, path.start), flown_at)) * (1.0 - along) * (1.0 - along);
	#endif
		vec2 dir = length(flight) > 0.01 ? flight / length(flight) : front;
		vec2 aside = vec2(-dir.y, dir.x);
		float gone = clamp((along * max(rest_sec, 0.0) + since) / max(long_sec, 0.0001), 0.0, 1.0);
		float sway = own.y * sin(gone * own.z - clock * own.w + more.x) * smoothstep(0.0, 0.25, gone);
		if (own.x > 0.0 && along > 0.0) {
			float point = float(quad) + corner.x;
			sway += own.x * (bb_roll(uvec4(seed, uint(point), uint(clock * 20.0), uint(l))).x * 2.0 - 1.0) * smoothstep(0.0, 0.3, along);
		}
		float half_width = mix(size.y, size.z, gone) * 0.5 * unit;
	#ifdef BB_GHOST
		half_width *= mix(1.0, smoothstep(0.0, 0.35, along), clamp(since * 12.0, 0.0, 1.0)); // nothing pushes the tip any more
	#endif
		VERTEX = spot + aside * (sway * unit + (corner.y * 2.0 - 1.0) * half_width);
		bb_at = vec2(gone, corner.y * 2.0 - 1.0);
		bb_shade = vec2(gone, 0.0);
		bb_tint = vec4(1.0);
		bb_info = vec4(kind.y >= 200 ? float(kind.y) : -1.0, dice.x, clock * light.w, size.w);
	}
#endif
)glsl";

const char *const VERTEX_PARTICLES = R"glsl(
#ifdef BB_HAS_PARTICLES
	if (kind.x == 2) {
		float life_sec = BB_CLOCK / life.x;
		uint n = uint(quad);
	#ifdef BB_BURST
		float age01 = since / (life_sec * (0.7 + 0.3 * bb_roll(uvec4(seed, n, 77u, uint(l))).y));
		float age = since;
		uint round_id = 0u;
		shown = shown && age01 < 1.0;
	#else
		float t = clock / life_sec + (float(quad) + bb_roll(uvec4(seed, n, 77u, uint(l))).x) / float(kind.z);
		float age01 = fract(t);
		float age = age01 * life_sec;
		uint round_id = uint(mod(floor(t), life.x));
		// Born before the bullet was, or after it was gone.
		shown = shown && (is_old || age <= clock || more.w >= 1.0) && age >= since;
	#endif
		vec4 r = bb_roll(uvec4(seed, n, round_id, 1u + uint(l) * 8u));
		vec4 q = bb_roll(uvec4(seed, n, round_id, 2u + uint(l) * 8u));
	#ifdef BB_PATHS
		// It stays where it was left, and leaves the way the bullet flew then.
		vec2 flight;
		vec2 left_at = bb_flown(path, drawn_clock + since - age, flight);
		vec2 ahead = mix(flight, now, more.w);
		vec2 nose = length(ahead) > 0.01 ? ahead / length(ahead) : front;
	#elif defined(BB_BURST)
		vec2 nose = front;
	#else
		vec2 nose = length(now) > 0.0001 ? now / length(now) : front;
	#endif
		vec2 out_dir = bb_turned(nose, own.z + own.w * (r.z - 0.5));
		vec2 motion = out_dir * own.y * (0.4 + 0.6 * r.w) * unit;
		float flown = more.z > 0.0 ? (1.0 - exp(-more.z * age)) / more.z : age;
		vec2 offset = bb_turned(bb_turned(vec2(1.0, 0.0), r.x * TAU) * sqrt(r.y) * own.x * unit, turn.x * age);
	#ifdef BB_BURST
		vec2 from = head + wake * more.w * flown;
	#elif defined(BB_PATHS)
		vec2 from = mix(left_at, head + wake * since, more.w);
	#else
		vec2 from = head + wake * since;
	#endif
		center = from + offset + motion * flown + more.xy * unit * age * age * 0.5;
		float px = mix(size.x, size.y, age01) * (1.0 + size.z * (q.x * 2.0 - 1.0)) * unit;
		px *= smoothstep(0.0, max(turn.w, 0.0001), age01);
		float angle = q.y * TAU;
		if (turn.z > 3.5) {
			angle = 0.0;
		} else if (turn.z > 2.5) {
			vec2 going = motion * exp(-more.z * age) + more.xy * unit * age;
	#ifdef BB_BURST
			going += wake * more.w * exp(-more.z * age);
	#else
			going += wake * more.w;
	#endif
			angle = length(going) > 0.0001 ? atan(going.y, going.x) : atan(out_dir.y, out_dir.x);
		} else if (turn.z > 1.5) {
			angle = atan(out_dir.y, out_dir.x);
		} else if (turn.z > 0.5) {
			angle = atan(nose.y, nose.x);
		}
		angle += turn.y * age * (q.z < 0.5 ? -1.0 : 1.0);
		VERTEX = center + bb_turned(place * vec2(px * size.w, px), angle);
		bb_at = corner * 2.0 - 1.0;
		bb_shade = vec2(age01, 0.0);
		bb_tint = vec4(1.0);
		bb_info = vec4(float(kind.y), r.x, clock * light.w, 0.0);
		if (kind.y <= 1) {
			float frames = life.y * life.z;
			float frame = min(floor(age01 * frames), frames - 1.0);
			bb_at = (corner + vec2(mod(frame, life.y), floor(frame / life.y))) / life.yz;
		}
	#ifdef BB_HUE
		hue_roll = q.w;
	#endif
	}
#endif
)glsl";

const char *const VERTEX_REST = R"glsl(
#ifdef BB_HAS_SATELLITES
	if (kind.x == 3) {
		vec4 r = bb_roll(uvec4(seed, uint(quad), 11u, uint(l)));
		float angle = (float(quad) / float(kind.z) + dice.y) * TAU + own.z * clock;
		float radius = own.x * (1.0 + own.y * (r.x * 2.0 - 1.0)) * (1.0 + more.x * sin(clock * more.y + r.y * TAU)) * unit;
		vec2 around = vec2(cos(angle), sin(angle));
		vec2 ring_x = front;
		vec2 ring_y = vec2(-ring_x.y, ring_x.x);
		if (own.w < 0.999) {
			// A tilted ring stands still in the world: a planet's, not a wheel's.
			ring_x = vec2(1.0, 0.0);
			ring_y = vec2(0.0, 1.0);
		}
		vec2 spot = (ring_x * around.x + ring_y * around.y * own.w) * radius;
		vec2 along = (ring_y * around.x * own.w - ring_x * around.y) * (own.z < 0.0 ? -1.0 : 1.0);
		float depth = 1.0 + 0.3 * around.y * sqrt(max(1.0 - own.w * own.w, 0.0));
		float px = size.x * (1.0 + size.y * (r.z * 2.0 - 1.0)) * unit * depth;
	#ifdef BB_GHOST
		float gone = clamp(since / 0.4, 0.0, 1.0);
		alpha = 1.0 - gone * gone;
		shown = shown && gone < 1.0;
		spot += (along * abs(own.z) * radius * 0.6 + spot * 3.5) * since;
	#endif
	#ifdef BB_HUE
		hue_roll = fract(r.y * 7.0 + r.w);
	#endif
		vec2 face = turn.z > 3.5 ? vec2(1.0, 0.0) : turn.z > 2.5 ? along : (turn.z > 1.5 ? spot : (turn.z > 0.5 ? ring_x : bb_turned(vec2(1.0, 0.0), r.w * TAU)));
		vec2 dir = bb_turned(face / max(length(face), 0.0001), size.w * clock);
		vec2 p = place * vec2(px * size.z, px);
		center = head + spot;
		VERTEX = center + dir * p.x + vec2(-dir.y, dir.x) * p.y;
		bb_at = kind.y <= 1 ? corner : corner * 2.0 - 1.0;
		bb_shade = vec2(0.0, 1.0);
		bb_tint = vec4(vec3(min(depth, 1.0)), 1.0);
		bb_info = vec4(float(kind.y), r.y, clock * light.w, 0.0);
	}
#endif
#ifdef BB_HAS_BODY
	if (kind.x == 0) {
		float grown = size.x * (1.0 + own.z * sin(clock * own.w + dice.z * TAU));
	#ifdef BB_BURST
		float done = clamp(since / bb_flash.x, 0.0, 1.0);
		grown = size.x * mix(bb_flash.y, bb_flash.z, 1.0 - (1.0 - done) * (1.0 - done));
		alpha = 1.0 - done;
		shown = shown && done < 1.0;
	#elif defined(BB_GHOST)
		float done = clamp(since / 0.1, 0.0, 1.0);
		alpha = 1.0 - done;
		shown = shown && done < 1.0;
	#endif
		// The bullet's own texture keeps the shape of the bullet, everything
		// else is a square of its size.
		vec2 ax = kind.y == 0 ? axis_x * bb_look.x : front * unit;
		vec2 ay = kind.y == 0 ? axis_y * bb_look.x : aside_of_front * unit;
		if (life.x > 0.5) { // stands upright in the world
			ax = vec2(unit, 0.0);
			ay = vec2(0.0, unit);
		}
		vec2 p = bb_turned(place * vec2(size.y, 1.0) * grown, size.z + size.w * clock) + own.xy;
		center = head;
		VERTEX = head + ax * p.x + ay * p.y;
		bb_at = kind.y <= 1 ? corner : corner * 2.0 - 1.0;
		bb_shade = vec2(0.0, 1.0);
		bb_tint = vec4(1.0);
		bb_info = vec4(float(kind.y), dice.x, clock * light.w, 0.0);
	}
#endif
	if (!shown) {
		VERTEX = head;
	}
	bb_tint *= vec4(vec3(light.x * bb_look.w * value), alpha * COLOR.a);
	if (kind.x == 1) {
		bb_rows.y = bb_info.w; // a tail's fraying
	}
	bb_info.w = light.y;
#ifdef BB_HUE
	float turned_hue = dyed == 2 ? 0.0 : (hue_roll - 0.5) * light.z + (dice.w - 0.5) * bb_look.y + clock * bb_look.z;
	bb_hue = vec2(cos(turned_hue), sin(turned_hue));
#endif
#ifdef BB_SWEEP
	vec2 nose_dir = length(now) > 0.0001 ? now / length(now) : front;
	vec2 from_head = (VERTEX - head) / max(unit * bb_sweep.x, 0.0001);
	bb_swept.y = dyed == 2 ? 0.0 : 1.0;
	#if BB_SWEEP == 1
	bb_swept.x = 0.5 - dot(from_head, nose_dir);
	#elif BB_SWEEP == 2
	bb_swept.x = 0.5 + nose_dir.x * from_head.y - nose_dir.y * from_head.x;
	#else
	bb_swept.x = 0.5 - 0.5 * cos((clock * bb_sweep.y + dice.w * bb_sweep.z) * TAU);
	#endif
#endif
#if BB_OWN_COLOR || BB_OWN_MOVE
	float number = bb_roll(uvec4(seed, 5u, 9u, 13u)).x;
	vec2 left = vec2(-front.y, front.x);
	vec2 spot = vec2(dot(VERTEX - head, front), dot(VERTEX - head, left)) / max(unit, 0.0001);
	#if BB_OWN_COLOR
	bb_spot = spot;
	bb_moment = vec2(clock, number);
	#endif
	#if BB_OWN_MOVE
	spot = shown ? look_move(spot, clock, number) : vec2(0.0);
	VERTEX = head + (front * spot.x + left * spot.y) * unit;
	#endif
#endif
}
)glsl";

// Every picture answers how far from its hot middle a point is (0..1, the
// place on the gradient), how much of it is there, and how bright it is.
const char *const PICTURES = R"glsl(
vec3 bb_draw_picture(int picture, vec2 p, float t, float seed) {
	float d = length(p);
#ifdef BB_ATLAS
	if (picture >= 100) {
		int tile = picture - 100;
		vec2 cell = vec2(float(tile % 8), float(tile / 8));
		vec2 s = texture(bb_shapes, (cell + clamp(p * 0.5 + 0.5, 0.0, 1.0)) / vec2(8.0, 4.0)).rg;
		return vec3(1.0 - s.g * 0.9, s.g, s.r);
	}
#endif
#ifdef BB_P10 // glow
	if (picture == 10) {
		return vec3(1.0 - bb_smooth(0.55, 0.12, d), max(bb_smooth(0.42, 0.3, d), pow(max(1.0 - d, 0.0), 2.4)), 1.0);
	}
#endif
#ifdef BB_P11 // fire
	if (picture == 11) {
		vec2 f = vec2(p.x > 0.0 ? p.x * 1.15 : p.x * 0.8, p.y);
		vec2 q = vec2(f.x * 0.28 + t + seed, f.y * 0.34 + seed * 3.0);
		float n = texture(bb_noise, q).r * 0.65 + texture(bb_noise, q * 2.0 + vec2(t, 0.0)).g * 0.35;
		float heat = 1.08 - length(f) * 1.18 + (n - 0.5) * (0.75 + 0.7 * bb_smooth(0.3, -0.9, p.x));
		return vec3(1.0 - smoothstep(0.12, 0.85, heat), smoothstep(0.02, 0.3, heat) * bb_smooth(1.0, 0.86, d), 1.0);
	}
#endif
#ifdef BB_P12 // crystal
	if (picture == 12) {
		vec2 q = abs(p);
		float edge = 0.92 - (q.x * 0.95 + q.y * 2.1);
		float face = (p.y < 0.0 ? 1.0 : 0.55) * (p.x > 0.12 ? 1.0 : 0.78);
		float line = bb_smooth(0.05, 0.0, q.y) * 0.5 + bb_smooth(0.05, 0.0, abs(p.x - 0.12)) * 0.4;
		float glint = pow(max(0.0, 1.0 - abs(fract(t * 2.0 + seed) * 6.0 - 3.0 - p.x + p.y)), 3.0);
		return vec3(1.0 - clamp(face * 0.7 + line + glint, 0.0, 1.0), smoothstep(0.0, 0.07, edge) * 0.92 + pow(max(1.0 - d, 0.0), 2.0) * 0.25, 1.0);
	}
#endif
#ifdef BB_P13 // drop
	if (picture == 13) {
		float a = bb_angle(p);
		float r = 0.72 + 0.07 * sin(a * 3.0 + t * TAU * 5.0 + seed * 9.0) + 0.05 * sin(a * 2.0 - t * TAU * 7.0);
		float n = texture(bb_noise, p * 0.22 + vec2(seed, t)).r;
		float spot = bb_smooth(0.24, 0.08, length(p - vec2(-0.26, -0.3)));
		float hot = clamp(bb_smooth(r, r * 0.35, d) * 0.55 + (n - 0.5) * 0.5 + spot, 0.0, 1.0);
		return vec3(1.0 - hot, bb_smooth(r + 0.05, r - 0.05, d) + pow(max(1.0 - d, 0.0), 2.0) * 0.4, 1.0);
	}
#endif
#ifdef BB_P14 // electric
	if (picture == 14) {
		float a = bb_angle(p);
		float k = floor(t * 36.0);
		float n1 = texture(bb_noise, vec2(a / TAU + k * 0.37 + seed, k * 0.131)).r - 0.5;
		float n2 = texture(bb_noise, vec2(a / TAU * 2.0 + k * 0.71, seed + k * 0.217)).g - 0.5;
		float n3 = texture(bb_noise, vec2(d * 0.35 + k * 0.53, seed + k * 0.19)).r - 0.5;
		float ring = 0.018 / max(abs(d - 0.6 - n1 * 0.55), 0.006) + 0.012 / max(abs(d - 0.42 - n2 * 0.6), 0.006);
		float spokes = 0.05 / max(abs(sin(a * 2.0 + n3 * 9.0 + k * 1.7)) * d * 2.2, 0.03);
		float core = bb_smooth(0.34, 0.1, d);
		float there = clamp(ring * 0.55 + spokes * 0.3 * bb_smooth(0.9, 0.2, d) + core, 0.0, 1.0) * bb_smooth(1.0, 0.78, d);
		return vec3(1.0 - clamp(core + ring * 0.18, 0.0, 1.0), there + pow(max(1.0 - d, 0.0), 2.0) * 0.45, 1.0);
	}
#endif
#ifdef BB_P15 // swirl
	if (picture == 15) {
		float a = bb_angle(p);
		float arms = 0.5 + 0.5 * sin(a * 3.0 + log(max(d, 0.02)) * 5.0 - t * TAU * 10.0 + seed * 6.0);
		float core = bb_smooth(0.4, 0.12, d);
		float there = clamp(core + arms * bb_smooth(0.95, 0.35, d) * 0.85, 0.0, 1.0) + pow(max(1.0 - d, 0.0), 2.0) * 0.4;
		return vec3(1.0 - clamp(core + arms * 0.35 * (1.0 - d), 0.0, 1.0), there, 1.0);
	}
#endif
#ifdef BB_P16 // dark: the hot part is the rim
	if (picture == 16) {
		float n = texture(bb_noise, vec2(bb_angle(p) / TAU + t, d * 0.2 + seed)).r;
		float rim = bb_smooth(0.16, 0.0, abs(d - 0.56 - (n - 0.5) * 0.18));
		return vec3(1.0 - rim, max(bb_smooth(0.62, 0.5, d), rim) + pow(max(1.0 - d, 0.0), 1.6) * 0.55, 1.0);
	}
#endif
#ifdef BB_P17 // star
	if (picture == 17) {
		float rays = 0.045 / max(abs(p.x * p.y) * 6.0 + d * d * 0.12, 0.02);
		float core = bb_smooth(0.36, 0.08, d);
		float there = clamp(core + rays * bb_smooth(1.0, 0.25, d) * (0.85 + 0.15 * sin(t * TAU * 12.0)), 0.0, 1.0);
		return vec3(1.0 - clamp(core + rays * 0.25, 0.0, 1.0), there, 1.0);
	}
#endif
#ifdef BB_P18 // bolt
	if (picture == 18) {
		float e = length(vec2(max(abs(p.x) - 0.5, 0.0) * 1.9, p.y * 2.2));
		return vec3(1.0 - bb_smooth(0.55, 0.25, e), max(bb_smooth(0.62, 0.5, e), pow(max(1.0 - e, 0.0), 2.0) * 0.7), 1.0);
	}
#endif
#ifdef BB_P19 // orb: a crisp ball with a bright middle and a clean rim
	if (picture == 19) {
		float soft = max(fwidth(d), 0.01);
		return vec3(smoothstep(0.42, 0.62, d) * 0.5 + smoothstep(0.7 - soft, 0.7 + soft, d) * 0.5, bb_smooth(0.92, 0.92 - soft * 2.0, d), 1.0);
	}
#endif
#ifdef BB_P42 // boulder: it rolls, so its face wanders
	if (picture == 42) {
		float a = bb_angle(p);
		float r = 0.8 + 0.07 * sin(a * 3.0 + seed * 40.0) + 0.05 * sin(a * 5.0 + seed * 17.0) + 0.03 * sin(a * 9.0);
		float z = sqrt(max(1.0 - d * d / (r * r), 0.0));
		vec2 q = p * (0.24 + 0.1 * (1.0 - z)) + vec2(seed * 3.0 - t, seed * 5.0);
		float rough = texture(bb_noise, q).r;
		float fine = texture(bb_noise, q * 2.7).g;
		float plates = floor(rough * 5.0) / 5.0;
		float crack = bb_smooth(0.045, 0.0, abs(fract(rough * 5.0) - 0.5)) * 0.45;
		float lit = 0.22 + 0.62 * z - 0.24 * p.x - 0.34 * p.y;
		return vec3(1.0 - clamp(lit * (0.62 + 0.5 * plates) + (fine - 0.5) * 0.3 - crack, 0.0, 1.0), bb_smooth(r, r - 0.05, d), 1.0);
	}
#endif
#ifdef BB_P43 // sand: loose grains around a thick middle
	if (picture == 43) {
		vec2 q = bb_turned(p, t * TAU + (1.0 - d) * 1.6) * 9.0 + 32.0;
		vec4 one = bb_roll(uvec4(uvec2(q), uint(seed * 97.0), 21u));
		float grain = bb_smooth(0.52, 0.3, length(fract(q) - 0.5 - (one.xy - 0.5) * 0.36));
		float cloud = texture(bb_noise, p * 0.35 + vec2(t, seed * 4.0)).r;
		float thick = bb_smooth(0.78, 0.3, d + (cloud - 0.5) * 0.5);
		float there = max(thick * 0.92, grain * step(d + one.z * 0.45, 1.02) * bb_smooth(1.0, 0.9, d));
		return vec3(clamp(0.2 + one.w * 0.55 * grain + (1.0 - grain) * 0.45 + d * 0.2, 0.0, 1.0), there, 1.0);
	}
#endif
#ifdef BB_P44 // sound waves: arcs that run ahead
	if (picture == 44) {
		vec2 q = p - vec2(-0.95, 0.0);
		float r = length(q);
		float wide = abs(bb_angle(q));
		float wave = abs(fract(r * 2.0 - t * 2.0 + seed) - 0.5);
		float there = bb_smooth(0.3, 0.16, wave) * bb_smooth(0.52, 0.42, wide) * bb_smooth(1.92, 1.6, r) * smoothstep(0.12, 0.4, r);
		return vec3(clamp(r * 0.5, 0.0, 1.0), there + 0.35 * bb_smooth(0.45, 0.1, wave) * bb_smooth(0.54, 0.2, wide) * bb_smooth(1.9, 0.6, r) * smoothstep(0.1, 0.4, r), 1.0);
	}
#endif
#ifdef BB_P45 // metal: a polished ball under a sky
	if (picture == 45) {
		float soft = max(fwidth(d), 0.01);
		vec2 q = p / 0.9;
		float z = sqrt(max(1.0 - dot(q, q), 0.0));
		float up = -q.y + 0.18 * q.x + 0.1 * sin(q.x * 4.0 + t * TAU) * z;
		float sky = mix(0.62, 0.12, smoothstep(0.0, 0.9, up));
		float ground = mix(0.98, 0.42, bb_smooth(0.0, -0.95, up));
		float heat = mix(ground, sky, smoothstep(-0.03, 0.05, up));
		heat *= 1.0 - bb_smooth(0.24, 0.06, length(q - vec2(-0.32, -0.42)));
		heat = mix(heat, 0.35, bb_smooth(0.35, 0.0, z) * 0.6);
		return vec3(clamp(heat, 0.0, 1.0), bb_smooth(0.92, 0.92 - soft * 2.0, d), 1.0);
	}
#endif
	return vec3(0.0, bb_smooth(1.0, 0.9, d), 1.0);
}
)glsl";

const char *const FRAGMENT = R"glsl(
// `color`: how light and how dark it is, in the hue of `by`. What is white stays
// white (a white-hot core). `tints`: multiplied, for what has no hue to replace.
vec3 bb_dyed(vec3 color, vec3 by, bool tints) {
	float light = max(color.r, max(color.g, color.b));
	float dark = min(color.r, min(color.g, color.b));
	return tints ? color * by : light - (light - dark) * (1.0 - by);
}

void fragment() {
	int picture = int(bb_info.x);
	vec3 drawn = vec3(bb_shade.x, 1.0, 1.0);
	vec4 paint = vec4(1.0);
	float heat = bb_shade.x;
#ifdef BB_HAS_TAIL
	if (bb_info.x < 0.0) {
		float n = 0.5;
	#ifdef BB_NOISE
		n = texture(bb_noise, vec2(bb_at.x * 0.35 - bb_info.z + bb_info.y, bb_at.y * 0.12 + bb_info.y * 7.0)).r;
	#endif
		float edge = 1.0 - abs(bb_at.y);
		drawn.y = smoothstep(0.0, 0.7, edge - (n - 0.35) * bb_rows.y * (0.4 + bb_at.x * 1.6)) * (1.0 - bb_at.x * bb_at.x) * smoothstep(-0.03, 0.08, bb_at.x);
		heat = clamp(bb_at.x + (1.0 - clamp(edge, 0.0, 1.0)) * 0.35, 0.0, 1.0);
	} else
#endif
#ifdef BB_P0
	if (picture == 0) {
		paint = texture(TEXTURE, bb_at);
		heat = mix(heat, 0.0, bb_shade.y);
	} else
#endif
#if BB_OWN > 0
	if (picture == 1) {
		int which = int(bb_rows.y);
		if (which == 0) { paint = texture(bb_own_0, bb_at); }
	#if BB_OWN > 1
		else if (which == 1) { paint = texture(bb_own_1, bb_at); }
	#endif
	#if BB_OWN > 2
		else if (which == 2) { paint = texture(bb_own_2, bb_at); }
	#endif
	#if BB_OWN > 3
		else if (which == 3) { paint = texture(bb_own_3, bb_at); }
	#endif
	#if BB_OWN > 4
		else if (which == 4) { paint = texture(bb_own_4, bb_at); }
	#endif
	#if BB_OWN > 5
		else if (which == 5) { paint = texture(bb_own_5, bb_at); }
	#endif
		heat = mix(heat, 0.0, bb_shade.y);
	} else
#endif
#if BB_OWN_PICTURES > 0
	if (picture >= 200) {
		drawn.y = 1.0;
		paint = bb_own_picture(picture - 200, bb_at, bb_info.z, bb_info.y, heat);
		heat = clamp(heat, 0.0, 1.0);
	} else
#endif
	{
		drawn = bb_draw_picture(picture, bb_at, bb_info.z, bb_info.y);
		heat = mix(heat, drawn.x, bb_shade.y);
	}
	vec4 c = texture(bb_colors, vec2(heat, bb_rows.x));
#ifdef BB_SWEEP
	vec3 band = texture(bb_colors, vec2(clamp(bb_swept.x, 0.0, 1.0), 1.0 - 0.5 / bb_color_rows)).rgb;
	c.rgb = mix(c.rgb, bb_dyed(c.rgb, band, bb_dye.a < 0.0), bb_swept.y);
#endif
#ifdef BB_HUE
	vec3 k = vec3(0.57735);
	c.rgb = max(c.rgb * bb_hue.x + cross(k, c.rgb) * bb_hue.y + k * dot(k, c.rgb) * (1.0 - bb_hue.x), vec3(0.0));
#endif
	c.rgb = mix(c.rgb, bb_dyed(c.rgb, bb_dye.rgb, bb_dye.a < 0.0), abs(bb_dye.a)); // the bullet's own color
	vec3 rgb = c.rgb * paint.rgb * bb_tint.rgb * drawn.z;
	float a = clamp(drawn.y * c.a * paint.a * bb_tint.a, 0.0, 1.0);
#if BB_OWN_COLOR
	vec4 own = look_color(vec4(rgb, a), bb_spot, bb_moment.x, bb_moment.y);
	rgb = max(own.rgb, vec3(0.0));
	a = clamp(own.a, 0.0, 1.0);
#endif
	COLOR = vec4(rgb * a, a * (1.0 - bb_info.w));
}
)glsl";

} // namespace

int look_picture_number2d(int picture) {
	const LookPictureInfo2D &info = look_picture_info2d(picture);
	return info.source == LookPictureInfo2D::ATLAS ? 100 + info.tile : picture;
}

LookFeatures2D LookFeatures2D::in_code() const {
	constexpr int LAYER_STEP = 8;
	LookFeatures2D f = *this;
	f.layers = (layers + LAYER_STEP - 1) / LAYER_STEP * LAYER_STEP;
	f.pictures = 0;
	for (int p = 0; p <= LookLayer2D::LAST_PICTURE; ++p) {
		if (pictures & 1ull << p) {
			f.pictures |= 1ull << (look_picture_info2d(p).source == LookPictureInfo2D::ATLAS ? (int)LookLayer2D::PICTURE_SOFT : p);
		}
	}
	return f;
}

String look_shader_code2d(const LookFeatures2D &features, const LookOwnCode2D &own) {
	constexpr uint64_t noisy = 1ull << LookLayer2D::PICTURE_FIRE | 1ull << LookLayer2D::PICTURE_DROP |
			1ull << LookLayer2D::PICTURE_ELECTRIC | 1ull << LookLayer2D::PICTURE_DARK |
			1ull << LookLayer2D::PICTURE_BOULDER | 1ull << LookLayer2D::PICTURE_SAND;
	const bool tail = (features.kinds & 1 << LookLayerPlan2D::TAIL) != 0;
	const bool paths = features.leaves_behind && features.mode != LookFeatures2D::BURST;

	String code = "shader_type canvas_item;\nrender_mode unshaded, blend_premul_alpha, skip_vertex_transform;\n";
	const auto define = [&code](const char *name, int value) {
		code += vformat("#define %s %d\n", name, value);
	};
	define("BB_LAYERS", features.layers);
	define("BB_OWN", features.own_textures);
	define("BB_OWN_PICTURES", (int)own.pictures.size());
	define("BB_OWN_COLOR", own.colors ? 1 : 0);
	define("BB_OWN_MOVE", own.moves ? 1 : 0);
	if (features.mode != LookFeatures2D::FLIGHT) {
		define("BB_GHOST", 1);
	}
	if (features.mode == LookFeatures2D::BURST) {
		define("BB_BURST", 1);
	}
	if ((features.pictures & noisy) || tail || !own.is_empty()) {
		define("BB_NOISE", 1);
	}
	if (paths) {
		define("BB_PATHS", 1);
	}
	if (features.hue) {
		define("BB_HUE", 1);
	}
	if (features.gradient_mode > 0) {
		define("BB_SWEEP", features.gradient_mode);
	}
	const char *const kinds[] = { "BB_HAS_BODY", "BB_HAS_TAIL", "BB_HAS_PARTICLES", "BB_HAS_SATELLITES" };
	for (int k = 0; k < 4; ++k) {
		if (features.kinds & 1 << k) {
			define(kinds[k], 1);
		}
	}
	bool atlas = false;
	for (int p = 0; p <= LookLayer2D::LAST_PICTURE; ++p) {
		if (features.pictures & 1ull << p) {
			define(vformat("BB_P%d", p).utf8().get_data(), 1);
			atlas = atlas || look_picture_info2d(p).source == LookPictureInfo2D::ATLAS;
		}
	}
	if (atlas) {
		define("BB_ATLAS", 1);
	}
	String rest;
	for (const char *part : { VERTEX_START, VERTEX_TAIL, VERTEX_PARTICLES, VERTEX_REST, PICTURES, FRAGMENT }) {
		rest += part;
	}
	String head = HEAD;
	String users;
	if (!own.is_empty()) {
		users = look_own_code_text2d(own, head, rest);
	}
	return code + head + users + rest;
}

} // namespace BlastBullets2D
