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
//   INSTANCE_CUSTOM      its wake (its velocity eased over LOOK_WAKE_SEC2D),
//                        its clock, its seed and how steadily it turns
#include "look/look_shader2d.hpp"

#include "look/look_layer2d.hpp"

#include <godot_cpp/variant/utility_functions.hpp>

using namespace godot;

namespace BlastBullets2D {

namespace {

const char *const HEAD = R"glsl(
uniform vec4 layer[LAYERS * 6];
uniform ivec4 what[LAYERS]; // kind, picture, quads, own texture
uniform sampler2D colors : source_color, filter_linear, repeat_disable;
uniform float color_rows = 1.0;
uniform vec4 look = vec4(1.0, 0.0, 0.0, 0.0);     // size, random hue, hue per second, brightness
uniform vec4 sweep = vec4(1.0, 0.0, 0.0, 0.0);    // the look's gradient: length, turns per second
#ifdef ATLAS
uniform sampler2D shapes : filter_linear_mipmap, repeat_disable;
#endif
#ifdef NOISE
uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
#endif
#if OWN > 0
uniform sampler2D own_0 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if OWN > 1
uniform sampler2D own_1 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if OWN > 2
uniform sampler2D own_2 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if OWN > 3
uniform sampler2D own_3 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if OWN > 4
uniform sampler2D own_4 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#if OWN > 5
uniform sampler2D own_5 : source_color, filter_linear_mipmap, repeat_disable;
#endif
#ifdef GHOST
uniform float now_sec = 0.0;
uniform vec4 flash = vec4(0.15, 0.6, 1.4, 0.0);   // seconds, from, to
#else
uniform float back = 0.0;       // the part of the last tick still to be shown
#endif
uniform float art = 0.0;        // how far the bullet's own texture is turned from its flight

const float CLOCK = 32.0;
const float WAKE = 0.08;

varying vec2 at;                // the picture's square, -1..1 (textures: 0..1)
varying vec4 tint;
varying vec2 shade;             // where on the gradient, how much the picture moves that
varying flat vec4 info;         // picture, seed 0..1, picture clock, glow
varying flat vec2 rows;         // the gradient's row, own texture
#ifdef HUE
varying flat vec2 hue;
#endif
#ifdef SWEEP
varying float swept;
#endif

vec4 roll(uvec4 v) {
	v = v * 1664525u + 1013904223u;
	v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
	v ^= v >> uvec4(16u);
	v.x += v.y * v.w; v.y += v.z * v.x; v.z += v.x * v.y; v.w += v.y * v.z;
	return vec4(v & uvec4(65535u)) / 65535.0;
}

vec2 turned(vec2 v, float angle) {
	float c = cos(angle);
	float s = sin(angle);
	return vec2(v.x * c - v.y * s, v.x * s + v.y * c);
}

// Where the bullet was `a` seconds ago, seen from where it is, and how fast it
// flew then. `steady` 1: the bullet turns evenly, its past is an arc (how far the
// wake lags says how tight). 0: a straight flight or a sudden turn (a bounce),
// its past leads into the wake.
vec2 past(vec2 now, vec2 wake, float steady, float a, out vec2 flight) {
	float ahead = dot(now, wake);
	float turn = ahead > 0.0 ? (now.y * wake.x - now.x * wake.y) / ahead / WAKE * steady : 0.0;
	if (abs(turn) > 0.2) {
		float s = sin(turn * a);
		float c = cos(turn * a);
		vec2 aside = vec2(now.y, -now.x);
		flight = now * c + aside * s;
		return -(now * s + aside * (1.0 - c)) / turn;
	}
	float mixed = clamp(a / (3.0 * WAKE), 0.0, 1.0);
	flight = mix(now, wake, mixed);
	return -(a < 3.0 * WAKE ? mix(now, wake, mixed * 0.5) * a : (now + wake) * 1.5 * WAKE + wake * (a - 3.0 * WAKE));
}
)glsl";

const char *const VERTEX_START = R"glsl(
void vertex() {
	int l = int(UV.x * 0.5);
	int quad = int(UV.y * 0.5);
	vec2 corner = UV - vec2(float(l), float(quad)) * 2.0;
	vec2 place = VERTEX;
	ivec4 kind = what[l];
	vec4 light = layer[l * 6];
	vec4 size = layer[l * 6 + 1];
	vec4 own = layer[l * 6 + 2];
	vec4 more = layer[l * 6 + 3];
	vec4 turn = layer[l * 6 + 4];
	vec4 life = layer[l * 6 + 5];

	vec2 axis_x = MODEL_MATRIX[0].xy;
	vec2 axis_y = MODEL_MATRIX[1].xy;
	vec2 head = MODEL_MATRIX[3].xy;
	float unit = sqrt(length(axis_x) * length(axis_y));
	vec2 front = turned(axis_x / max(length(axis_x), 0.0001), -art);
	vec2 aside_of_front = turned(axis_y / max(length(axis_y), 0.0001), -art);
	at = vec2(0.0);
	tint = vec4(0.0);
	shade = vec2(0.0);
	info = vec4(0.0);
	rows = vec2((float(l) + 0.5) / color_rows, float(kind.w));
#ifdef HUE
	hue = vec2(1.0, 0.0);
#endif
#ifdef SWEEP
	swept = 0.0;
#endif
	VERTEX = head;
	int bits = int(abs(INSTANCE_CUSTOM.w) + 0.5) - 1;
	bool is_old = INSTANCE_CUSTOM.w < 0.0;
	uint seed = uint((bits >> 5) & 15) + (INSTANCE_CUSTOM.z < 0.0 ? 16u : 0u);
	float clock = float(bits & 31) + abs(INSTANCE_CUSTOM.z) - 1.0;
	vec2 wake = INSTANCE_CUSTOM.xy;
#ifdef GHOST
	float since = max(now_sec - MODEL_MATRIX[2].x, 0.0);
	vec2 now = wake;
	const float steady = 0.0;
	seed += uint(MODEL_MATRIX[2].y) * 32u;
	#ifndef BURST
	clock += since;
	if (clock >= CLOCK) {
		clock -= CLOCK;
		is_old = true;
	}
	#endif
#else
	const float since = 0.0;
	float steady = float(bits >> 9) / 3.0;
	seed += uint(INSTANCE_ID) * 32u;
	vec2 step_px = MODEL_MATRIX[2].xy;
	vec2 now = wake;
	float moved = length(step_px);
	float wake_speed = length(wake);
	if (moved > 0.0001 && wake_speed > 0.0001) {
		// On a steady the eased velocity is shorter by just this lag.
		float lag = dot(step_px, wake) / (moved * wake_speed);
		now = step_px / moved * wake_speed / max(lag, 0.5);
		// The tick as the bullet lived it (its own slow motion included).
		clock = max(clock - min(moved / length(now), 0.1) * back, 0.0);
	}
	head -= step_px * back;
#endif
	unit *= look.x;
	vec4 dice = roll(uvec4(seed, uint(l), 3u, 1u));
	float alpha = 1.0;
	vec2 center = head;
	bool shown = unit > 0.0;
)glsl";

const char *const VERTEX_TAIL = R"glsl(
#ifdef HAS_TAIL
	if (kind.x == 1) {
		float along = (float(quad) + corner.x) / float(kind.z);
		float long_sec = min(size.x * unit / max(length(wake), 1.0), is_old ? 1.0 : min(clock, 1.0));
		float rest_sec = long_sec - since;
		shown = shown && rest_sec > 0.0;
		vec2 flight;
		vec2 spot = past(now, wake, steady, along * max(rest_sec, 0.0), flight);
		vec2 dir = flight / max(length(flight), 0.0001);
		vec2 aside = vec2(-dir.y, dir.x);
		float gone = clamp((along * max(rest_sec, 0.0) + since) / max(long_sec, 0.0001), 0.0, 1.0);
		float sway = own.y * sin(gone * own.z - clock * own.w + more.x) * smoothstep(0.0, 0.25, gone);
		if (own.x > 0.0 && along > 0.0) {
			float point = float(quad) + corner.x;
			sway += own.x * (roll(uvec4(seed, uint(point), uint(clock * 20.0), uint(l))).x * 2.0 - 1.0) * smoothstep(0.0, 0.3, along);
		}
		float half_width = mix(size.y, size.z, gone) * 0.5 * unit;
		VERTEX = head + spot + aside * (sway * unit + (corner.y * 2.0 - 1.0) * half_width);
		at = vec2(gone, corner.y * 2.0 - 1.0);
		shade = vec2(gone, 0.0);
		tint = vec4(1.0);
		info = vec4(-1.0, dice.x, clock * light.w, size.w);
	}
#endif
)glsl";

