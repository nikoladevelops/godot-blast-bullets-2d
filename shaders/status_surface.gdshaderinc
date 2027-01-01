// Statuses and hit flashes of BlastBullets2D (BulletHurtbox2D, BulletFactory2D.give_status)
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

// Surfaces, including their literal colors and custom functions, are authored
// in sRGB. Godot converts source_color to linear only for linear viewports.
// A mid-grey reference follows that choice even across live HDR changes.
vec3 bb_display(vec3 bb_l_c) {
	if (bb_mid.r > 0.4) { return bb_l_c; }
	return mix(12.92 * bb_l_c, 1.055 * pow(max(bb_l_c, vec3(0.0)), vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), bb_l_c));
}

vec3 bb_output(vec3 bb_l_c, float bb_l_alpha) {
	if (bb_mid.r > 0.4) { return bb_l_c; }
	// Hardware blends after this conversion. Approximate the displayed
	// contribution of translucent paint between straight and premultiplied
	// sRGB, without sampling the canvas or changing coverage. Keep excess
	// brightness linear so glowing edges do not get gamma boosted twice.
	float bb_l_coverage = mix(0.5, 1.0, bb_l_alpha);
	vec3 bb_l_rgb = min(bb_l_c, vec3(1.0)) * bb_l_coverage;
	vec3 bb_l_linear = mix(bb_l_rgb / 12.92, pow(max((bb_l_rgb + 0.055) / 1.055, vec3(0.0)), vec3(2.4)), step(vec3(0.04045), bb_l_rgb));
	return bb_l_linear / bb_l_coverage + max(bb_l_c - 1.0, vec3(0.0));
}


struct BbSpot {
	vec2 bb_l_p;       // px / size
	vec2 bb_l_px;
	vec2 bb_l_uv;      // 0..1 over the picture, y down
	float bb_l_time;
	float bb_l_seed;
	float bb_l_edge;   // 0 inside .. 1 at the outline
	float bb_l_light;  // how bright the picture is here
	float bb_l_spread;
	float bb_l_glow;
	vec3 bb_l_a;
	vec3 bb_l_b;
};

vec2 bb_clouds(vec2 bb_l_at) {
	return texture(bb_noise, bb_l_at).rg;
}

// The same numbers on every graphics card: whole numbers are exact everywhere,
// the last bits of a sine are each driver's own.
float bb_dice(vec2 bb_l_cell) {
	uvec2 bb_l_q = uvec2(ivec2(floor(bb_l_cell * 256.0 + 0.5)));
	uint bb_l_h = bb_l_q.x * 1597334673u ^ bb_l_q.y * 3812015801u;
	bb_l_h = (bb_l_h ^ (bb_l_h >> 15u)) * 2246822519u;
	bb_l_h = (bb_l_h ^ (bb_l_h >> 13u)) * 3266489917u;
	return float((bb_l_h ^ (bb_l_h >> 16u)) >> 8u) / 16777216.0;
}

// The clock starts over at BB_LOOP seconds (StatusStack2D::advance). Everything
// that moves goes through these four: their speeds are rounded to whole turns
// in that time, so nothing jumps there, and what they return stays small.
const float BB_LOOP = 4096.0;
float bb_drift(float bb_l_time, float bb_l_speed) { // of a noise picture or a band: 0..1
	return fract(bb_l_time * (floor(bb_l_speed * BB_LOOP + 0.5) / BB_LOOP));
}
float bb_phase(float bb_l_time, float bb_l_speed) { // of a sine: 0..TAU
	return 6.2831853 * fract(bb_l_time * (floor(bb_l_speed * BB_LOOP / 6.2831853 + 0.5) / BB_LOOP));
}
float bb_roam(float bb_l_time, float bb_l_speed) { // of the points of bb_cells, which also take 1.7 times of it
	return 6.2831853 * 10.0 * fract(bb_l_time * (floor(bb_l_speed * BB_LOOP / 62.831853 + 0.5) / BB_LOOP));
}
const float BB_ROWS = 64.0; // so many rows of cells, then the same again
float bb_scroll(float bb_l_time, float bb_l_speed) { // of cells: 0..BB_ROWS
	return mod(bb_l_time * (floor(bb_l_speed * 64.0 + 0.5) / 64.0), BB_ROWS);
}

// Distance to the nearest and second nearest of scattered points, the dice of
// the nearest.
vec3 bb_cells(vec2 bb_l_at, float bb_l_moves) {
	vec2 bb_l_cell = floor(bb_l_at);
	vec2 bb_l_inside = bb_l_at - bb_l_cell;
	vec3 bb_l_found = vec3(8.0, 8.0, 0.0);
	for (int bb_l_y = -1; bb_l_y <= 1; bb_l_y++) {
		for (int bb_l_x = -1; bb_l_x <= 1; bb_l_x++) {
			vec2 bb_l_other = vec2(float(bb_l_x), float(bb_l_y));
			float bb_l_roll = bb_dice(vec2(bb_l_cell.x + bb_l_other.x, mod(bb_l_cell.y + bb_l_other.y, BB_ROWS)));
			float bb_l_turn = 6.2831853 * bb_l_roll + bb_l_moves;
			float bb_l_far = length(bb_l_other + 0.5 + 0.38 * vec2(cos(bb_l_turn), sin(bb_l_turn * 1.7 + bb_l_roll)) - bb_l_inside);
			// The first one wins a tie. No branches: a driver unrolls this.
			bb_l_found.z = bb_l_far < bb_l_found.x ? bb_l_roll : bb_l_found.z;
			bb_l_found.y = min(bb_l_found.y, max(bb_l_far, bb_l_found.x));
			bb_l_found.x = min(bb_l_found.x, bb_l_far);
		}
	}
	return bb_l_found;
}

