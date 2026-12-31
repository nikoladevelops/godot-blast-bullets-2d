#pragma once

#include <godot_cpp/classes/canvas_item.hpp>
#include <godot_cpp/classes/rendering_server.hpp>
#include <godot_cpp/classes/viewport.hpp>
#include <godot_cpp/variant/color.hpp>

namespace BlastBullets2D {

// Forward+ and Mobile take `modulate` as sRGB in a viewport with HDR 2D, but
// the colors of a MultiMesh as linear light: written as they are, bullets came
// out far too pale. The Compatibility renderer blends in sRGB either way.
inline bool takes_linear_colors2d(const godot::CanvasItem *item) {
	static const bool blends_in_linear = godot::RenderingServer::get_singleton()->get_current_rendering_method() != godot::String("gl_compatibility");
	if (!blends_in_linear || item == nullptr || !item->is_inside_tree()) {
		return false;
	}
	const godot::Viewport *viewport = item->get_viewport();
	return viewport != nullptr && viewport->is_using_hdr_2d();
}

// A color as a MultiMesh wants it, so that it looks like the same `modulate`.
inline godot::Color instance_color2d(const godot::Color &color, bool linear) {
	return linear ? color.srgb_to_linear() : color;
}

inline void write_color2d(float *at, const godot::Color &c) {
	at[0] = c.r;
	at[1] = c.g;
	at[2] = c.b;
	at[3] = c.a;
}

} // namespace BlastBullets2D