const char *const VERTEX_PARTICLES = R"glsl(
#ifdef HAS_PARTICLES
	if (kind.x == 2) {
		float life_sec = CLOCK / life.x;
		uint n = uint(quad);
	#ifdef BURST
		float age01 = since / (life_sec * (0.7 + 0.3 * roll(uvec4(seed, n, 77u, uint(l))).y));
		float age = since;
		uint round_id = 0u;
		shown = shown && age01 < 1.0;
	#else
		float t = clock / life_sec + (float(quad) + roll(uvec4(seed, n, 77u, uint(l))).x) / float(kind.z);
		float age01 = fract(t);
		float age = age01 * life_sec;
		uint round_id = uint(mod(floor(t), life.x));
		// Born before the bullet was, or after it was gone.
		shown = shown && (is_old || age <= clock || more.w >= 1.0) && age >= since;
	#endif
		vec4 r = roll(uvec4(seed, n, round_id, 1u + uint(l) * 8u));
		vec4 q = roll(uvec4(seed, n, round_id, 2u + uint(l) * 8u));
		vec2 nose = length(now) > 0.0001 ? now / length(now) : front;
	#ifdef BURST
		nose = front;
	#endif
		vec2 out_dir = turned(nose, own.z + own.w * (r.z - 0.5));
		vec2 motion = out_dir * own.y * (0.4 + 0.6 * r.w) * unit;
		float flown = more.z > 0.0 ? (1.0 - exp(-more.z * age)) / more.z : age;
		vec2 offset = turned(turned(vec2(1.0, 0.0), r.x * TAU) * sqrt(r.y) * own.x * unit, turn.x * age);
	#ifdef BURST
		vec2 way = wake * more.w * flown;
	#else
		vec2 flight;
		vec2 way = past(now, wake, steady, max(age - since, 0.0), flight) * (1.0 - more.w) + wake * more.w * since;
	#endif
		center = head + way + offset + motion * flown + more.xy * unit * age * age * 0.5;
		float px = mix(size.x, size.y, age01) * (1.0 + size.z * (q.x * 2.0 - 1.0)) * unit;
		px *= smoothstep(0.0, max(turn.w, 0.0001), age01);
		float angle = q.y * TAU;
		if (turn.z > 1.5) {
			angle = atan(out_dir.y, out_dir.x);
		} else if (turn.z > 0.5) {
			angle = atan(nose.y, nose.x);
		}
		angle += turn.y * age * (q.z < 0.5 ? -1.0 : 1.0);
		VERTEX = center + turned(place * vec2(px * size.w, px), angle);
		at = corner * 2.0 - 1.0;
		shade = vec2(age01, 0.0);
		tint = vec4(1.0);
		info = vec4(float(kind.y), r.x, clock * light.w, 0.0);
		if (kind.y <= 1) {
			float frames = life.y * life.z;
			float frame = min(floor(age01 * frames), frames - 1.0);
			at = (corner + vec2(mod(frame, life.y), floor(frame / life.y))) / life.yz;
		}
	#ifdef HUE
		float own_hue = (q.w - 0.5) * light.z;
		hue = vec2(cos(own_hue), sin(own_hue));
	#endif
	}