// The cells of the surface `what`, zero for one without. Searched in this one
// place: functions are inlined and the loop unrolled, and five copies of it kept
// the GLES compiler of Apple's Simulator busy for minutes.
vec3 bb_cells_of(int bb_l_what, BbSpot bb_l_at) {
	vec2 bb_l_spot = bb_l_at.bb_l_p * 1.25 + bb_l_at.bb_l_seed * 17.0; // ice
	float bb_l_moves = 0.0;
	if (bb_l_what == 4) { // poison
		bb_l_spot = vec2(bb_l_at.bb_l_p.x * 1.5, bb_l_at.bb_l_p.y * 1.5 + bb_scroll(bb_l_at.bb_l_time, 0.9)) + bb_l_at.bb_l_seed * 9.0;
	} else if (bb_l_what == 6) { // lava
		vec2 bb_l_flow = (bb_clouds(bb_l_at.bb_l_p * 0.14 + vec2(bb_drift(bb_l_at.bb_l_time, 0.02), bb_l_at.bb_l_seed)) - 0.5) * 0.9;
		bb_l_spot = bb_l_at.bb_l_p * 0.95 + bb_l_flow + bb_l_at.bb_l_seed * 13.0;
		bb_l_moves = bb_roam(bb_l_at.bb_l_time, 0.35);
	} else if (bb_l_what == 7) { // stone
		float bb_l_rough = bb_clouds(bb_l_at.bb_l_p * 0.22 + bb_l_at.bb_l_seed * 2.0).r;
		bb_l_spot = bb_l_at.bb_l_p * 0.7 + (bb_l_rough - 0.5) * 1.2 + bb_l_at.bb_l_seed * 11.0;
	} else if (bb_l_what == 8) { // water
		vec2 bb_l_bend = (bb_clouds(bb_l_at.bb_l_p * 0.16 + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.11))) - 0.5);
		bb_l_spot = bb_l_at.bb_l_p * 0.9 + bb_l_bend + vec2(0.0, -bb_scroll(bb_l_at.bb_l_time, 0.35));
		bb_l_moves = bb_roam(bb_l_at.bb_l_time, 1.1);
	} else if (bb_l_what != 3) {
		return vec3(0.0);
	}
	return bb_cells(bb_l_spot, bb_l_moves);
}

vec4 bb_surface_1(vec4 bb_l_base, BbSpot bb_l_at) { // tint
	return vec4(bb_l_at.bb_l_a * (0.25 + bb_l_at.bb_l_light * 1.15), bb_l_base.a);
}

vec4 bb_surface_2(vec4 bb_l_base, BbSpot bb_l_at) { // fire
	vec2 bb_l_sway = (bb_clouds(bb_l_at.bb_l_p * 0.12 + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.13))) - 0.5) * 0.35;
	float bb_l_low = bb_clouds(bb_l_at.bb_l_p * vec2(0.26, 0.15) + bb_l_sway + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.42))).r;
	float bb_l_quick = bb_clouds(bb_l_at.bb_l_p * vec2(0.42, 0.24) + bb_l_sway + vec2(bb_l_at.bb_l_seed * 3.0, bb_drift(bb_l_at.bb_l_time, 0.71))).g;
	float bb_l_heat = bb_l_low * 0.62 + bb_l_quick * 0.48 + bb_l_at.bb_l_edge * 0.22 + (bb_l_at.bb_l_uv.y - 0.5) * 0.16;
	float bb_l_flame = smoothstep(0.5, 0.68, bb_l_heat);
	vec3 bb_l_burning = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, smoothstep(0.56, 0.74, bb_l_heat)) + vec3(1.0, 0.9, 0.6) * smoothstep(0.74, 0.86, bb_l_heat);
	vec3 bb_l_charred = bb_l_base.rgb * vec3(0.42, 0.34, 0.32) + bb_l_at.bb_l_b * 0.10;
	return vec4(mix(bb_l_charred, bb_l_burning * bb_l_at.bb_l_glow, bb_l_flame), bb_l_base.a);
}

vec4 bb_surface_3(vec4 bb_l_base, BbSpot bb_l_at, vec3 bb_l_facet) { // ice
	float bb_l_crack = 1.0 - smoothstep(0.015, 0.085, bb_l_facet.y - bb_l_facet.x);
	float bb_l_frost = bb_clouds(bb_l_at.bb_l_p * 0.45 + bb_l_at.bb_l_seed).g;
	float bb_l_tone = clamp(bb_l_at.bb_l_light * 0.75 + bb_l_facet.z * 0.26 + 0.12, 0.0, 1.0);
	vec3 bb_l_ice = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, bb_l_tone);
	bb_l_ice += vec3(0.85, 0.95, 1.0) * (bb_l_crack * 0.42 + bb_l_at.bb_l_edge * 0.55 + smoothstep(0.55, 0.75, bb_l_frost) * 0.22);
	// A glint wanders over the facets.
	float bb_l_band = fract((bb_l_at.bb_l_p.x + bb_l_at.bb_l_p.y * 0.6) * 0.16 - bb_drift(bb_l_at.bb_l_time, 0.22) + bb_l_facet.z * 0.12);
	bb_l_ice += vec3(1.0) * smoothstep(0.93, 0.985, bb_l_band) * (0.35 + bb_l_facet.z * 0.65) * bb_l_at.bb_l_glow;
	return vec4(bb_l_ice, bb_l_base.a);
}

