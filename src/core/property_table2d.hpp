#pragma once

// What the property tables of the plugin's nodes expand to (one row per
// inspector property: core/property_table_declarations2d.inc, _accessors2d.inc
// and _binds2d.inc).

#include "core/assign_if_changed2d.hpp"
#include "core/color_math2d.hpp"
#include "core/transform_math2d.hpp"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/utility_functions.hpp>

#include <cstdint>

namespace BlastBullets2D {

template <typename C>
void reject_property2d(const char *name, const godot::String &text) {
	godot::UtilityFunctions::push_error(godot::String(C::get_class_static()) + ": " + name + " " + text + ", keeping the old value.");
}

} // namespace BlastBullets2D

#define BIND_PROPERTY2D(Class, name, info)                                     \
	ClassDB::bind_method(D_METHOD("get_" #name), &Class::get_##name);          \
	ClassDB::bind_method(D_METHOD("set_" #name, "value"), &Class::set_##name); \
	ClassDB::add_property(get_class_static(), info, "set_" #name, "get_" #name)