#endif
)glsl";

const char *const VERTEX_REST = R"glsl(
#ifdef HAS_SATELLITES
	if (kind.x == 3) {
		vec4 r = roll(uvec4(seed, uint(quad), 11u, uint(l)));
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
	#ifdef GHOST
		float gone = clamp(since / 0.4, 0.0, 1.0);
		alpha = 1.0 - gone * gone;
		shown = shown && gone < 1.0;
		spot += (along * abs(own.z) * radius * 0.6 + spot * 3.5) * since;
	#endif
		vec2 face = turn.z > 2.5 ? along : (turn.z > 1.5 ? spot : (turn.z > 0.5 ? ring_x : turned(vec2(1.0, 0.0), r.w * TAU)));
		vec2 dir = turned(face / max(length(face), 0.0001), size.w * clock);
		vec2 p = place * vec2(px * size.z, px);
		center = head + spot;
		VERTEX = center + dir * p.x + vec2(-dir.y, dir.x) * p.y;
		at = kind.y <= 1 ? corner : corner * 2.0 - 1.0;
		shade = vec2(0.0, 1.0);
		tint = vec4(vec3(min(depth, 1.0)), 1.0);
		info = vec4(float(kind.y), r.y, clock * light.w, 0.0);
	}
#endif
#ifdef HAS_BODY
	if (kind.x == 0) {
		float grown = size.x * (1.0 + own.z * sin(clock * own.w + dice.z * TAU));
	#ifdef BURST
		float done = clamp(since / flash.x, 0.0, 1.0);
		grown = size.x * mix(flash.y, flash.z, 1.0 - (1.0 - done) * (1.0 - done));
		alpha = 1.0 - done;
		shown = shown && done < 1.0;
	#elif defined(GHOST)
		float done = clamp(since / 0.1, 0.0, 1.0);
		alpha = 1.0 - done;
		shown = shown && done < 1.0;
	#endif
		// The bullet's own texture keeps the shape of the bullet, everything
		// else is a square of its size.
		vec2 ax = kind.y == 0 ? axis_x * look.x : front * unit;
		vec2 ay = kind.y == 0 ? axis_y * look.x : aside_of_front * unit;
		vec2 p = turned(place * vec2(size.y, 1.0) * grown, size.z + size.w * clock) + own.xy;
		center = head;
		VERTEX = head + ax * p.x + ay * p.y;
		at = kind.y <= 1 ? corner : corner * 2.0 - 1.0;
		shade = vec2(0.0, 1.0);
		tint = vec4(1.0);
		info = vec4(float(kind.y), dice.x, clock * light.w, 0.0);
	}