vec4 bb_surface_4(vec4 bb_l_base, BbSpot bb_l_at, vec3 bb_l_cells) { // poison: veins under the skin, bubbles that rise
	vec2 bb_l_n = bb_clouds(bb_l_at.bb_l_p * 0.2 + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.05)));
	float bb_l_vein = pow(1.0 - abs(bb_l_n.r * 2.0 - 1.0), 7.0);
	vec3 bb_l_skin = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, clamp(bb_l_at.bb_l_light * 0.9 + 0.08, 0.0, 1.0)) * (0.82 + 0.18 * sin(bb_phase(bb_l_at.bb_l_time, 3.0) + bb_l_n.g * 6.0));
	float bb_l_size = 0.10 + bb_l_cells.z * 0.22;
	float bb_l_there = step(0.45, bb_l_cells.z);
	float bb_l_bubble = bb_l_there * (1.0 - smoothstep(bb_l_size - 0.05, bb_l_size, bb_l_cells.x));
	float bb_l_rim = bb_l_there * (1.0 - smoothstep(0.0, 0.07, abs(bb_l_cells.x - bb_l_size)));
	bb_l_skin = mix(bb_l_skin, bb_l_at.bb_l_a * 1.25, bb_l_bubble * 0.45) + bb_l_at.bb_l_a * (bb_l_rim * 0.7 + bb_l_vein * 0.55) * bb_l_at.bb_l_glow;
	return vec4(mix(bb_l_base.rgb * bb_l_at.bb_l_a, bb_l_skin, 0.8) + bb_l_at.bb_l_a * bb_l_at.bb_l_edge * 0.35, bb_l_base.a);
}

vec4 bb_surface_5(vec4 bb_l_base, BbSpot bb_l_at) { // lightning
	float bb_l_beat = floor(bb_l_at.bb_l_time * 14.0);
	vec2 bb_l_jump = vec2(bb_dice(vec2(bb_l_beat, bb_l_at.bb_l_seed)), bb_dice(vec2(bb_l_at.bb_l_seed, bb_l_beat)));
	float bb_l_arcs = 0.0;
	for (int bb_l_k = 0; bb_l_k < 2; bb_l_k++) {
		vec2 bb_l_n = bb_clouds(bb_l_at.bb_l_p * (0.13 + 0.09 * float(bb_l_k)) + bb_l_jump + float(bb_l_k) * 0.37);
		float bb_l_ridge = abs(mix(bb_l_n.r, bb_l_n.g, 0.25) - 0.5);
		bb_l_arcs += (1.0 - smoothstep(0.0, 0.022, bb_l_ridge)) + 0.45 * (1.0 - smoothstep(0.0, 0.11, bb_l_ridge));
	}
	float bb_l_flash = step(0.72, bb_dice(vec2(bb_l_beat, bb_l_at.bb_l_seed + 4.0)));
	vec3 bb_l_lit = bb_l_base.rgb * (0.72 + 0.5 * bb_l_flash) + bb_l_at.bb_l_b * (0.16 + bb_l_at.bb_l_edge * (0.55 + 0.7 * bb_l_flash));
	return vec4(bb_l_lit + mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, clamp(bb_l_arcs, 0.0, 1.0)) * bb_l_arcs * bb_l_at.bb_l_glow, bb_l_base.a);
}

vec4 bb_surface_6(vec4 bb_l_base, BbSpot bb_l_at, vec3 bb_l_plate) { // lava: a crust, and what shows through it
	float bb_l_gap = 1.0 - smoothstep(0.02, 0.20, bb_l_plate.y - bb_l_plate.x);
	float bb_l_glow = bb_l_gap * (0.75 + 0.35 * sin(bb_phase(bb_l_at.bb_l_time, 1.6) + bb_l_plate.z * 6.0)) + smoothstep(0.62, 0.8, bb_clouds(bb_l_at.bb_l_p * 0.3 - vec2(0.0, bb_drift(bb_l_at.bb_l_time, 0.06))).r) * 0.25;
	vec3 bb_l_crust = bb_l_at.bb_l_b * (0.35 + bb_l_at.bb_l_light * 0.6 + bb_l_plate.z * 0.25);
	vec3 bb_l_melt = mix(bb_l_at.bb_l_a, vec3(1.0, 0.92, 0.55), smoothstep(0.7, 1.05, bb_l_glow));
	return vec4(mix(bb_l_crust, bb_l_melt * bb_l_at.bb_l_glow, clamp(bb_l_glow, 0.0, 1.0)) + bb_l_at.bb_l_a * bb_l_at.bb_l_edge * 0.3, bb_l_base.a);
}

vec4 bb_surface_7(vec4 bb_l_base, BbSpot bb_l_at, vec3 bb_l_plate) { // stone
	float bb_l_grain = bb_clouds(bb_l_at.bb_l_p * 0.9 + bb_l_at.bb_l_seed).g;
	float bb_l_rough = bb_clouds(bb_l_at.bb_l_p * 0.22 + bb_l_at.bb_l_seed * 2.0).r;
	float bb_l_crack = 1.0 - smoothstep(0.01, 0.055, bb_l_plate.y - bb_l_plate.x);
	float bb_l_tone = clamp(bb_l_at.bb_l_light * 0.85 + (bb_l_grain - 0.5) * 0.5 + (bb_l_rough - 0.5) * 0.35 + 0.1, 0.0, 1.0);
	vec3 bb_l_rock = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, bb_l_tone) * (1.0 - bb_l_crack * 0.65);
	return vec4(bb_l_rock * (1.0 - bb_l_at.bb_l_edge * 0.25), bb_l_base.a);
}

