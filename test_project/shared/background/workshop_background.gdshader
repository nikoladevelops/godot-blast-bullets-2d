// A screen-filling clockwork workshop bench floor: tiles the slate slab texture in
// world space so camera shake, pan and zoom stay anchored to the floor, with optional
// smooth scrolling and a subtle warm-lamp edge vignette.
shader_type canvas_item;

uniform sampler2D floor_tex : source_color, repeat_enable, filter_linear_mipmap;
uniform vec2 rect_size = vec2(1152.0, 648.0);
uniform vec2 camera_center = vec2(576.0, 324.0);
uniform float camera_zoom = 1.0;
uniform float floor_scale = 0.78;
uniform vec2 scroll_offset = vec2(0.0);
uniform float vignette_strength = 0.24;
uniform float brightness = 1.0;
uniform vec4 tint : source_color = vec4(1.0);

void fragment() {
	vec2 px = UV * rect_size - rect_size * 0.5;
	float z = max(camera_zoom, 1e-4);
	vec2 tex_size = vec2(textureSize(floor_tex, 0)) * max(floor_scale, 0.05);
	vec2 world = camera_center + px / z + scroll_offset;
	vec3 col = texture(floor_tex, world / tex_size).rgb * brightness;
	// Gentle overhead table-lamp falloff: slightly warmer/clearer in the middle, darker at edges.
	vec2 edge = (UV - 0.5) * 2.0;
	float r2 = dot(edge, edge);
	float vig = 1.0 - clamp(r2 * vignette_strength, 0.0, 0.42);
	COLOR = vec4(col * vig * tint.rgb, 1.0);
}