#endif
	if (!shown) {
		VERTEX = head;
	}
	tint *= vec4(vec3(light.x * look.w), alpha) * COLOR;
	if (kind.x == 1) {
		rows.y = info.w; // a tail's fraying
	}
	info.w = light.y;
#ifdef HUE
	float turned_hue = (dice.w - 0.5) * look.y + clock * look.z;
	hue = vec2(hue.x * cos(turned_hue) - hue.y * sin(turned_hue), hue.x * sin(turned_hue) + hue.y * cos(turned_hue));
#endif
#ifdef SWEEP
	vec2 nose_dir = length(now) > 0.0001 ? now / length(now) : front;
	vec2 from_head = (VERTEX - head) / max(unit * sweep.x, 0.0001);
	#if SWEEP == 1
	swept = 0.5 - dot(from_head, nose_dir);
	#elif SWEEP == 2
	swept = 0.5 + nose_dir.x * from_head.y - nose_dir.y * from_head.x;
	#else
	swept = 0.5 - 0.5 * cos((clock * sweep.y + dice.w * sweep.z) * TAU);
	#endif
#endif
}
)glsl";

// Every picture answers how far from its hot middle a point is (0..1, the
// place on the gradient), how much of it is there, and how bright it is.
const char *const PICTURES = R"glsl(
vec3 draw_picture(int picture, vec2 p, float t, float seed) {
	float d = length(p);
#ifdef ATLAS
	if (picture < 10 || picture > 19) {
		int tile = picture < 10 ? picture - 2 : picture - 12;
		vec2 cell = vec2(float(tile % 4), float(tile / 4));
		vec2 s = texture(shapes, (cell + clamp(p * 0.5 + 0.5, 0.0, 1.0)) * 0.25).rg;
		return vec3(1.0 - s.g * 0.9, s.g, s.r);
	}
#endif
#ifdef P10 // glow
	if (picture == 10) {
		return vec3(1.0 - smoothstep(0.55, 0.12, d), max(smoothstep(0.42, 0.3, d), pow(max(1.0 - d, 0.0), 2.4)), 1.0);
	}
#endif
#ifdef P11 // fire
	if (picture == 11) {
		vec2 f = vec2(p.x > 0.0 ? p.x * 1.15 : p.x * 0.8, p.y);
		vec2 q = vec2(f.x * 0.28 + t + seed, f.y * 0.34 + seed * 3.0);
		float n = texture(noise, q).r * 0.65 + texture(noise, q * 2.0 + vec2(t, 0.0)).g * 0.35;
		float heat = 1.08 - length(f) * 1.18 + (n - 0.5) * (0.75 + 0.7 * smoothstep(0.3, -0.9, p.x));
		return vec3(1.0 - smoothstep(0.12, 0.85, heat), smoothstep(0.02, 0.3, heat) * smoothstep(1.0, 0.86, d), 1.0);
	}
#endif
#ifdef P12 // crystal
	if (picture == 12) {
		vec2 q = abs(p);
		float edge = 0.92 - (q.x * 0.95 + q.y * 2.1);
		float face = (p.y < 0.0 ? 1.0 : 0.55) * (p.x > 0.12 ? 1.0 : 0.78);
		float line = smoothstep(0.05, 0.0, q.y) * 0.5 + smoothstep(0.05, 0.0, abs(p.x - 0.12)) * 0.4;
		float glint = pow(max(0.0, 1.0 - abs(fract(t * 2.0 + seed) * 6.0 - 3.0 - p.x + p.y)), 3.0);
		return vec3(1.0 - clamp(face * 0.7 + line + glint, 0.0, 1.0), smoothstep(0.0, 0.07, edge) * 0.92 + pow(max(1.0 - d, 0.0), 2.0) * 0.25, 1.0);
	}
#endif
#ifdef P13 // drop
	if (picture == 13) {
		float a = atan(p.y, p.x);
		float r = 0.72 + 0.07 * sin(a * 3.0 + t * TAU * 5.0 + seed * 9.0) + 0.05 * sin(a * 2.0 - t * TAU * 7.0);
		float n = texture(noise, p * 0.22 + vec2(seed, t)).r;
		float spot = smoothstep(0.24, 0.08, length(p - vec2(-0.26, -0.3)));
		float hot = clamp(smoothstep(r, r * 0.35, d) * 0.55 + (n - 0.5) * 0.5 + spot, 0.0, 1.0);
		return vec3(1.0 - hot, smoothstep(r + 0.05, r - 0.05, d) + pow(max(1.0 - d, 0.0), 2.0) * 0.4, 1.0);
	}
#endif
#ifdef P14 // electric
	if (picture == 14) {
		float a = atan(p.y, p.x);
		float k = floor(t * 36.0);
		float n1 = texture(noise, vec2(a / TAU + k * 0.37 + seed, k * 0.131)).r - 0.5;
		float n2 = texture(noise, vec2(a / TAU * 2.0 + k * 0.71, seed + k * 0.217)).g - 0.5;
		float n3 = texture(noise, vec2(d * 0.35 + k * 0.53, seed + k * 0.19)).r - 0.5;
		float ring = 0.018 / max(abs(d - 0.6 - n1 * 0.55), 0.006) + 0.012 / max(abs(d - 0.42 - n2 * 0.6), 0.006);
		float spokes = 0.05 / max(abs(sin(a * 2.0 + n3 * 9.0 + k * 1.7)) * d * 2.2, 0.03);
		float core = smoothstep(0.34, 0.1, d);
		float there = clamp(ring * 0.55 + spokes * 0.3 * smoothstep(0.9, 0.2, d) + core, 0.0, 1.0) * smoothstep(1.0, 0.78, d);
		return vec3(1.0 - clamp(core + ring * 0.18, 0.0, 1.0), there + pow(max(1.0 - d, 0.0), 2.0) * 0.45, 1.0);
	}
#endif
#ifdef P15 // swirl
	if (picture == 15) {
		float a = atan(p.y, p.x);
		float arms = 0.5 + 0.5 * sin(a * 3.0 + log(max(d, 0.02)) * 5.0 - t * TAU * 10.0 + seed * 6.0);
		float core = smoothstep(0.4, 0.12, d);
		float there = clamp(core + arms * smoothstep(0.95, 0.35, d) * 0.85, 0.0, 1.0) + pow(max(1.0 - d, 0.0), 2.0) * 0.4;
		return vec3(1.0 - clamp(core + arms * 0.35 * (1.0 - d), 0.0, 1.0), there, 1.0);
	}
#endif
#ifdef P16 // dark: the hot part is the rim
	if (picture == 16) {
		float n = texture(noise, vec2(atan(p.y, p.x) / TAU + t, d * 0.2 + seed)).r;
		float rim = smoothstep(0.16, 0.0, abs(d - 0.56 - (n - 0.5) * 0.18));
		return vec3(1.0 - rim, max(smoothstep(0.62, 0.5, d), rim) + pow(max(1.0 - d, 0.0), 1.6) * 0.55, 1.0);
	}
#endif
#ifdef P17 // star
	if (picture == 17) {
		float rays = 0.045 / max(abs(p.x * p.y) * 6.0 + d * d * 0.12, 0.02);
		float core = smoothstep(0.36, 0.08, d);
		float there = clamp(core + rays * smoothstep(1.0, 0.25, d) * (0.85 + 0.15 * sin(t * TAU * 12.0)), 0.0, 1.0);
		return vec3(1.0 - clamp(core + rays * 0.25, 0.0, 1.0), there, 1.0);
	}
#endif
#ifdef P18 // bolt
	if (picture == 18) {
		float e = length(vec2(max(abs(p.x) - 0.5, 0.0) * 1.9, p.y * 2.2));
		return vec3(1.0 - smoothstep(0.55, 0.25, e), max(smoothstep(0.62, 0.5, e), pow(max(1.0 - e, 0.0), 2.0) * 0.7), 1.0);
	}
#endif
#ifdef P19 // orb: a crisp ball with a bright middle and a clean rim
	if (picture == 19) {
		float soft = max(fwidth(d), 0.01);
		return vec3(smoothstep(0.42, 0.62, d) * 0.5 + smoothstep(0.7 - soft, 0.7 + soft, d) * 0.5, smoothstep(0.92, 0.92 - soft * 2.0, d), 1.0);
	}
#endif
	return vec3(0.0, smoothstep(1.0, 0.9, d), 1.0);
}
)glsl";