vec4 bb_surface_8(vec4 bb_l_base, BbSpot bb_l_at, vec3 bb_l_net) { // water
	float bb_l_caustic = pow(1.0 - clamp(bb_l_net.y - bb_l_net.x, 0.0, 1.0), 9.0);
	float bb_l_run = bb_clouds(vec2(bb_l_at.bb_l_p.x * 0.5, bb_l_at.bb_l_p.y * 0.1 - bb_drift(bb_l_at.bb_l_time, 0.28)) + bb_l_at.bb_l_seed).g;
	vec3 bb_l_wet = mix(bb_l_base.rgb, mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, bb_l_at.bb_l_light), 0.62);
	bb_l_wet += bb_l_at.bb_l_a * (bb_l_caustic * 0.6 + smoothstep(0.62, 0.74, bb_l_run) * 0.45 + bb_l_at.bb_l_edge * 0.4) * bb_l_at.bb_l_glow;
	return vec4(bb_l_wet, bb_l_base.a);
}

vec4 bb_surface_9(vec4 bb_l_base, BbSpot bb_l_at) { // acid: it eats holes
	float bb_l_eaten = bb_clouds(bb_l_at.bb_l_p * 0.24 + bb_l_at.bb_l_seed).r * 0.7 + bb_clouds(bb_l_at.bb_l_p * 0.6 + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.03))).g * 0.3;
	float bb_l_hole = 0.5 + 0.15 * bb_l_at.bb_l_spread + 0.012 * sin(bb_phase(bb_l_at.bb_l_time, 5.0) + bb_l_at.bb_l_p.x * 4.0);
	float bb_l_rim = 1.0 - smoothstep(0.0, 0.075, abs(bb_l_eaten - bb_l_hole));
	float bb_l_gone = smoothstep(bb_l_hole, bb_l_hole + 0.02, bb_l_eaten);
	float bb_l_fizz = step(0.8, bb_dice(floor(bb_l_at.bb_l_p * 7.0) + floor(bb_l_at.bb_l_time * 9.0)));
	vec3 bb_l_left = bb_l_base.rgb * mix(vec3(1.0), bb_l_at.bb_l_b * 1.4 + 0.25, 0.55);
	vec3 bb_l_color = bb_l_left + mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, bb_l_rim) * bb_l_rim * (1.0 + bb_l_fizz * 0.8) * bb_l_at.bb_l_glow;
	return vec4(bb_l_color, bb_l_base.a * (1.0 - bb_l_gone * 0.92));
}

vec4 bb_surface_10(vec4 bb_l_base, BbSpot bb_l_at) { // dark
	vec2 bb_l_swirl = (bb_clouds(bb_l_at.bb_l_p * 0.1 + vec2(bb_drift(bb_l_at.bb_l_time, 0.05), bb_l_at.bb_l_seed)) - 0.5) * 0.7;
	float bb_l_smoke = bb_clouds(bb_l_at.bb_l_p * 0.2 + bb_l_swirl + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.12))).r;
	vec3 bb_l_shade = bb_l_at.bb_l_b * (0.25 + bb_l_at.bb_l_light * 0.7);
	float bb_l_wisp = smoothstep(0.5, 0.74, bb_l_smoke);
	float bb_l_pulse = 0.75 + 0.25 * sin(bb_phase(bb_l_at.bb_l_time, 2.6));
	return vec4(bb_l_shade + bb_l_at.bb_l_a * (bb_l_wisp * 0.55 + bb_l_at.bb_l_edge * 1.1 * bb_l_pulse) * bb_l_at.bb_l_glow, bb_l_base.a);
}

vec4 bb_surface_11(vec4 bb_l_base, BbSpot bb_l_at) { // holy
	float bb_l_band = fract((bb_l_at.bb_l_uv.x + bb_l_at.bb_l_uv.y * 0.7) * 0.55 - bb_drift(bb_l_at.bb_l_time, 0.35));
	float bb_l_ray = smoothstep(0.78, 0.9, bb_l_band) * (1.0 - smoothstep(0.9, 1.0, bb_l_band));
	vec2 bb_l_cell = floor(bb_l_at.bb_l_p * 2.2);
	float bb_l_roll = bb_dice(bb_l_cell + bb_l_at.bb_l_seed * 31.0);
	vec2 bb_l_off = abs(fract(bb_l_at.bb_l_p * 2.2) - 0.5);
	float bb_l_star = max(0.0, 1.0 - (bb_l_off.x * bb_l_off.y * 90.0 + max(bb_l_off.x, bb_l_off.y) * 2.2));
	float bb_l_twinkle = step(0.75, bb_l_roll) * bb_l_star * max(0.0, sin(bb_phase(bb_l_at.bb_l_time, 4.0) + bb_l_roll * 40.0));
	vec3 bb_l_lit = mix(bb_l_base.rgb, bb_l_base.rgb * bb_l_at.bb_l_a * 1.25 + bb_l_at.bb_l_b * 0.22, 0.7);
	return vec4(bb_l_lit + bb_l_at.bb_l_a * (bb_l_ray * 0.8 + bb_l_twinkle * 1.4 + bb_l_at.bb_l_edge * 0.9) * bb_l_at.bb_l_glow, bb_l_base.a);
}

