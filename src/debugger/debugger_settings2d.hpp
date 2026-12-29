#pragma once

#include <godot_cpp/variant/color.hpp>

namespace BlastBullets2D {

// What the collision debugger shows and how: the factory's Debugger group
// (debugger_properties2d.inc), handed to the debugger whole with every change.
struct DebuggerSettings2D {
	godot::Color debugger_color = godot::Color(0, 0.9, 1, 0.5); // bright: seen over dark levels too
	bool debugger_draw_inactive = true;
	godot::Color debugger_inactive_color = godot::Color(0.6, 0.6, 0.65, 0.25);
	double debugger_mark_sec = 0.6;
	godot::Color debugger_hit_color = godot::Color(1, 0.25, 0.1, 0.9);
	godot::Color debugger_bounce_color = godot::Color(1, 0.8, 0.1, 0.9);
	godot::Color debugger_gone_color = godot::Color(1, 1, 1, 0.5);
	bool debugger_draw_labels = false;
	double debugger_motion_sec = 0.0;
	bool debugger_draw_targets = false;
	godot::Color debugger_target_color = godot::Color(0.2, 1, 0.45, 0.6);
	bool debugger_inspect_at_mouse = true;
	bool debugger_draw_stats = false;
	int debugger_text_size = 14;
	int debugger_z_index = 999;
	int debugger_max_providers = 0; // volleys drawn at once; 0 = every one
};

} // namespace BlastBullets2D