const char *const FRAGMENT = R"glsl(
void fragment() {
	int picture = int(info.x);
	vec3 drawn = vec3(shade.x, 1.0, 1.0);
	vec4 paint = vec4(1.0);
	float heat = shade.x;
#ifdef HAS_TAIL
	if (info.x < 0.0) {
		float n = 0.5;
	#ifdef NOISE
		n = texture(noise, vec2(at.x * 0.35 - info.z + info.y, at.y * 0.12 + info.y * 7.0)).r;
	#endif
		float edge = 1.0 - abs(at.y);
		drawn.y = smoothstep(0.0, 0.7, edge - (n - 0.35) * rows.y * (0.4 + at.x * 1.6)) * (1.0 - at.x * at.x);
		heat = clamp(at.x + (1.0 - clamp(edge, 0.0, 1.0)) * 0.35, 0.0, 1.0);
	} else
#endif
#ifdef P0
	if (picture == 0) {
		paint = texture(TEXTURE, at);
		heat = mix(heat, 0.0, shade.y);
	} else
#endif
#if OWN > 0
	if (picture == 1) {
		int which = int(rows.y);
		if (which == 0) { paint = texture(own_0, at); }
	#if OWN > 1
		else if (which == 1) { paint = texture(own_1, at); }
	#endif
	#if OWN > 2
		else if (which == 2) { paint = texture(own_2, at); }
	#endif
	#if OWN > 3
		else if (which == 3) { paint = texture(own_3, at); }
	#endif
	#if OWN > 4
		else if (which == 4) { paint = texture(own_4, at); }
	#endif
	#if OWN > 5
		else if (which == 5) { paint = texture(own_5, at); }
	#endif
		heat = mix(heat, 0.0, shade.y);
	} else
#endif
	{
		drawn = draw_picture(picture, at, info.z, info.y);
		heat = mix(heat, drawn.x, shade.y);
	}
	vec4 c = texture(colors, vec2(heat, rows.x));
#ifdef SWEEP
	vec3 band = texture(colors, vec2(clamp(swept, 0.0, 1.0), 1.0 - 0.5 / color_rows)).rgb;
	c.rgb = band * max(c.r, max(c.g, c.b));
#endif
#ifdef HUE
	vec3 k = vec3(0.57735);
	c.rgb = max(c.rgb * hue.x + cross(k, c.rgb) * hue.y + k * dot(k, c.rgb) * (1.0 - hue.x), vec3(0.0));
#endif
	vec3 rgb = c.rgb * paint.rgb * tint.rgb * drawn.z;
	float a = clamp(drawn.y * c.a * paint.a * tint.a, 0.0, 1.0);
	COLOR = vec4(rgb * a, a * (1.0 - info.w));
}
)glsl";

} // namespace