vec4 bb_surface_12(vec4 bb_l_base, BbSpot bb_l_at) { // blood: it runs down
	float bb_l_column = bb_clouds(vec2(bb_l_at.bb_l_p.x * 0.35 + bb_l_at.bb_l_seed, 0.37)).r;
	float bb_l_thin = bb_clouds(vec2(bb_l_at.bb_l_p.x * 0.9 + bb_l_at.bb_l_seed, 0.81)).g;
	float bb_l_reach = (bb_l_column * 1.4 - 0.35) * (0.55 + 0.75 * bb_l_at.bb_l_spread) + (bb_l_thin - 0.5) * 0.25;
	float bb_l_run = 1.0 - smoothstep(bb_l_reach - 0.03, bb_l_reach + 0.02, bb_l_at.bb_l_uv.y);
	float bb_l_splash = smoothstep(0.58, 0.63, bb_clouds(bb_l_at.bb_l_p * 0.3 + bb_l_at.bb_l_seed * 5.0).r);
	float bb_l_there = max(bb_l_run, bb_l_splash);
	float bb_l_shine = smoothstep(0.66, 0.8, bb_clouds(bb_l_at.bb_l_p * vec2(0.7, 0.25) + vec2(0.0, -bb_drift(bb_l_at.bb_l_time, 0.04))).g);
	vec3 bb_l_red = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, clamp(bb_l_at.bb_l_light * 0.8 + 0.15, 0.0, 1.0)) + vec3(1.0, 0.7, 0.7) * bb_l_shine * 0.4 * bb_l_at.bb_l_glow;
	return vec4(mix(bb_l_base.rgb * vec3(1.0, 0.82, 0.82), bb_l_red, bb_l_there * 0.92), bb_l_base.a);
}

vec4 bb_surface_13(vec4 bb_l_base, BbSpot bb_l_at) { // rage
	float bb_l_beat = fract(bb_l_at.bb_l_time * 1.5);
	float bb_l_pulse = exp(-bb_l_beat * 5.0) + 0.6 * exp(-fract(bb_l_beat + 0.78) * 6.0);
	vec3 bb_l_hot = mix(vec3(bb_l_at.bb_l_light), bb_l_base.rgb, 0.45) * mix(vec3(1.0), bb_l_at.bb_l_a * 1.5, 0.65);
	float bb_l_steam = smoothstep(0.58, 0.76, bb_clouds(bb_l_at.bb_l_p * vec2(0.3, 0.18) + vec2(bb_l_at.bb_l_seed, bb_drift(bb_l_at.bb_l_time, 0.6))).r);
	return vec4(bb_l_hot + bb_l_at.bb_l_a * (bb_l_at.bb_l_edge * (0.55 + 1.5 * bb_l_pulse) + bb_l_pulse * 0.12) * bb_l_at.bb_l_glow + bb_l_at.bb_l_b * bb_l_steam * 0.4, bb_l_base.a);
}

vec4 bb_surface_14(vec4 bb_l_base, BbSpot bb_l_at) { // ghost
	float bb_l_wave = 0.5 + 0.5 * sin(bb_l_at.bb_l_p.y * 2.2 + bb_phase(bb_l_at.bb_l_time, 2.4) + sin(bb_l_at.bb_l_p.x * 0.9 + bb_phase(bb_l_at.bb_l_time, 1.0)) * 1.3);
	vec3 bb_l_pale = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, bb_l_at.bb_l_light) + bb_l_at.bb_l_a * bb_l_at.bb_l_edge * 0.8 * bb_l_at.bb_l_glow;
	return vec4(bb_l_pale, bb_l_base.a * clamp(0.18 + bb_l_at.bb_l_light * 0.25 + bb_l_wave * 0.18 + bb_l_at.bb_l_edge * 0.55, 0.0, 1.0));
}

vec4 bb_surface_16(vec4 bb_l_base, BbSpot bb_l_at) { // slime: it runs down from above
	float bb_l_column = bb_clouds(vec2(bb_l_at.bb_l_p.x * 0.22 + bb_l_at.bb_l_seed, 0.13)).r;
	float bb_l_reach = (bb_l_column * 1.5 - 0.1) * (0.35 + bb_l_at.bb_l_spread) + 0.04 * sin(bb_phase(bb_l_at.bb_l_time, 1.4) + bb_l_at.bb_l_p.x);
	float bb_l_there = 1.0 - smoothstep(bb_l_reach - 0.02, bb_l_reach + 0.03, bb_l_at.bb_l_uv.y);
	float bb_l_lip = bb_l_there * smoothstep(bb_l_reach - 0.16, bb_l_reach, bb_l_at.bb_l_uv.y);
	vec2 bb_l_n = bb_clouds(bb_l_at.bb_l_p * 0.2 + vec2(bb_l_at.bb_l_seed, -bb_drift(bb_l_at.bb_l_time, 0.03)));
	float bb_l_shine = smoothstep(0.6, 0.66, bb_l_n.g) * 0.6 + smoothstep(0.7, 0.72, bb_l_n.r) * 0.6;
	vec3 bb_l_goo = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, clamp(0.25 + bb_l_at.bb_l_light * 0.45 + bb_l_lip * 0.35, 0.0, 1.0)) + vec3(0.9, 1.0, 0.9) * bb_l_shine * bb_l_at.bb_l_glow * 0.6;
	return vec4(mix(bb_l_base.rgb * mix(vec3(1.0), bb_l_at.bb_l_a, 0.4), mix(bb_l_base.rgb, bb_l_goo, 0.82), bb_l_there), bb_l_base.a);
}

