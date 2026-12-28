#pragma once

#include <godot_cpp/variant/color.hpp>
#include <godot_cpp/variant/dictionary.hpp>
#include <godot_cpp/variant/packed_string_array.hpp>
#include <godot_cpp/variant/string.hpp>

#include <vector>

namespace BlastBullets2D {

// Ready-made weapons for the spawners: what a flamethrower, a shotgun or a
// Tesla coil is, as values of ordinary spawner properties (everything a preset
// does, a user can do in the inspector). Every weapon of a list sets the same
// properties, so nothing of one is left behind in the next.
struct WeaponPreset2D {
	const char *name; // in the menu
	godot::Dictionary (*make)(); // property name -> value, resources made anew
};

// By id; 0 is no weapon.
const std::vector<WeaponPreset2D> &bullet_weapons2d();
const std::vector<WeaponPreset2D> &laser_weapons2d();

godot::PackedStringArray weapon_names2d(const std::vector<WeaponPreset2D> &weapons);
// What a weapon sets, resources made anew, all of its pictures in the hue of
// `color` unless that is transparent. Empty (and an error saying `kept`) without
// such a weapon or with a broken color.
godot::Dictionary weapon_settings2d(const std::vector<WeaponPreset2D> &weapons, int weapon, const godot::Color &color, const godot::String &class_name, const char *kept = "");
godot::String weapon_menu2d(const std::vector<WeaponPreset2D> &weapons);

} // namespace BlastBullets2D