String look_shader_code2d(const LookFeatures2D &features) {
	// Pictures: 2..9 and 20..21 come from the atlas, the noise feeds the tail
	// and the pictures that move with it.
	constexpr uint32_t atlas = 0x3FCu | 0x300000u;
	constexpr uint32_t noisy = 1u << LookLayer2D::PICTURE_FIRE | 1u << LookLayer2D::PICTURE_DROP |
			1u << LookLayer2D::PICTURE_ELECTRIC | 1u << LookLayer2D::PICTURE_DARK;
	const bool tail = (features.kinds & 1 << LookLayerPlan2D::TAIL) != 0;

	String code = "shader_type canvas_item;\nrender_mode unshaded, blend_premul_alpha, skip_vertex_transform;\n";
	code += vformat("#define LAYERS %d\n#define OWN %d\n", features.layers, features.own_textures);
	if (features.mode != LookFeatures2D::FLIGHT) {
		code += "#define GHOST\n";
	}
	if (features.mode == LookFeatures2D::BURST) {
		code += "#define BURST\n";
	}
	if (features.pictures & atlas) {
		code += "#define ATLAS\n";
	}
	if ((features.pictures & noisy) || tail) {
		code += "#define NOISE\n";
	}
	if (features.hue) {
		code += "#define HUE\n";
	}
	if (features.gradient_mode > 0) {
		code += vformat("#define SWEEP %d\n", features.gradient_mode);
	}
	const char *const kinds[] = { "HAS_BODY", "HAS_TAIL", "HAS_PARTICLES", "HAS_SATELLITES" };
	for (int k = 0; k < 4; ++k) {
		if (features.kinds & 1 << k) {
			code += vformat("#define %s\n", kinds[k]);
		}
	}
	for (int p = 0; p <= LookLayer2D::LAST_PICTURE; ++p) {
		if (features.pictures & 1u << p) {
			code += vformat("#define P%d\n", p);
		}
	}
	for (const char *part : { HEAD, VERTEX_START, VERTEX_TAIL, VERTEX_PARTICLES, VERTEX_REST, PICTURES, FRAGMENT }) {
		code += part;
	}
	return code;
}

} // namespace BlastBullets2D