vec4 bb_surface_17(vec4 bb_l_base, BbSpot bb_l_at) { // dissolve: nothing is left at a spread of 1
	float bb_l_grain = bb_clouds(bb_l_at.bb_l_p * 0.3 + bb_l_at.bb_l_seed).r * 0.65 + bb_clouds(bb_l_at.bb_l_p * 0.85 + bb_l_at.bb_l_seed).g * 0.35;
	float bb_l_front = bb_l_at.bb_l_spread * 1.24 - 0.12 - clamp((bb_l_grain - 0.5) * 1.8 + 0.5, 0.0, 1.0);
	float bb_l_rim = (1.0 - smoothstep(0.0, 0.13, -bb_l_front)) * step(0.001, bb_l_at.bb_l_spread);
	vec3 bb_l_color = mix(bb_l_base.rgb, mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, smoothstep(0.3, 1.0, bb_l_rim)) * bb_l_at.bb_l_glow, bb_l_rim);
	return vec4(bb_l_color, bb_l_base.a * (1.0 - smoothstep(-0.01, 0.01, bb_l_front)));
}

vec4 bb_surface_18(vec4 bb_l_base, BbSpot bb_l_at) { // sand: grains that pile up from below
	float bb_l_heap = bb_clouds(vec2(bb_l_at.bb_l_p.x * 0.16 + bb_l_at.bb_l_seed, 0.61)).r;
	float bb_l_level = 1.0 - (0.25 + bb_l_heap * 0.75) * (0.35 + bb_l_at.bb_l_spread * 0.75);
	float bb_l_dust = bb_clouds(bb_l_at.bb_l_p * 0.3 + bb_l_at.bb_l_seed).r;
	float bb_l_there = max(smoothstep(bb_l_level - 0.05, bb_l_level + 0.05, bb_l_at.bb_l_uv.y), smoothstep(0.52, 0.6, bb_l_dust));
	vec2 bb_l_cell = floor(bb_l_at.bb_l_px * 0.55 + vec2(0.0, mod(floor(bb_l_at.bb_l_time * 8.0), 1024.0) * step(0.5, bb_l_dust)));
	float bb_l_grain = bb_dice(vec2(bb_l_cell.x, mod(bb_l_cell.y, 1024.0)));
	vec3 bb_l_sand = mix(bb_l_at.bb_l_b, bb_l_at.bb_l_a, clamp(bb_l_at.bb_l_light * 0.35 + bb_l_grain * 0.6 + 0.1, 0.0, 1.0)) + vec3(1.0, 0.95, 0.8) * step(0.965, bb_l_grain) * 0.5 * bb_l_at.bb_l_glow;
	return vec4(mix(bb_l_base.rgb * mix(vec3(1.0), bb_l_at.bb_l_a, 0.45), bb_l_sand, bb_l_there), bb_l_base.a);
}

vec4 bb_surface_19(vec4 bb_l_base, BbSpot bb_l_at) { // shield: a net of hexagons
	vec2 bb_l_q = bb_l_at.bb_l_p * 1.7;
	vec2 bb_l_r = vec2(1.0, 1.7320508);
	vec2 bb_l_one = mod(bb_l_q, bb_l_r) - bb_l_r * 0.5;
	vec2 bb_l_two = mod(bb_l_q - bb_l_r * 0.5, bb_l_r) - bb_l_r * 0.5;
	bool bb_l_nearer = dot(bb_l_one, bb_l_one) < dot(bb_l_two, bb_l_two);
	vec2 bb_l_inside = bb_l_nearer ? bb_l_one : bb_l_two;
	vec2 bb_l_cell = bb_l_q - bb_l_inside;
	vec2 bb_l_far = abs(bb_l_inside);
	float bb_l_border = smoothstep(0.40, 0.49, max(dot(bb_l_far, vec2(0.5, 0.8660254)), bb_l_far.x));
	float bb_l_wave = smoothstep(0.75, 1.0, sin(bb_phase(bb_l_at.bb_l_time, 2.4) - length(bb_l_cell) * 0.55 + bb_dice(bb_l_cell) * 0.9));
	vec3 bb_l_field = bb_l_at.bb_l_a * (bb_l_border * (0.35 + 0.8 * bb_l_wave) + bb_l_wave * 0.16 + bb_l_at.bb_l_edge * 1.1) * bb_l_at.bb_l_glow;
	return vec4(mix(bb_l_base.rgb, bb_l_base.rgb * bb_l_at.bb_l_b * 1.4, 0.35) + bb_l_field, bb_l_base.a);
}

vec2 bb_glitch_push(BbSpot bb_l_at) {
	float bb_l_beat = floor(bb_l_at.bb_l_time * 11.0);
	float bb_l_row = floor(bb_l_at.bb_l_uv.y * 14.0 + bb_dice(vec2(bb_l_beat, 1.0)) * 3.0);
	float bb_l_roll = bb_dice(vec2(bb_l_row, bb_l_beat + bb_l_at.bb_l_seed * 7.0));
	float bb_l_push = bb_l_roll > 0.72 ? (bb_dice(vec2(bb_l_beat, bb_l_row)) - 0.5) * 0.28 : 0.0;
	return vec2(bb_l_push, 0.012 + 0.03 * step(0.8, bb_dice(vec2(bb_l_beat, 5.0))));
}

// The picture at the left, in the middle and at the right of the push.
vec4 bb_glitch(BbSpot bb_l_at, vec4 bb_l_l, vec4 bb_l_m, vec4 bb_l_r) {
	float bb_l_beat = floor(bb_l_at.bb_l_time * 11.0);
	float bb_l_row = floor(bb_l_at.bb_l_uv.y * 14.0 + bb_dice(vec2(bb_l_beat, 1.0)) * 3.0);
	float bb_l_roll = bb_dice(vec2(bb_l_row, bb_l_beat + bb_l_at.bb_l_seed * 7.0));
	float bb_l_line = 0.86 + 0.14 * step(0.5, fract(bb_l_at.bb_l_px.y * 0.25));
	vec3 bb_l_split_up = vec3(bb_l_l.r * bb_l_l.a, bb_l_m.g * bb_l_m.a, bb_l_r.b * bb_l_r.a);
	vec3 bb_l_color = mix(bb_l_split_up, bb_l_split_up * bb_l_at.bb_l_a + bb_l_at.bb_l_b * 0.12 * step(0.9, bb_l_roll), 0.6) * bb_l_line;
	bb_l_color += (bb_l_at.bb_l_a * bb_l_l.a * (1.0 - bb_l_m.a) + bb_l_at.bb_l_b * bb_l_r.a * (1.0 - bb_l_m.a)) * bb_l_at.bb_l_glow;
	return vec4(bb_l_color, max(bb_l_m.a, max(bb_l_l.a, bb_l_r.a) * 0.75));
}

vec4 bb_surface(int bb_l_what, vec4 bb_l_base, BbSpot bb_l_at) {
	vec3 bb_l_cells = bb_cells_of(bb_l_what, bb_l_at);
	if (bb_l_what == 1) { return bb_surface_1(bb_l_base, bb_l_at); }
	if (bb_l_what == 2) { return bb_surface_2(bb_l_base, bb_l_at); }
	if (bb_l_what == 3) { return bb_surface_3(bb_l_base, bb_l_at, bb_l_cells); }
	if (bb_l_what == 4) { return bb_surface_4(bb_l_base, bb_l_at, bb_l_cells); }
	if (bb_l_what == 5) { return bb_surface_5(bb_l_base, bb_l_at); }
	if (bb_l_what == 6) { return bb_surface_6(bb_l_base, bb_l_at, bb_l_cells); }
	if (bb_l_what == 7) { return bb_surface_7(bb_l_base, bb_l_at, bb_l_cells); }
	if (bb_l_what == 8) { return bb_surface_8(bb_l_base, bb_l_at, bb_l_cells); }
	if (bb_l_what == 9) { return bb_surface_9(bb_l_base, bb_l_at); }
	if (bb_l_what == 10) { return bb_surface_10(bb_l_base, bb_l_at); }
	if (bb_l_what == 11) { return bb_surface_11(bb_l_base, bb_l_at); }
	if (bb_l_what == 12) { return bb_surface_12(bb_l_base, bb_l_at); }
	if (bb_l_what == 13) { return bb_surface_13(bb_l_base, bb_l_at); }
	if (bb_l_what == 14) { return bb_surface_14(bb_l_base, bb_l_at); }
	if (bb_l_what == 16) { return bb_surface_16(bb_l_base, bb_l_at); }
	if (bb_l_what == 17) { return bb_surface_17(bb_l_base, bb_l_at); }
	if (bb_l_what == 18) { return bb_surface_18(bb_l_base, bb_l_at); }
	if (bb_l_what == 19) { return bb_surface_19(bb_l_base, bb_l_at); }
#if BB_OWN > 0
	if (bb_l_what >= 100) { return bb_own_surface(bb_l_what - 100, bb_l_base, bb_l_at.bb_l_p, bb_l_at.bb_l_time, bb_l_at.bb_l_spread); }
#endif
	return bb_l_base;
}

// Patches that grow until they are one.
float bb_spread(vec2 bb_l_p, float bb_l_seed, float bb_l_spread) {
	float bb_l_patch = bb_clouds(bb_l_p * 0.17 + bb_l_seed * 7.0).r * 0.75 + bb_clouds(bb_l_p * 0.5 + bb_l_seed).g * 0.25;
	return smoothstep(0.0, 0.12, bb_l_spread * 1.3 - clamp((bb_l_patch - 0.5) * 1.7 + 0.5, 0.0, 1.0) - 0.02);
}

// `state`: how far it has spread, its size in px, its clock, its number.
BbSpot bb_spot_of(vec4 bb_l_first, vec4 bb_l_second, vec4 bb_l_state, vec2 bb_l_px, vec2 bb_l_uv, float bb_l_edge, vec3 bb_l_color) {
	BbSpot bb_l_at;
	bb_l_at.bb_l_px = bb_l_px;
	bb_l_at.bb_l_p = bb_l_px / bb_l_state.y;
	bb_l_at.bb_l_glow = bb_l_second.a;
	bb_l_at.bb_l_a = bb_l_first.rgb;
	bb_l_at.bb_l_b = bb_l_second.rgb;
	bb_l_at.bb_l_uv = bb_l_uv;
	bb_l_at.bb_l_time = bb_l_state.z;
	bb_l_at.bb_l_seed = bb_l_state.w;
	bb_l_at.bb_l_edge = bb_l_edge;
	bb_l_at.bb_l_light = clamp(dot(bb_l_color, vec3(0.299, 0.587, 0.114)), 0.0, 1.0);
	bb_l_at.bb_l_spread = bb_l_state.x;
	return bb_l_at;
}

// How much of a surface is seen at this spot.
float bb_weight(int bb_l_what, BbSpot bb_l_at, float bb_l_strength) {
	// These spread in a way of their own.
	bool bb_l_whole = bb_l_what == 17 || bb_l_what == 14 || bb_l_what == 15 || bb_l_what == 13;
	float bb_l_there = bb_l_whole ? (bb_l_what == 17 ? 1.0 : bb_l_at.bb_l_spread) : bb_spread(bb_l_at.bb_l_p, bb_l_at.bb_l_seed, bb_l_at.bb_l_spread);
	return bb_l_there * bb_l_strength;
}

// Two numbers of 12 bits each (0 to 16) in every float.
vec4 bb_pairs(vec2 bb_l_packed) {
	vec2 bb_l_high = floor(bb_l_packed / 4096.0);
	vec2 bb_l_low = bb_l_packed - bb_l_high * 4096.0;
	return vec4(bb_l_high.x, bb_l_low.x, bb_l_high.y, bb_l_low.y) / 256.0;
}

vec4 bb_status_paint(vec4 bb_l_given, vec2 bb_l_uv, vec4 bb_l_region, vec2 bb_l_pixel, vec4 bb_l_ring_a, vec4 bb_l_ring_b) {
	vec2 bb_l_span = max(abs(bb_l_region.zw), vec2(0.000001));
	vec2 bb_l_spot = (bb_l_uv - bb_l_region.xy) / bb_l_span;
	vec2 bb_l_px = (bb_l_spot - 0.5) * bb_l_span / max(bb_l_pixel, vec2(0.000001));
	vec4 bb_l_unpainted = vec4(bb_display(bb_l_given.rgb), bb_l_given.a);
	vec4 bb_l_color = bb_l_unpainted;
	float bb_l_keep = 1.0;
	float bb_l_empty = 0.0;
	for (int bb_l_k = 0; bb_l_k < 8; bb_l_k++) {
		float bb_l_turn = 0.7853982 * float(bb_l_k);
		vec2 bb_l_near = bb_l_spot + vec2(cos(bb_l_turn), sin(bb_l_turn)) * 0.035;
		vec2 bb_l_inside = step(vec2(0.0), bb_l_near) * step(bb_l_near, vec2(1.0));
		bb_l_empty += 1.0 - (bb_l_k < 4 ? bb_l_ring_a[bb_l_k] : bb_l_ring_b[bb_l_k - 4]) * bb_l_inside.x * bb_l_inside.y;
	}
	float bb_l_edge = smoothstep(0.05, 0.6, bb_l_empty / 8.0) * clamp(bb_l_given.a, 0.0, 1.0);
	int bb_l_count = int(bb_status_head.z);
	for (int bb_l_k = 0; bb_l_k < bb_l_count; bb_l_k++) {
		vec4 bb_l_a = bb_l_k == 0 ? bb_status_a0 : (bb_l_k == 1 ? bb_status_a1 : (bb_l_k == 2 ? bb_status_a2 : bb_status_a3));
		vec4 bb_l_b = bb_l_k == 0 ? bb_status_b0 : (bb_l_k == 1 ? bb_status_b1 : (bb_l_k == 2 ? bb_status_b2 : bb_status_b3));
		vec4 bb_l_first = bb_pairs(bb_l_a.xy);
		vec4 bb_l_second = bb_pairs(bb_l_a.zw);
		int bb_l_what = int(floor(bb_l_b.x * 0.5));
		bb_l_b.x -= 2.0 * float(bb_l_what);
		BbSpot bb_l_at = bb_spot_of(bb_l_first, bb_l_second, bb_l_b, bb_l_px, bb_l_spot, bb_l_edge, bb_l_color.rgb);
		vec4 bb_l_painted = bb_l_what == 15 ? bb_glitch(bb_l_at, bb_l_color, bb_l_color, bb_l_color) : bb_surface(bb_l_what, bb_l_color, bb_l_at);
		float bb_l_weight = bb_weight(bb_l_what, bb_l_at, bb_l_first.a);
		bb_l_keep *= 1.0 - bb_l_weight;
		bb_l_color = mix(bb_l_color, bb_l_painted, bb_l_weight);
	}
	vec4 bb_l_flash = bb_pairs(bb_status_head.xy);
	if (bb_status_head.w > 0.0) { bb_l_flash.a = bb_status_head.w; }
	bb_l_color.rgb = mix(bb_l_color.rgb, bb_l_flash.rgb, bb_l_flash.a);
	bb_l_keep *= 1.0 - bb_l_flash.a;
	vec3 bb_l_correction = bb_l_given.rgb - bb_output(bb_l_unpainted.rgb, bb_l_unpainted.a);
	return bb_l_keep < 1.0 ? vec4(bb_output(bb_l_color.rgb, bb_l_color.a) + bb_l_keep * bb_l_correction, bb_l_color.a) : bb_l_given;
}

#define BB_SPAN max(abs(REGION_RECT.zw), vec2(0.000001))
#define BB_NEAR(bb_l_uv, bb_l_x, bb_l_y) texture(TEXTURE, REGION_RECT.xy + clamp((bb_l_uv - REGION_RECT.xy) / BB_SPAN + vec2(bb_l_x, bb_l_y), vec2(0.0), vec2(1.0)) * BB_SPAN).a
#define BB_RING_A(bb_l_uv) vec4(BB_NEAR(bb_l_uv, 0.035, 0.0), BB_NEAR(bb_l_uv, 0.02475, 0.02475), BB_NEAR(bb_l_uv, 0.0, 0.035), BB_NEAR(bb_l_uv, -0.02475, 0.02475))
#define BB_RING_B(bb_l_uv) vec4(BB_NEAR(bb_l_uv, -0.035, 0.0), BB_NEAR(bb_l_uv, -0.02475, -0.02475), BB_NEAR(bb_l_uv, 0.0, -0.035), BB_NEAR(bb_l_uv, 0.02475, -0.02475))
#define bb_status(bb_l_color, bb_l_uv) (bb_status_head.z > 0.0 ? bb_status_paint(bb_l_color, bb_l_uv, REGION_RECT, TEXTURE_PIXEL_SIZE, BB_RING_A(bb_l_uv), BB_RING_B(bb_l_uv)) : (bb_l_color))
#endif
